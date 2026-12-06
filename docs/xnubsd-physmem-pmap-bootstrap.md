# XNUBSD physical-memory inventory and ARM64 pmap bootstrap planning

## Scope

This milestone adds a bootstrap-side inventory of physical ranges already
reserved by the FKI memory provider, plus a pure geometry planner for the
initial ARM64 translation-table shape.

It does **not** allocate the arena, create page tables, map memory, program
TTBR/TCR/MAIR/SCTLR, activate an address space, or perform TLB maintenance.
Those operations remain blocked on a reviewed execution-transition and
pmap implementation.

## Physical-memory inventory

`include/xnubsd_physmem.h` defines an XNU-owned inventory object. The
implementation in `kmod/xnubsd/xnubsd_physmem.c` imports a provider arena
using the trusted memory-ops table. The destination inventory must be
zero-initialized and unused; a repeated import into a live inventory is
rejected so its existing arena reference cannot be leaked.

1. Acquire a separate reference to the arena.
2. Query host geometry and arena metadata.
3. Require a `RESERVED` arena, matching host page sizes, a non-empty bounded
   extent list, and a consistent reserved-byte total.
4. Enumerate each physical extent.
5. Validate nonzero lengths, host-page alignment, and overflow-safe physical
   address ends.
6. Check that physical extents do not overlap.
7. Retain the arena reference for the inventory lifetime.

The inventory records only physical addresses, lengths, and offsets within
the logical arena. It does not retain `vm_page_t`, FreeBSD virtual addresses,
or allocator-private structures. The caller must keep its FKI provider
reference alive until after `xnubsd_physmem_destroy()`.

The import routine is an explicit bootstrap operation. The current
`xnubsd.ko` load path does not call it and does not reserve the provider's
8 GiB minimum arena. This avoids making KLD load unexpectedly consume large
amounts of physical memory before an XNU image loader or boot policy exists.

`xnubsd_physmem_contains()` answers whether a complete non-empty physical
interval lies inside one imported extent. It does not imply that the range is
mapped, executable, DMA-capable, or owned by an activated XNU pmap.

## Initial ARM64 translation geometry

The pmap geometry validator currently accepts:

- FreeBSD host page size: 4 KiB or 16 KiB.
- ARM64 stage-1 translation granule: 4 KiB or 16 KiB.
- Initial XNU VM page size: equal to the translation granule.
- VA width: 32 through 48 bits.
- PA width: 32 through 48 bits.
- ASID width: 8 or 16 bits.

52-bit physical addressing is deliberately rejected until LPA2 descriptor
encoding and the required TCR.DS behavior are implemented and validated.
Likewise, 52-bit virtual addressing and non-matching XNU VM-page/granule
configurations are not accepted by this first planner.

The host allocation page size remains independent of the XNU translation
granule. For example, a 4 KiB host may back a 16 KiB XNU page using a
16 KiB-aligned run of four host pages. A 16 KiB host page may back smaller
translation granules, but the XNU allocator must preserve the host
allocation ownership unit; it cannot return a 4 KiB subpage independently
to FreeBSD.

The layout planner derives:

| Granule | Page shift | Index bits per lower level | Entries per table |
|---|---:|---:|---:|
| 4 KiB | 12 | 9 | 512 |
| 16 KiB | 14 | 11 | 2048 |

For a configured VA width, the planner calculates the number of levels,
starting architectural level, and number of significant index bits at the
top level. It does not generate descriptors or choose block/page mappings.

Every imported physical extent must be aligned and sized to the selected
translation granule and fit within the configured PA width. A geometry
configuration that fails these checks is rejected before any page-table
allocation is attempted.

## Still required before page-table construction

The inventory is not yet a page-table allocator. The next implementation
must resolve all of the following:

- A safe way to access and initialize reserved physical pages from the
  FreeBSD-hosted XNU context without exposing a FreeBSD VA as an XNU VA.
- A dedicated page-table-page allocator that tracks the host allocation
  ownership unit when host and XNU page sizes differ.
- ARM64 descriptor construction, including table/block/page descriptors,
  AP, PXN/UXN, shareability, AF, nG, and memory-attribute index policy.
- A defined MAIR layout and TCR/TTBR/SCTLR configuration.
- Cache maintenance for page-table writes and instruction visibility.
- ASID allocation and rollover, local invalidation, and remote shootdown.
- Failure rollback for partially constructed tables and all intermediate
  table pages.
- A separately reviewed transition mechanism that can safely enter and leave
  the XNU translation regime without corrupting FreeBSD execution state.

No XNU mapping or execution capability is advertised by this milestone.

## Source and validation status

The source is included in the existing `xnubsd.ko`; the two-KLD layout is
unchanged. Source-contract checks cover the inventory lifetime, range
validation, overlap checks, geometry restrictions, and translation-table
layout derivation.

The code has not been compiled against FreeBSD 16-CURRENT/ARM64. The
inventory has not been exercised against a live allocator, and no physical
page-table memory has been allocated or written. Both 4 KiB and 16 KiB
configurations remain unvalidated.
