/*
 * Pure ARM64 EL1 TLBI operand encoders.
 *
 * These helpers do not issue TLBI instructions, barriers, IPIs, or register
 * writes. They exist so operand construction can be tested independently of
 * the host translation regime. Never pass an operand to an instruction until
 * the XNU execution/translation ownership protocol is implemented.
 */
#ifndef _XNUBSD_ARM64_TLBI_H_
#define _XNUBSD_ARM64_TLBI_H_

#include <sys/types.h>

#include <xnubsd_physmem.h>

#define XNUBSD_ARM64_TLBI_VA_SHIFT       12u
#define XNUBSD_ARM64_TLBI_VA_BITS        44u
#define XNUBSD_ARM64_TLBI_VA_MASK        ((UINT64_C(1) << \
    XNUBSD_ARM64_TLBI_VA_BITS) - 1)
#define XNUBSD_ARM64_TLBI_ASID_SHIFT     48u
#define XNUBSD_ARM64_TLBI_ASID_MASK      (UINT64_C(0xffff) << \
    XNUBSD_ARM64_TLBI_ASID_SHIFT)

/*
 * Construct the operand used by VAE1IS/VALE1IS-family operations:
 * ASID[63:48] : VA[55:12]. The architectural VA field begins at bit 12
 * regardless of whether the selected translation granule is 4 KiB or 16 KiB.
 *
 * The supplied VA must nevertheless be aligned to the configured granule.
 * asid_bits must be the implemented XNU ASID width (1..16), not the FreeBSD
 * host's ASID width. The encoder accepts ASID zero; reservation policy belongs
 * to the future XNU ASID allocator.
 */
int xnubsd_arm64_tlbi_vae1is_operand(
    const struct xnubsd_arm64_pmap_geometry *, uint32_t asid, uint64_t va,
    uint64_t *operand);

/* Construct the operand used by ASIDE1IS-family operations. */
int xnubsd_arm64_tlbi_aside1is_operand(
    const struct xnubsd_arm64_pmap_geometry *, uint32_t asid,
    uint64_t *operand);

#endif /* _XNUBSD_ARM64_TLBI_H_ */
