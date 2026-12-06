/*
 * Host capability inventory, linked into xnubsd_fki.ko.
 *
 * These values are a load-time snapshot, not a hotplug-aware admission
 * policy and not a physical-memory reservation. PAGE_SIZE is read from the
 * FreeBSD kernel build; no 4 KiB assumption is made here.
 */
#include <sys/param.h>
#include <sys/kernel.h>
#include <sys/sysctl.h>
#include <sys/systm.h>
#include <vm/vm.h>
#include <vm/vm_param.h>
#include <vm/vm_page.h>

#include <xnubsd_fki.h>
#include "xnubsd_fki_internal.h"

static u_long xnubsd_page_size = PAGE_SIZE;
static u_int xnubsd_cpu_count;
static uint64_t xnubsd_physmem_mib;
static int xnubsd_page_size_supported;

SYSCTL_NODE(_kern, OID_AUTO, xnubsd, CTLFLAG_RW | CTLFLAG_MPSAFE, 0,
    "XNUBSD host capability snapshot");
SYSCTL_ULONG(_kern_xnubsd, OID_AUTO, page_size, CTLFLAG_RD,
    &xnubsd_page_size, 0, "FreeBSD host base page size in bytes");
SYSCTL_UINT(_kern_xnubsd, OID_AUTO, cpu_count, CTLFLAG_RD,
    &xnubsd_cpu_count, 0, "Online CPU count when FKI provider loaded");
SYSCTL_U64(_kern_xnubsd, OID_AUTO, physmem_mib, CTLFLAG_RD,
    &xnubsd_physmem_mib, 0, "Installed physical memory in MiB");
SYSCTL_INT(_kern_xnubsd, OID_AUTO, page_size_supported, CTLFLAG_RD,
    &xnubsd_page_size_supported, 0,
    "One when host base pages are 4096 or 16384 bytes");

int
xnubsd_caps_component_init(void)
{
	xnubsd_page_size = PAGE_SIZE;
	xnubsd_cpu_count = mp_ncpus;
	xnubsd_physmem_mib = ((uint64_t)physmem * PAGE_SIZE) / (1024 * 1024);
	xnubsd_page_size_supported =
	    (PAGE_SIZE == 4096 || PAGE_SIZE == 16384);

	printf("xnubsd_fki: host snapshot (page=%lu, cpus=%u, memory=%ju MiB)\n",
	    xnubsd_page_size, xnubsd_cpu_count, (uintmax_t)xnubsd_physmem_mib);
	return (0);
}

void
xnubsd_caps_component_fini(void)
{
	/* Snapshot storage is static; no resources require release. */
}

void
xnubsd_caps_fill_host_caps(struct xnubsd_fki_host_caps *caps)
{
	caps->page_size = PAGE_SIZE;
	caps->cpu_count = mp_ncpus;
	caps->physical_memory_bytes = (uint64_t)physmem * PAGE_SIZE;
}
