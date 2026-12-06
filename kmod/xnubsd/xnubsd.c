/*
 * XNUBSD bootstrap KLD.
 *
 * This module deliberately does not enter XNU, change exception levels,
 * modify translation tables, or touch PAC key registers.  Its purpose is
 * to establish a small, auditable ARM64-only module boundary while the
 * execution-transition design is still under review.
 */
#include <sys/param.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/systm.h>

#ifndef __aarch64__
#error "XNUBSD supports AArch64/arm64 only"
#endif

static int
xnubsd_modevent(module_t module, int event, void *arg)
{
	(void)module;
	(void)arg;

	switch (event) {
	case MOD_LOAD:
		printf("xnubsd: bootstrap loaded; XNU execution is disabled\n");
		return (0);
	case MOD_UNLOAD:
		printf("xnubsd: bootstrap unloaded\n");
		return (0);
	default:
		return (EOPNOTSUPP);
	}
}

static moduledata_t xnubsd_mod = {
	"xnubsd",
	xnubsd_modevent,
	NULL
};
DECLARE_MODULE(xnubsd, xnubsd_mod, SI_SUB_DRIVERS, SI_ORDER_MIDDLE);
MODULE_VERSION(xnubsd, 1);
