/*
 * PAC capability inventory, linked into xnubsd_fki.ko.
 *
 * This deliberately reports UNKNOWN. A production probe must integrate with
 * FreeBSD's per-CPU feature framework and establish OS enablement on every
 * CPU admitted to an XNU execution domain. Do not casually read privileged
 * ID_AA64* or SCTLR_EL1 registers from a loadable module.
 */
#include <sys/param.h>
#include <sys/kernel.h>
#include <sys/sysctl.h>
#include <sys/systm.h>

SYSCTL_DECL(_kern_xnubsd);

#include "xnubsd_fki_internal.h"

static int xnubsd_pauth_status = -1;

SYSCTL_NODE(_kern_xnubsd, OID_AUTO, pauth, CTLFLAG_RW | CTLFLAG_MPSAFE,
    0, "XNUBSD pointer-authentication status");
SYSCTL_INT(_kern_xnubsd_pauth, OID_AUTO, status, CTLFLAG_RD,
    &xnubsd_pauth_status, 0,
    "-1 means unknown; 0 means unavailable; 1 means qualified");

int
xnubsd_pauth_component_init(void)
{
	printf("xnubsd_fki: PAC status unknown; no registers modified\n");
	return (0);
}

void
xnubsd_pauth_component_fini(void)
{
	/* No hardware state is touched by this placeholder. */
}
