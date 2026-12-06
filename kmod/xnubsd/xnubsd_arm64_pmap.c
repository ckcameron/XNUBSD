/*
 * ARM64 stage-1 descriptor construction for the initial XNUBSD EL1 regime.
 * These helpers encode descriptors; they do not write tables or registers.
 */
#include <sys/param.h>
#include <sys/errno.h>
#include <sys/libkern.h>
#include <sys/systm.h>

#include <xnubsd_physmem.h>

#define PTE_VALID          (UINT64_C(1) << 0)
#define PTE_TYPE           (UINT64_C(1) << 1)
#define PTE_ATTRINDX_SHIFT 2
#define PTE_AP_SHIFT       6
#define PTE_SH_SHIFT       8
#define PTE_AF             (UINT64_C(1) << 10)
#define PTE_NG             (UINT64_C(1) << 11)
#define PTE_PXN            (UINT64_C(1) << 53)
#define PTE_UXN            (UINT64_C(1) << 54)
#define PTE_UXNTABLE       (UINT64_C(1) << 60)
#define PTE_APTABLE_NO_EL0 (UINT64_C(1) << 61)

static int
pmap_geometry_check(const struct xnubsd_arm64_pmap_geometry *geometry)
{
	if (geometry == NULL ||
	    (geometry->translation_granule_size != XNUBSD_ARM64_GRANULE_4K &&
	    geometry->translation_granule_size != XNUBSD_ARM64_GRANULE_16K) ||
	    geometry->xnu_page_size != geometry->translation_granule_size ||
	    geometry->pa_bits < 32 || geometry->pa_bits > 48)
		return (EINVAL);
	return (0);
}

static uint64_t
pmap_output_mask(const struct xnubsd_arm64_pmap_geometry *geometry)
{
	uint32_t shift = fls(geometry->translation_granule_size) - 1;

	return (((UINT64_C(1) << geometry->pa_bits) - 1) &
	    ~((UINT64_C(1) << shift) - 1));
}

int
xnubsd_arm64_pmap_table_descriptor(
    const struct xnubsd_physmem *inventory,
    const struct xnubsd_arm64_pmap_geometry *geometry, uint32_t level,
    uint64_t next_table_pa, uint64_t *descriptor)
{
	struct xnubsd_arm64_pmap_layout layout;
	uint32_t shift;
	uint64_t mask;
	int error;

	if (descriptor == NULL)
		return (EINVAL);
	*descriptor = 0;
	if (pmap_geometry_check(geometry) != 0 || inventory == NULL || level > 2)
		return (EINVAL);
	error = xnubsd_arm64_pmap_layout_compute(inventory, geometry, &layout);
	if (error != 0)
		return (error);
	if (level < layout.start_level ||
	    !xnubsd_physmem_contains(inventory, next_table_pa,
	    geometry->translation_granule_size))
		return (EINVAL);
	shift = fls(geometry->translation_granule_size) - 1;
	if ((next_table_pa & ((UINT64_C(1) << shift) - 1)) != 0 ||
	    next_table_pa >= (UINT64_C(1) << geometry->pa_bits))
		return (EINVAL);
	mask = pmap_output_mask(geometry);
	*descriptor = (next_table_pa & mask) | PTE_VALID | PTE_TYPE |
	    PTE_UXNTABLE | PTE_APTABLE_NO_EL0;
	return (0);
}

int
xnubsd_arm64_pmap_leaf_descriptor(
    const struct xnubsd_physmem *inventory,
    const struct xnubsd_arm64_pmap_geometry *geometry, uint32_t level,
    uint64_t output_pa, uint32_t protection, uint32_t memory_attribute,
    uint32_t shareability, uint64_t *descriptor)
{
	struct xnubsd_arm64_pmap_layout layout;
	uint32_t shift, attr_index, ap, index_bits;
	uint64_t mask, address_mask, value, block_size, pa_limit;
	int error;

	if (descriptor == NULL)
		return (EINVAL);
	*descriptor = 0;
	if (pmap_geometry_check(geometry) != 0 || inventory == NULL || level > 3 ||
	    (protection & ~(XNUBSD_PMAP_PROT_READ | XNUBSD_PMAP_PROT_WRITE |
	    XNUBSD_PMAP_PROT_EXEC)) != 0 ||
	    (protection & XNUBSD_PMAP_PROT_READ) == 0 ||
	    ((protection & XNUBSD_PMAP_PROT_WRITE) != 0 &&
	    (protection & XNUBSD_PMAP_PROT_EXEC) != 0) ||
	    (shareability != 0 && shareability != XNUBSD_PMAP_SH_OUTER &&
	    shareability != XNUBSD_PMAP_SH_INNER))
		return (EINVAL);

	switch (memory_attribute) {
	case XNUBSD_PMAP_ATTR_NORMAL_WB:
		attr_index = 0;
		if (shareability != XNUBSD_PMAP_SH_INNER)
			return (EINVAL);
		break;
	case XNUBSD_PMAP_ATTR_NORMAL_NC:
		attr_index = 1;
		if (shareability != XNUBSD_PMAP_SH_INNER ||
		    (protection & XNUBSD_PMAP_PROT_EXEC) != 0)
			return (EINVAL);
		break;
	case XNUBSD_PMAP_ATTR_DEVICE_nGnRnE:
		attr_index = 2;
		if ((protection & XNUBSD_PMAP_PROT_EXEC) != 0 ||
		    shareability != XNUBSD_PMAP_SH_OUTER)
			return (EINVAL);
		break;
	default:
		return (EINVAL);
	}

	error = xnubsd_arm64_pmap_layout_compute(inventory, geometry, &layout);
	if (error != 0)
		return (error);
	if (level < layout.start_level)
		return (EINVAL);
	shift = fls(geometry->translation_granule_size) - 1;
	index_bits = geometry->translation_granule_size ==
	    XNUBSD_ARM64_GRANULE_4K ? 9 : 11;
	if (level == 3) {
		block_size = UINT64_C(1) << shift;
	} else {
		/* Level 0 block descriptors are reserved in this layout. */
		if (level == 0)
			return (EOPNOTSUPP);
		shift += (3 - level) * index_bits;
		block_size = UINT64_C(1) << shift;
	}
	pa_limit = UINT64_C(1) << geometry->pa_bits;
	if ((output_pa & (block_size - 1)) != 0 ||
	    output_pa >= pa_limit || block_size > pa_limit - output_pa)
		return (EINVAL);
	if (inventory == NULL ||
	    (memory_attribute != XNUBSD_PMAP_ATTR_DEVICE_nGnRnE &&
	    !xnubsd_physmem_contains(inventory, output_pa, block_size)))
		return (EACCES);

	mask = pmap_output_mask(geometry);
	address_mask = mask & ~((block_size - 1));
	ap = (protection & XNUBSD_PMAP_PROT_WRITE) != 0 ? 0 : 2;
	value = (output_pa & address_mask) | PTE_VALID;
	if (level == 3)
		value |= PTE_TYPE;
	value |= (uint64_t)attr_index << PTE_ATTRINDX_SHIFT;
	value |= (uint64_t)ap << PTE_AP_SHIFT;
	value |= (uint64_t)shareability << PTE_SH_SHIFT;
	value |= PTE_AF | PTE_NG | PTE_UXN;
	if ((protection & XNUBSD_PMAP_PROT_EXEC) == 0)
		value |= PTE_PXN;
	*descriptor = value;
	return (0);
}
