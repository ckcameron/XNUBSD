/*
 * XNUBSD bootstrap KLD.
 *
 * This module deliberately does not enter XNU, change exception levels,
 * modify translation tables, or touch PAC key registers. It acquires the
 * trusted FKI provider and verifies the host memory geometry contract only.
 */
#include <sys/param.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/systm.h>

#include <xnubsd_fki_kern.h>

#ifndef __aarch64__
#error "XNUBSD supports AArch64/arm64 only"
#endif

static const struct xnubsd_fki_memory_ops *xnubsd_memory_ops;
static bool xnubsd_fki_held;

static int
xnubsd_modevent(module_t module, int event, void *arg)
{
	struct xnubsd_memory_geometry geometry;
	int error;

	(void)module;
	(void)arg;

	switch (event) {
	case MOD_LOAD:
		error = xnubsd_fki_acquire();
		if (error != 0)
			return (error);
		xnubsd_fki_held = true;

		xnubsd_memory_ops = xnubsd_fki_memory_ops();
		if (xnubsd_memory_ops == NULL) {
			error = ENXIO;
			goto fail_provider;
		}

		bzero(&geometry, sizeof(geometry));
		geometry.version.major = XNUBSD_MEMORY_ABI_MAJOR;
		geometry.version.minor = XNUBSD_MEMORY_ABI_MINOR;
		geometry.version.struct_size = sizeof(geometry);
		error = xnubsd_memory_ops->get_geometry(&geometry);
		if (error != 0)
			goto fail_provider;

		printf("xnubsd: trusted FKI ready; host page size %u bytes; "
		    "XNU geometry not registered\n", geometry.host_page_size);
		return (0);

	case MOD_UNLOAD:
		if (xnubsd_fki_held) {
			xnubsd_memory_ops = NULL;
			xnubsd_fki_held = false;
			xnubsd_fki_release();
		}
		printf("xnubsd: bootstrap unloaded; XNU execution remains disabled\n");
		return (0);

	default:
		return (EOPNOTSUPP);
	}

fail_provider:
	xnubsd_memory_ops = NULL;
	xnubsd_fki_held = false;
	xnubsd_fki_release();
	return (error);
}

static moduledata_t xnubsd_mod = {
	"xnubsd",
	xnubsd_modevent,
	NULL
};
DECLARE_MODULE(xnubsd, xnubsd_mod, SI_SUB_DRIVERS, SI_ORDER_MIDDLE);
MODULE_VERSION(xnubsd, 1);
MODULE_DEPEND(xnubsd, xnubsd_fki, 1, 1, 1);
