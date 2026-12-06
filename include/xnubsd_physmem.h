/*
 * XNUBSD XNU-owned physical-memory inventory and ARM64 pmap geometry.
 *
 * FreeBSD-private bootstrap interface. Physical addresses in this structure
 * refer only to extents already reserved by the XNUBSD FKI provider.
 */
#ifndef _XNUBSD_PHYSMEM_H_
#define _XNUBSD_PHYSMEM_H_

#include <sys/types.h>
#include <xnubsd_fki_kern.h>

#define XNUBSD_PHYSMEM_ABI_MAJOR 0u
#define XNUBSD_PHYSMEM_ABI_MINOR 1u

#define XNUBSD_ARM64_GRANULE_4K  4096u
#define XNUBSD_ARM64_GRANULE_16K 16384u

struct xnubsd_physmem_range {
	uint64_t physical_address;
	uint64_t length_bytes;
	uint64_t arena_offset;
};

/*
 * Inventory owns one provider arena reference for its lifetime. The provider
 * reference itself is owned by the caller and must outlive this object.
 * Import performs no allocation of host memory and changes no page tables.
 */
struct xnubsd_physmem {
	const struct xnubsd_fki_memory_ops *memory_ops;
	xnubsd_memory_handle_t arena;
	struct xnubsd_physmem_range *ranges;
	uint64_t reserved_bytes;
	uint32_t host_page_size;
	uint32_t range_count;
	bool arena_reference_held;
};

struct xnubsd_arm64_pmap_geometry {
	uint32_t host_page_size;
	uint32_t xnu_page_size;
	uint32_t translation_granule_size;
	uint32_t va_bits;
	uint32_t pa_bits;
	uint32_t asid_bits;
	uint32_t reserved[4];
};

/* Caller serializes import/destroy and holds the provider reference. */
int xnubsd_physmem_import(struct xnubsd_physmem *inventory,
    const struct xnubsd_fki_memory_ops *memory_ops,
    xnubsd_memory_handle_t arena);
void xnubsd_physmem_destroy(struct xnubsd_physmem *inventory);

/* True only when the complete non-empty PA interval is inside one extent. */
bool xnubsd_physmem_contains(const struct xnubsd_physmem *inventory,
    uint64_t physical_address, uint64_t length_bytes);

/*
 * Validate the initial ARM64 pmap geometry contract. This does not create
 * tables, program translation registers, or enable a translation regime.
 * Initial XNU VM page size equals the selected translation granule.
 */
int xnubsd_arm64_pmap_geometry_validate(
    const struct xnubsd_physmem *inventory,
    const struct xnubsd_arm64_pmap_geometry *geometry);

#endif /* _XNUBSD_PHYSMEM_H_ */
