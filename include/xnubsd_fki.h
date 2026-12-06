/*
 * XNUBSD Foreign Kernel Interface (FKI), host-neutral ABI declarations.
 *
 * This header contains fixed-width values only. It must not grow FreeBSD
 * pointers, kernel object layouts, lock types, or allocator internals.
 * Host page size is reported at runtime; it is not an ABI constant.
 */
#ifndef _XNUBSD_FKI_H_
#define _XNUBSD_FKI_H_

#include <stdint.h>

#define XNUBSD_FKI_ABI_MAJOR 0u
#define XNUBSD_FKI_ABI_MINOR 3u
#define XNUBSD_FKI_MAX_CPUS 64u

#define XNUBSD_FKI_CAP_LOG       (UINT64_C(1) << 0)
#define XNUBSD_FKI_CAP_TIME      (UINT64_C(1) << 1)
#define XNUBSD_FKI_CAP_RANDOM    (UINT64_C(1) << 2)

struct xnubsd_fki_version {
	uint16_t major;
	uint16_t minor;
	uint32_t struct_size;
};

struct xnubsd_fki_host_caps {
	struct xnubsd_fki_version version;
	uint32_t host_page_size;
	uint32_t cpu_count;
	uint64_t physical_memory_bytes;
	uint64_t feature_flags;
};

#endif /* _XNUBSD_FKI_H_ */
