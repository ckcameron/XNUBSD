/*
 * XNUBSD memory-arena ABI.
 *
 * Host-neutral declarations only: fixed-width integers, no FreeBSD VM types,
 * pointers, locks, or allocator internals.  This is an interface definition;
 * it does not imply that the allocator or XNU mapping path is implemented.
 */
#ifndef _XNUBSD_MEMORY_H_
#define _XNUBSD_MEMORY_H_

#include <stdint.h>

#define XNUBSD_MEMORY_ABI_MAJOR       0u
#define XNUBSD_MEMORY_ABI_MINOR       1u
#define XNUBSD_MEMORY_PAGE_SIZE       4096u
#define XNUBSD_MEMORY_MIN_RESERVE     (UINT64_C(8) * 1024 * 1024 * 1024)
#define XNUBSD_MEMORY_MAX_EXTENTS     4096u

#define XNUBSD_MEMORY_F_ZERO          (UINT64_C(1) << 0)
#define XNUBSD_MEMORY_F_WIRED         (UINT64_C(1) << 1)
#define XNUBSD_MEMORY_F_NO_DUMP       (UINT64_C(1) << 2)

#define XNUBSD_MEMORY_STATE_NONE      0u
#define XNUBSD_MEMORY_STATE_RESERVED  1u
#define XNUBSD_MEMORY_STATE_ACTIVE    2u
#define XNUBSD_MEMORY_STATE_RELEASING 3u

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
	uint32_t page_size;
	uint64_t requested_bytes;
	uint64_t reserved_bytes;
	uint64_t extent_count;
	uint64_t flags;
	uint64_t reserved[4];
};

#endif /* _XNUBSD_MEMORY_H_ */
