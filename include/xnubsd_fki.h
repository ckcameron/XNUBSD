/*
 * XNUBSD Foreign Kernel Interface (FKI), host-neutral ABI declarations.
 *
 * This header contains fixed-width values only.  It must not grow FreeBSD
 * pointers, kernel object layouts, lock types, or allocator internals.
 * ABI v0.2 is a prototype contract, not yet a callable XNU trampoline ABI.
 */
#ifndef _XNUBSD_FKI_H_
#define _XNUBSD_FKI_H_

#include <stdint.h>

#define XNUBSD_FKI_ABI_MAJOR 0u
#define XNUBSD_FKI_ABI_MINOR 2u
#define XNUBSD_FKI_MAX_CPUS 64u
#define XNUBSD_FKI_PAGE_SIZE 4096u

#define XNUBSD_FKI_CAP_LOG       (UINT64_C(1) << 0)
#define XNUBSD_FKI_CAP_TIME      (UINT64_C(1) << 1)
#define XNUBSD_FKI_CAP_RANDOM    (UINT64_C(1) << 2)
#define XNUBSD_FKI_CAP_4K_PAGES  (UINT64_C(1) << 3)

struct xnubsd_fki_version {
	uint16_t major;
	uint16_t minor;
	uint32_t struct_size;
};

struct xnubsd_fki_host_caps {
	struct xnubsd_fki_version version;
	uint32_t page_size;
	uint32_t cpu_count;
	uint64_t physical_memory_bytes;
	uint64_t feature_flags;
};

#endif /* _XNUBSD_FKI_H_ */
