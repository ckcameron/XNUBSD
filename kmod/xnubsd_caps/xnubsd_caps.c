/*
 * XNUBSD host capability snapshot.
 *
 * Values are captured at load time.  This is intentionally not advertised
 * as a hotplug-aware admission policy or a physical-memory reservation.
 */
#include <sys/param.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/systm.h>
#include <sys/sysctl.h>
#include <vm/vm.h>
#include <vm/vm_param.h>
#include <vm/vm_page.h>

#ifndef __aarch64__
#error "XNUBSD supports AArch64/arm64 only"
#endif

static u_long xnubsd_page_size = PAGE_SIZE;
static u_int xnubsd_cpu_count;
static uint64_t xnubsd_physmem_mib;
static int xnubsd_page_size_compatible;

SYSCTL_NODE(_kern, OID_AUTO, xnubsd, CTLFLAG_RW | CTLFLAG_MPSAFE, 0,
    "XNUBSD host capability snapshot");
SYSCTL_ULONG(_kern_xnubsd, OID_AUTO, page_size, CTLFLAG_RD,
    &xnubsd_page_size, 0, "Host base page size in bytes");
SYSCTL_UINT(_kern_xnubsd, OID_AUTO, cpu_count, CTLFLAG_RD,
    &xnubsd_cpu_count, 0, "Online CPU count when module loaded");
SYSCTL_U64(_kern_xnubsd, OID_AUTO, physmem_mib, CTLFLAG_RD,
    &xnubsd_physmem_mib, 0, "Installed physical memory in MiB");
SYSCTL_INT(_kern_xnubsd, OID_AUTO, page_size_compatible, CTLFLAG_RD,
    &xnubsd_page_size_compatible, 0,
    "One when host base pages are 4096 bytes");

static int
xnubsd_caps_modevent(module_t module, int event, void *arg)
{
	(void)module;
	(void)arg;

	switch (event) {
	case MOD_LOAD:
		xnubsd_page_size = PAGE_SIZE;
		xnubsd_cpu_count = mp_ncpus;
		xnubsd_physmem_mib = ((uint64_t)vm_phys_pages *
		    PAGE_SIZE) / (1024 * 1024);
		xnubsd_page_size_compatible = (PAGE_SIZE == 4096);
		printf("xnubsd_caps: snapshot captured (page=%lu, cpus=%u, "
		    "memory=%ju MiB)\n", xnubsd_page_size, xnubsd_cpu_count,
		    (uintmax_t)xnubsd_physmem_mib);
		return (0);
	case MOD_UNLOAD:
		return (0);
	default:
		return (EOPNOTSUPP);
	}
}

static moduledata_t xnubsd_caps_mod = {
	"xnubsd_caps",
	xnubsd_caps_modevent,
	NULL
};
DECLARE_MODULE(xnubsd_caps, xnubsd_caps_mod, SI_SUB_DRIVERS,
    SI_ORDER_MIDDLE);
MODULE_VERSION(xnubsd_caps, 1);
