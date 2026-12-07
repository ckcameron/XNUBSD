/*
 * Pure ARM64 EL1 TLBI operand construction.
 *
 * This file intentionally contains no inline assembly. A KLD running under
 * FreeBSD cannot safely issue guest-scoped TLBI operations until XNU owns a
 * rigorously controlled translation context and the host/XNU transition,
 * SMP shootdown, and exception paths are implemented.
 */
#include <sys/param.h>
#include <sys/errno.h>
#include <sys/systm.h>

#include <xnubsd_arm64_tlbi.h>

static int
tlbi_geometry_validate(const struct xnubsd_arm64_pmap_geometry *geometry)
{
	if (geometry == NULL ||
	    (geometry->translation_granule_size != XNUBSD_ARM64_GRANULE_4K &&
	    geometry->translation_granule_size != XNUBSD_ARM64_GRANULE_16K) ||
	    geometry->va_bits < 32 || geometry->va_bits > 48 ||
	    geometry->asid_bits == 0 || geometry->asid_bits > 16)
		return (EINVAL);
	return (0);
}

static bool
tlbi_va_is_canonical(uint64_t va, uint32_t va_bits)
{
	uint64_t low_mask, high_mask;

	low_mask = (UINT64_C(1) << va_bits) - 1;
	high_mask = ~low_mask;
	if ((va & (UINT64_C(1) << (va_bits - 1))) != 0)
		return ((va & high_mask) == high_mask);
	return ((va & high_mask) == 0);
}

static int
tlbi_asid_validate(const struct xnubsd_arm64_pmap_geometry *geometry,
    uint32_t asid)
{
	uint32_t asid_limit;

	if (tlbi_geometry_validate(geometry) != 0)
		return (EINVAL);
	asid_limit = UINT32_C(1) << geometry->asid_bits;
	if (asid >= asid_limit)
		return (EINVAL);
	return (0);
}

int
xnubsd_arm64_tlbi_vae1is_operand(
    const struct xnubsd_arm64_pmap_geometry *geometry, uint32_t asid,
    uint64_t va, uint64_t *operand)
{
	uint64_t value;
	int error;

	if (operand == NULL)
		return (EINVAL);
	*operand = 0;
	error = tlbi_asid_validate(geometry, asid);
	if (error != 0)
		return (error);
	if (!tlbi_va_is_canonical(va, geometry->va_bits) ||
	    (va & (geometry->translation_granule_size - 1)) != 0)
		return (EINVAL);

	/*
	 * ARM's VA operand field is VA[55:12] even for a 16 KiB granule.
	 * The granule alignment check above prevents encoding a non-page VA.
	 */
	value = ((uint64_t)asid << XNUBSD_ARM64_TLBI_ASID_SHIFT) |
	    ((va >> XNUBSD_ARM64_TLBI_VA_SHIFT) &
	    XNUBSD_ARM64_TLBI_VA_MASK);
	*operand = value;
	return (0);
}

int
xnubsd_arm64_tlbi_aside1is_operand(
    const struct xnubsd_arm64_pmap_geometry *geometry, uint32_t asid,
    uint64_t *operand)
{
	int error;

	if (operand == NULL)
		return (EINVAL);
	*operand = 0;
	error = tlbi_asid_validate(geometry, asid);
	if (error != 0)
		return (error);
	*operand = (uint64_t)asid << XNUBSD_ARM64_TLBI_ASID_SHIFT;
	return (0);
}
