/*
 * PAC availability inventory placeholder.
 *
 * A correct PAC probe must be integrated with FreeBSD's per-CPU feature
 * framework and the target branch's register definitions. A KLD must not
 * casually read privileged ID_AA64* or SCTLR_EL1 registers: access can trap,
 * and feature presence does not establish that the OS enabled the feature.
 *
 * This module therefore reports UNKNOWN instead of performing an unsafe
 * register probe or claiming PAC usability. The PAC key-domain storage
 * module is independent of this capability result.
 */
#include <sys/param.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/sysctl.h>
#include <sys/systm.h>

#ifndef __aarch64__
#error "XNUBSD supports AArch64/arm64 only"
#endif

static int xnubsd_pauth_status = -1;
SYSCTL_NODE(_kern_xnubsd, OID_AUTO, pauth, CTLFLAG_RW | CTLFLAG_MPSAFE,
    0, "XNUBSD pointer-authentication status");
SYSCTL_INT(_kern_xnubsd_pauth, OID_AUTO, status, CTLFLAG_RD,
    &xnubsd_pauth_status, 0,
    "-1 means unknown; 0 means unavailable; 1 means qualified");

static int
xnubsd_pauth_modevent(module_t module, int event, void *arg)
{
	(void)module;
	(void)arg;
	switch (event) {
	case MOD_LOAD:
		printf("xnubsd_pauth: PAC status unknown; no registers modified\n");
		return (0);
	case MOD_UNLOAD:
		return (0);
	default:
		return (EOPNOTSUPP);
	}
}

static moduledata_t xnubsd_pauth_mod = {
	"xnubsd_pauth",
	xnubsd_pauth_modevent,
	NULL
};
DECLARE_MODULE(xnubsd_pauth, xnubsd_pauth_mod, SI_SUB_DRIVERS,
    SI_ORDER_MIDDLE);
MODULE_VERSION(xnubsd_pauth, 1);
