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
	uint64_t host_page_count;
	uint32_t *allocation_granules;
};

/*
 * Inventory owns one provider arena reference for its lifetime. The provider
 * reference itself is owned by the caller and must outlive this object.
 * Import allocates kernel metadata only; it does not allocate or map arena
 * pages and does not change any page tables.
 */
struct xnubsd_physmem {
	const struct xnubsd_fki_memory_ops *memory_ops;
	xnubsd_memory_handle_t arena;
	struct xnubsd_physmem_range *ranges;
	uint64_t reserved_bytes;
	uint32_t host_page_size;
	uint32_t range_count;
	bool arena_reference_held;
	uint64_t page_table_pages_allocated;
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

/*
 * Caller zero-initializes the inventory, serializes import/destroy, and
 * holds the provider reference until after destroy. Import rejects a
 * non-empty inventory so a second import cannot leak an existing arena ref.
 */
int xnubsd_physmem_import(struct xnubsd_physmem *inventory,
    const struct xnubsd_fki_memory_ops *memory_ops,
    xnubsd_memory_handle_t arena);
int xnubsd_physmem_destroy(struct xnubsd_physmem *inventory);

/* Page-table backing consumes whole FreeBSD host-page ownership units. */
int xnubsd_physmem_pt_page_alloc(struct xnubsd_physmem *, uint32_t, uint64_t *);
int xnubsd_physmem_pt_page_free(struct xnubsd_physmem *, uint32_t, uint64_t);

/* True only when the complete non-empty PA interval is inside one extent. */
bool xnubsd_physmem_contains(const struct xnubsd_physmem *inventory,
    uint64_t physical_address, uint64_t length_bytes);

struct xnubsd_arm64_pmap_layout {
	uint32_t page_shift;
	uint32_t index_bits;
	uint32_t entries_per_table;
	uint32_t levels;
	uint32_t start_level;
	uint32_t top_level_index_bits;
};

/*
 * Validate the initial ARM64 pmap geometry and derive its translation-table
 * shape. Initial XNU VM page size equals the translation granule.
 */
int xnubsd_arm64_pmap_layout_compute(
    const struct xnubsd_physmem *inventory,
    const struct xnubsd_arm64_pmap_geometry *geometry,
    struct xnubsd_arm64_pmap_layout *layout);

#define XNUBSD_PMAP_PROT_READ  (1u << 0)
#define XNUBSD_PMAP_PROT_WRITE (1u << 1)
#define XNUBSD_PMAP_PROT_EXEC  (1u << 2)
#define XNUBSD_PMAP_ATTR_NORMAL_WB 1u
#define XNUBSD_PMAP_ATTR_NORMAL_NC 2u
#define XNUBSD_PMAP_ATTR_DEVICE_nGnRnE 3u
#define XNUBSD_PMAP_SH_OUTER 2u
#define XNUBSD_PMAP_SH_INNER 3u
#define XNUBSD_ARM64_MAIR_VALUE UINT64_C(0x44ff)

int xnubsd_arm64_pmap_table_descriptor(
    const struct xnubsd_physmem *,
    const struct xnubsd_arm64_pmap_geometry *, uint32_t, uint64_t, uint64_t *);
int xnubsd_arm64_pmap_leaf_descriptor(
    const struct xnubsd_physmem *,
    const struct xnubsd_arm64_pmap_geometry *, uint32_t, uint64_t,
    uint32_t, uint32_t, uint32_t, uint64_t *);

int xnubsd_arm64_pmap_geometry_validate(
    const struct xnubsd_physmem *inventory,
    const struct xnubsd_arm64_pmap_geometry *geometry);

/*
 * Inactive XNU stage-1 table hierarchy. The implementation writes tables
 * through FreeBSD's existing ARM64 direct map only after validating that
 * every host-page-sized portion of the reserved table page is mapped there.
 * The returned root PA is not an active TTBR and must not be installed until
 * a separate host/XNU execution-transition design is complete.
 */
struct xnubsd_arm64_pt;
/* On failure, result may be non-NULL if rollback retained owned pages. */
int xnubsd_arm64_pt_create(struct xnubsd_physmem *,
    const struct xnubsd_arm64_pmap_geometry *, struct xnubsd_arm64_pt **);
int xnubsd_arm64_pt_map_page(struct xnubsd_arm64_pt *, uint64_t, uint64_t,
    uint32_t, uint32_t, uint32_t);
int xnubsd_arm64_pt_map_block(struct xnubsd_arm64_pt *, uint64_t, uint64_t,
    uint32_t, uint32_t, uint32_t, uint32_t);
int xnubsd_arm64_pt_unmap_page(struct xnubsd_arm64_pt *, uint64_t);
int xnubsd_arm64_pt_unmap_block(struct xnubsd_arm64_pt *, uint64_t);
/* Split an existing L1/L2 block into a fully populated child table. */
int xnubsd_arm64_pt_split_block(struct xnubsd_arm64_pt *, uint64_t);
/* Coalesce a complete, uniform child table into its parent block. */
int xnubsd_arm64_pt_coalesce_block(struct xnubsd_arm64_pt *, uint64_t);
/* Inactive range operations split boundary blocks as needed. */
int xnubsd_arm64_pt_unmap_range(struct xnubsd_arm64_pt *, uint64_t, uint64_t);
int xnubsd_arm64_pt_protect_range(struct xnubsd_arm64_pt *, uint64_t,
    uint64_t, uint32_t);
int xnubsd_arm64_pt_protect_page(struct xnubsd_arm64_pt *, uint64_t,
    uint32_t);
int xnubsd_arm64_pt_protect_block(struct xnubsd_arm64_pt *, uint64_t,
    uint32_t);
uint64_t xnubsd_arm64_pt_root_pa(const struct xnubsd_arm64_pt *);
void xnubsd_arm64_pt_layout(const struct xnubsd_arm64_pt *,
    struct xnubsd_arm64_pmap_layout *);
int xnubsd_arm64_pt_destroy(struct xnubsd_arm64_pt *);

#endif /* _XNUBSD_PHYSMEM_H_ */
