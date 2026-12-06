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

## Page-table backing allocator

The inventory now builds per-host-page allocation tags in each imported extent. Each tag records the
translation granule of the outstanding allocation, so a page cannot
accidentally be freed using a different granule size. `xnubsd_physmem_pt_page_alloc()` and
`xnubsd_physmem_pt_page_free()` reserve and release translation-granule-sized
page-table backing from the imported arena.

The allocator always consumes complete FreeBSD host-page ownership units:

- Host 4 KiB / XNU granule 16 KiB: four contiguous host pages are allocated
  together, with 16 KiB physical alignment.
- Host 16 KiB / XNU granule 4 KiB: one complete 16 KiB host page is consumed
  for each 4 KiB translation table. This intentionally wastes the unused
  subpages rather than returning part of a FreeBSD allocation unit.
- Equal host and translation granules: one host page backs one table page.

Allocations are first-fit within an extent and cannot span extents. The
allocator is currently caller-serialized; it is not internally locked.
Inventory destruction returns `EBUSY` while any page-table backing remains
allocated. The caller must free all table pages only after the corresponding
XNU tables are unreachable and required TLB invalidations have completed.

This is a physical backing allocator only. It returns physical addresses but
does not map them into the FreeBSD kernel or an XNU address space, and it
does not initialize table contents.

## ARM64 descriptor encoders

`kmod/xnubsd/xnubsd_arm64_pmap.c` adds helpers for table descriptors and
leaf descriptors. The leaf encoder supports page descriptors at level 3 and
block descriptors at levels 1 and 2; level-0 blocks are rejected. It applies
the initial kernel-only policy:

- EL1 read/write or read-only mappings; EL0 access is not granted.
- W^X is enforced.
- UXN is always set; PXN is set unless EL1 execution is explicitly requested.
- Access flag is set and mappings are non-global.
- Normal WB uses MAIR Attr0 (`0xff`), Normal NC uses Attr1 (`0x44`), and
  Device-nGnRnE uses Attr2 (`0x00`).
- Normal memory is restricted to inner-shareable mappings. Device memory is
  restricted to outer-shareable mappings and cannot be executable.
- Table descriptors prohibit EL0 access and EL0 execution through the
  subordinate table.

The declared `XNUBSD_ARM64_MAIR_VALUE` is `0x44ff`. It is a proposed
XNU-owned MAIR_EL1 layout, not a value programmed into the host. These
helpers encode 64-bit descriptor values only. Table descriptors must point
into the reserved arena; normal-memory leaf descriptors must cover a range
inside one imported extent. Device descriptors may address MMIO outside the
arena, subject to PA-width and alignment checks. They do not allocate or write
translation tables, clean data cache lines, issue barriers, program
translation registers, or invalidate TLBs.

## Still required before page-table construction

The inventory is not yet a page-table allocator. The next implementation
must resolve all of the following:

- A safe way to access and initialize reserved physical pages from the
  FreeBSD-hosted XNU context without exposing a FreeBSD VA as an XNU VA. The
  new backing allocator deliberately stops before this unresolved mapping step.
- Integration of page-table backing with a general XNU physical-page allocator
  and metadata lifecycle, beyond the current dedicated first-fit bitmap.
- Independent architectural review and hardware/emulator validation of the
  encoded table/block/page descriptor fields and memory-attribute policy.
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
unchanged. Source-contract checks cover the inventory lifetime, range validation,
overlap checks, geometry restrictions, translation-table layout derivation,
host-page-aware page-table backing allocation, and ARM64 descriptor policy.

The code has not been compiled against FreeBSD 16-CURRENT/ARM64. The
inventory and physical backing allocator have not been exercised against a
live arena, and no page-table memory has been mapped or written. Descriptor encodings have
not been checked against an ARM64 emulator or hardware. Both 4 KiB and 16 KiB
configurations remain unvalidated.
