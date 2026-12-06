/*
 * XNUBSD host-neutral memory FKI contract.
 *
 * These declarations define the intended XNU-facing memory operations. They
 * are not yet exported through a callable FKI dispatch table. No FreeBSD
 * kernel types, pointers, page descriptors, or host virtual addresses appear
 * in this ABI.
 */
#ifndef _XNUBSD_MEMORY_FKI_H_
#define _XNUBSD_MEMORY_FKI_H_

#include <stdint.h>
#include <xnubsd_memory.h>

#define XNUBSD_MEMORY_FKI_ABI_MAJOR 0u
#define XNUBSD_MEMORY_FKI_ABI_MINOR 1u

/* Allocation classes are deliberately distinct. */
#define XNUBSD_MEMORY_FKI_ALLOC_REGION  1u
#define XNUBSD_MEMORY_FKI_ALLOC_CONTIG  2u

#define XNUBSD_MEMORY_FKI_ALLOC_F_ZERO    (UINT64_C(1) << 0)
#define XNUBSD_MEMORY_FKI_ALLOC_F_WIRED   (UINT64_C(1) << 1)
#define XNUBSD_MEMORY_FKI_ALLOC_F_NO_DUMP (UINT64_C(1) << 2)

/*
 * The current FreeBSD arena backend requires ZERO and WIRED together.
 * Callers must set both; NO_DUMP is optional. This is an implementation
 * constraint, not a relaxation of the request flags' meaning.
 */

/* XNU mapping permissions; WRITE|EXECUTE is invalid (W^X). */
#define XNUBSD_MEMORY_FKI_PROT_READ  (UINT32_C(1) << 0)
#define XNUBSD_MEMORY_FKI_PROT_WRITE (UINT32_C(1) << 1)
#define XNUBSD_MEMORY_FKI_PROT_EXEC  (UINT32_C(1) << 2)

/* Memory attributes are policy identifiers, not raw MAIR encodings. */
#define XNUBSD_MEMORY_FKI_ATTR_NORMAL_WB       1u
#define XNUBSD_MEMORY_FKI_ATTR_NORMAL_NC       2u
#define XNUBSD_MEMORY_FKI_ATTR_DEVICE_nGnRnE   3u

#define XNUBSD_MEMORY_FKI_MAP_F_GLOBAL       (UINT32_C(1) << 0)
#define XNUBSD_MEMORY_FKI_MAP_F_EXECUTABLE   (UINT32_C(1) << 1)

typedef uint64_t xnubsd_memory_fki_as_t;
typedef uint64_t xnubsd_memory_fki_mapping_t;

struct xnubsd_memory_fki_version {
	uint16_t major;
	uint16_t minor;
	uint32_t struct_size;
};

/*
 * Allocation is expressed in bytes. The provider returns an opaque arena
 * handle; physical extents are enumerated separately by trusted bootstrap
 * code. A region may comprise many extents. CONTIG requires one extent and
 * must fail rather than silently degrade to a fragmented region.
 */
struct xnubsd_memory_fki_alloc_request {
	struct xnubsd_memory_fki_version version;
	uint32_t allocation_class;
	uint32_t reserved0;
	uint64_t flags;
	uint64_t size_bytes;
	uint64_t alignment_bytes;
	uint64_t max_extent_bytes;
	uint64_t reserved[4];
};

/*
 * Map a byte range within a provider-owned arena into an XNU-owned address
 * space. No caller-supplied host physical address is accepted. virtual_address
 * is an XNU VA in the target address space; arena_offset is relative to the
 * opaque arena. Both are checked against the XNU translation granule and
 * selected XNU VM page geometry.
 */
struct xnubsd_memory_fki_map_request {
	struct xnubsd_memory_fki_version version;
	uint32_t protection;
	uint32_t memory_attribute;
	uint32_t flags;
	xnubsd_memory_fki_as_t address_space;
	xnubsd_memory_handle_t arena;
	uint64_t arena_offset;
	uint64_t virtual_address;
	uint64_t length_bytes;
	uint64_t reserved[4];
};

struct xnubsd_memory_fki_mapping_info {
	struct xnubsd_memory_fki_version version;
	uint32_t protection;
	uint32_t memory_attribute;
	uint64_t virtual_address;
	uint64_t length_bytes;
	uint64_t reserved[4];
};

/*
 * Intended operations (not implemented/exported yet):
 *
 *   region_alloc(request, *arena)
 *   region_free(arena)
 *   contig_alloc(request, *arena)
 *   contig_free(arena)
 *   as_map(map_request, *mapping)
 *   as_unmap(address_space, mapping)
 *   as_flush(address_space, start, length)
 *
 * The provider must retain an arena reference for every live mapping. Unmap
 * does not complete until the relevant local and remote TLB invalidations
 * have completed. Arena release is rejected while any mapping exists.
 */

#endif /* _XNUBSD_MEMORY_FKI_H_ */
