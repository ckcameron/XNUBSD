/*
 * Minimal FreeBSD-side FKI service provider.
 *
 * These routines are kernel-internal services for future in-kernel
 * consumers.  They are not yet exposed through a foreign-kernel call gate.
 */
#include <sys/param.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/systm.h>
#include <sys/libkern.h>
#include <sys/time.h>
#include <sys/malloc.h>
#include <sys/mutex.h>
#include <sys/sysctl.h>

#include <xnubsd_fki_kern.h>

#ifndef __aarch64__
#error "XNUBSD supports AArch64/arm64 only"
#endif

#define XNUBSD_FKI_MAX_RANDOM (1024 * 1024)
#define XNUBSD_FKI_MAX_LOG    1024

static struct mtx fki_lock;
static u_int fki_consumers;
static bool fki_loaded;

static int
fki_busy(SYSCTL_HANDLER_ARGS)
{
	u_int consumers;

	mtx_lock(&fki_lock);
	consumers = fki_consumers;
	mtx_unlock(&fki_lock);
	return (SYSCTL_OUT(req, &consumers, sizeof(consumers)));
}
SYSCTL_PROC(_kern_xnubsd, OID_AUTO, fki_consumers,
    CTLTYPE_UINT | CTLFLAG_RD | CTLFLAG_MPSAFE, 0, 0, fki_busy, "IU",
    "Number of active FKI provider references");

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
	local.page_size = PAGE_SIZE;
	local.cpu_count = mp_ncpus;
	local.physical_memory_bytes = (uint64_t)vm_phys_pages * PAGE_SIZE;
	local.feature_flags = XNUBSD_FKI_CAP_LOG | XNUBSD_FKI_CAP_TIME |
	    XNUBSD_FKI_CAP_RANDOM;
	if (PAGE_SIZE == XNUBSD_FKI_PAGE_SIZE)
		local.feature_flags |= XNUBSD_FKI_CAP_4K_PAGES;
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
	(void)module;
	(void)arg;

	switch (event) {
	case MOD_LOAD:
		mtx_init(&fki_lock, "xnubsd fki", NULL, MTX_DEF);
		fki_consumers = 0;
		fki_loaded = true;
		printf("xnubsd_fki: host service subset loaded\n");
		return (0);
	case MOD_UNLOAD:
		mtx_lock(&fki_lock);
		if (fki_consumers != 0) {
			mtx_unlock(&fki_lock);
			return (EBUSY);
		}
		fki_loaded = false;
		mtx_unlock(&fki_lock);
		mtx_destroy(&fki_lock);
		return (0);
	default:
		return (EOPNOTSUPP);
	}
}

static moduledata_t xnubsd_fki_mod = {
	"xnubsd_fki",
	xnubsd_fki_modevent,
	NULL
};
DECLARE_MODULE(xnubsd_fki, xnubsd_fki_mod, SI_SUB_DRIVERS,
    SI_ORDER_MIDDLE);
MODULE_VERSION(xnubsd_fki, 1);
