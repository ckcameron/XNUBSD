/*
 * FreeBSD-side Foreign Kernel Interface provider.
 *
 * This is the sole module entry point for host services. Capability
 * inventory, PAC status, and PAC key-domain storage are linked as internal
 * components; they do not have independent KLD lifecycles.
 *
 * These routines are kernel-internal services for future in-kernel
 * consumers. They are not yet exposed through a foreign-kernel call gate.
 */
#include <sys/param.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/systm.h>
#include <sys/libkern.h>
#include <sys/time.h>
#include <sys/mutex.h>

#include <xnubsd_fki_kern.h>
#include <xnubsd_memory_kern.h>
#include "xnubsd_fki_internal.h"

#ifndef __aarch64__
#error "XNUBSD supports AArch64/arm64 only"
#endif

#define XNUBSD_FKI_MAX_RANDOM (1024 * 1024)
#define XNUBSD_FKI_MAX_LOG    1024

/* Availability and cooperating consumer count share one lock. The caller
 * still needs a KLD dependency: this count cannot protect arbitrary entry
 * into module text after unload. */
static struct mtx fki_lock;
static u_int fki_consumers;
static bool fki_loaded;

static const struct xnubsd_fki_memory_ops fki_memory_dispatch = {
	.get_geometry = xnubsd_memory_get_geometry,
	.region_alloc = xnubsd_memory_fki_region_alloc,
	.query = xnubsd_memory_query,
	.get_extent = xnubsd_memory_get_extent,
	.acquire = xnubsd_memory_acquire,
	.drop = xnubsd_memory_drop,
	.region_free = xnubsd_memory_release
};

/* Borrowed dispatch pointer; retain the provider reference until the
 * last use of this table and all provider-owned arena/domain resources. */
const struct xnubsd_fki_memory_ops *
xnubsd_fki_memory_ops(void)
{
	bool loaded;

	mtx_lock(&fki_lock);
	loaded = fki_loaded;
	mtx_unlock(&fki_lock);
	return (loaded ? &fki_memory_dispatch : NULL);
}

int
xnubsd_fki_acquire(void)
{
	mtx_lock(&fki_lock);
	if (!fki_loaded) {
		mtx_unlock(&fki_lock);
		return (ENXIO);
	}
	fki_consumers++;
	mtx_unlock(&fki_lock);
	return (0);
}

void
xnubsd_fki_release(void)
{
	mtx_lock(&fki_lock);
	if (fki_consumers != 0)
		fki_consumers--;
	mtx_unlock(&fki_lock);
}

int
xnubsd_fki_query(struct xnubsd_fki_host_caps *caps)
{
	struct xnubsd_fki_host_caps local;

	if (caps == NULL || caps->version.struct_size <
	    sizeof(struct xnubsd_fki_host_caps))
		return (EINVAL);

	bzero(&local, sizeof(local));
	local.version.major = XNUBSD_FKI_ABI_MAJOR;
	local.version.minor = XNUBSD_FKI_ABI_MINOR;
	local.version.struct_size = sizeof(local);
	xnubsd_caps_fill_host_caps(&local);
	local.feature_flags = XNUBSD_FKI_CAP_LOG | XNUBSD_FKI_CAP_TIME |
	    XNUBSD_FKI_CAP_RANDOM;
	*caps = local;
	return (0);
}

int
xnubsd_fki_monotonic_ns(uint64_t *value)
{
	struct timespec ts;

	if (value == NULL)
		return (EINVAL);
	nanouptime(&ts);
	*value = (uint64_t)ts.tv_sec * UINT64_C(1000000000) +
	    (uint64_t)ts.tv_nsec;
	return (0);
}

int
xnubsd_fki_random(void *buffer, size_t length)
{
	if (buffer == NULL || length == 0 || length > XNUBSD_FKI_MAX_RANDOM)
		return (EINVAL);
	arc4random_buf(buffer, length);
	return (0);
}

int
xnubsd_fki_log(const char *message, size_t length)
{
	char local[XNUBSD_FKI_MAX_LOG + 1];

	if (message == NULL || length == 0 || length > XNUBSD_FKI_MAX_LOG)
		return (EINVAL);
	memcpy(local, message, length);
	local[length] = '\0';
	printf("xnubsd-fki: %s\n", local);
	explicit_bzero(local, sizeof(local));
	return (0);
}

static int
xnubsd_fki_modevent(module_t module, int event, void *arg)
{
	int error;

	(void)module;
	(void)arg;

	switch (event) {
	case MOD_LOAD:
		mtx_init(&fki_lock, "xnubsd fki", NULL, MTX_DEF);
		fki_consumers = 0;
		fki_loaded = false;

		error = xnubsd_caps_component_init();
		if (error != 0)
			goto fail_lock;
		error = xnubsd_memory_component_init();
		if (error != 0)
			goto fail_caps;
		error = xnubsd_pauth_component_init();
		if (error != 0)
			goto fail_memory;
		error = xnubsd_pauth_domain_component_init();
		if (error != 0)
			goto fail_pauth;

		mtx_lock(&fki_lock);
		fki_loaded = true;
		mtx_unlock(&fki_lock);
		printf("xnubsd_fki: host-service provider loaded\n");
		return (0);

	case MOD_UNLOAD:
		mtx_lock(&fki_lock);
		if (fki_consumers != 0) {
			mtx_unlock(&fki_lock);
			return (EBUSY);
		}
		fki_loaded = false;
		mtx_unlock(&fki_lock);

		if (xnubsd_memory_component_busy()) {
			mtx_lock(&fki_lock);
			fki_loaded = true;
			mtx_unlock(&fki_lock);
			return (EBUSY);
		}
		error = xnubsd_pauth_domain_component_fini();
		if (error != 0) {
			mtx_lock(&fki_lock);
			fki_loaded = true;
			mtx_unlock(&fki_lock);
			return (error);
		}
		error = xnubsd_memory_component_fini();
		if (error != 0) {
			/* Restore the already-finalized domain component on failure. */
			(void)xnubsd_pauth_domain_component_init();
			mtx_lock(&fki_lock);
			fki_loaded = true;
			mtx_unlock(&fki_lock);
			return (error);
		}
		xnubsd_pauth_component_fini();
		xnubsd_caps_component_fini();
		mtx_destroy(&fki_lock);
		return (0);

	default:
		return (EOPNOTSUPP);
	}

	/* Domain initialization failed after the PAC component was ready. */
fail_pauth:
	xnubsd_pauth_component_fini();
fail_memory:
	(void)xnubsd_memory_component_fini();
fail_caps:
	xnubsd_caps_component_fini();
fail_lock:
	mtx_destroy(&fki_lock);
	return (error);
}

static moduledata_t xnubsd_fki_mod = {
	"xnubsd_fki",
	xnubsd_fki_modevent,
	NULL
};
DECLARE_MODULE(xnubsd_fki, xnubsd_fki_mod, SI_SUB_DRIVERS,
    SI_ORDER_MIDDLE);
MODULE_VERSION(xnubsd_fki, 1);
