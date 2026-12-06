/*
 * XNUBSD memory-arena ABI.
 *
 * Host-neutral declarations only: fixed-width integers, no FreeBSD VM types,
 * pointers, locks, or allocator internals. This interface describes host and
 * XNU page geometry independently; it does not imply that the allocator or
 * XNU mapping path is implemented.
 */
#ifndef _XNUBSD_MEMORY_H_
#define _XNUBSD_MEMORY_H_

#include <stdint.h>

#define XNUBSD_MEMORY_ABI_MAJOR       0u
#define XNUBSD_MEMORY_ABI_MINOR       2u
#define XNUBSD_MEMORY_MIN_RESERVE     (UINT64_C(8) * 1024 * 1024 * 1024)
#define XNUBSD_MEMORY_MAX_EXTENTS     4096u

#define XNUBSD_MEMORY_F_ZERO          (UINT64_C(1) << 0)
#define XNUBSD_MEMORY_F_WIRED         (UINT64_C(1) << 1)
#define XNUBSD_MEMORY_F_NO_DUMP       (UINT64_C(1) << 2)

#define XNUBSD_MEMORY_STATE_NONE      0u
#define XNUBSD_MEMORY_STATE_RESERVED  1u
#define XNUBSD_MEMORY_STATE_ACTIVE    2u
#define XNUBSD_MEMORY_STATE_RELEASING 3u

#define XNUBSD_MEMORY_GEOMETRY_F_XNU_PAGE_KNOWN     (UINT32_C(1) << 0)
#define XNUBSD_MEMORY_GEOMETRY_F_TRANSLATION_GRANULE_KNOWN     (UINT32_C(1) << 1)

/*
 * Handles are opaque capabilities, not kernel pointers or physical addresses.
 * A handle is valid only for the lifetime of its owning provider instance.
 */
typedef uint64_t xnubsd_memory_handle_t;

struct xnubsd_memory_version {
	uint16_t major;
	uint16_t minor;
	uint32_t struct_size;
};

/*
 * Geometry is reported in bytes and shifts, never inferred from a shared
 * PAGE_SIZE constant. host_page_* describes FreeBSD's VM allocation unit.
 * xnu_page_* describes the XNU build/runtime VM page. The translation granule
 * describes the ARM64 stage-1 translation configuration selected for XNU.
 */
struct xnubsd_memory_geometry {
	struct xnubsd_memory_version version;
	uint32_t host_page_size;
	uint32_t host_page_shift;
	uint32_t xnu_page_size;
	uint32_t xnu_page_shift;
	uint32_t translation_granule_size;
	uint32_t flags;
	uint64_t reserved[4];
};

struct xnubsd_memory_request {
	struct xnubsd_memory_version version;
	uint32_t flags;
	uint32_t reserved0;
	uint64_t requested_bytes;
	uint64_t alignment_bytes;
	uint64_t max_extent_bytes;
	uint64_t reserved[4];
};

struct xnubsd_memory_extent {
	uint64_t physical_address;
	uint64_t length_bytes;
};

struct xnubsd_memory_info {
	struct xnubsd_memory_version version;
	uint32_t state;
	uint32_t host_page_size;
	uint32_t xnu_page_size;
	uint32_t translation_granule_size;
	uint64_t requested_bytes;
	uint64_t reserved_bytes;
	uint64_t extent_count;
	uint64_t flags;
	uint64_t reserved[4];
};

#endif /* _XNUBSD_MEMORY_H_ */
