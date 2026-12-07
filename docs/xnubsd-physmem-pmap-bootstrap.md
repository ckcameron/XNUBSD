# XNUBSD physical-memory inventory and ARM64 pmap bootstrap planning

## Scope

This milestone adds a bootstrap-side inventory of physical ranges already
reserved by the FKI memory provider, a geometry planner, descriptor encoders,
and an inactive ARM64 stage-1 translation-table hierarchy builder.

It does **not** allocate the arena, create an XNU virtual mapping, program
TTBR/TCR/MAIR/SCTLR, activate an address space, or perform TLB maintenance.
The hierarchy remains data in reserved physical memory and is not executable
or active until a separately reviewed host/XNU transition implementation exists.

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


## Inactive translation-table hierarchy

`kmod/xnubsd/xnubsd_arm64_pt.c` now builds a real, XNU-owned ARM64
stage-1 table hierarchy over the reserved arena.

### Host access model

The FreeBSD 16-CURRENT ARM64 source audit identified the direct map as the
least invasive initial access path. `sys/arm64/include/vmparam.h`
defines `PHYS_IN_DMAP()` as a check that includes a page-table lookup,
not merely a test against the direct-map physical bounds; `PHYS_TO_DMAP()`
then derives the host VA. The builder checks every host-page-sized segment
covering the table's complete ownership unit before dereferencing the direct
map pointer.

This deliberately does not allocate a KVA window or call `pmap_kenter()`.
It also does not treat the numerical interval between `dmap_phys_base`
and `dmap_phys_max` as proof that a PA is mapped. If any part of a
table allocation is absent from the direct map, creation or mapping fails
with `ENXIO` and the just-allocated page is returned to the arena.
No FreeBSD VA is stored in the XNU page-table metadata or emitted as an XNU
mapping.

The FreeBSD source audit covered the ARM64 `PHYS_IN_DMAP` /
`PHYS_TO_DMAP` definitions and `pmap_kenter()` implementation
in `freebsd/freebsd-src` at commit
`ba5f4f4a9ee3628812e7f6b673dd2c4c99a7140c` (the 2026-12-06 `main`
head). `pmap_kenter()`
is a kernel-map insertion interface with host pmap/TLB side effects; it is
not needed for table pages already reachable through the direct map. The
builder is intentionally tied to this ARM64 direct-map contract and fails
closed if the build target does not expose `PMAP_HAS_DMAP`.

### Hierarchy construction

`xnubsd_arm64_pt_create()` allocates and zeroes the root table.
`xnubsd_arm64_pt_map_page()` validates a canonical VA, page
alignment, PA/protection/attribute policy, then walks the configured levels:

1. Calculate the index for each level, including the reduced index width at
   the top level.
2. Reuse an existing table descriptor only if its target remains inside the
   reserved arena and is directly mapped by FreeBSD.
3. Allocate, zero, and link missing child tables using the previously added
   host-page-aware allocator and descriptor encoder.
4. Install a level-3 page descriptor after all intermediate tables exist.
5. Reject duplicate leaf mappings and block/table collisions.

A failed insertion removes any intermediate descriptors created by that
insertion, zeroes the corresponding complete host-page ownership units where
directly accessible, and returns their backing allocations. The builder also
tracks physical-page aliases: it rejects a writable/executable alias pair
and rejects inconsistent memory-attribute or shareability aliases for the
same physical page. Calls are serialized by the caller;
there is no internal pmap lock. The physical-memory inventory must outlive the
hierarchy object. Allocation can sleep and must be invoked from
a sleepable thread context. The builder now also provides inactive-only `xnubsd_arm64_pt_unmap_page()` and
`xnubsd_arm64_pt_protect_page()` operations, plus level-1/level-2 block
mapping, unmapping, and protection operations. Unmap clears the leaf,
removes its metadata record, and prunes empty intermediate tables bottom-up.
A child table is reclaimed only after its parent descriptor is cleared; if
backing release fails, the page remains tracked as unreachable and is retried
by destroy. Protect validates the new descriptor and rechecks physical-alias
W^X constraints before changing the leaf. These operations need no TLBI only
because the hierarchy is never active. The builder now also maps level-1 and level-2 block descriptors. The block
size is derived from the translation granule and level index geometry (for
example, 2 MiB at level 2 with 4 KiB granules, or 32 MiB at level 2 with
16 KiB granules). Block mapping requires aligned VA/PA ranges and a complete
backing range inside one arena extent for normal memory. Separate block
unmap/protect operations remove or update those descriptors and prune empty
intermediate tables. Page and block mappings are tracked as physical ranges;
W^X and memory-attribute alias checks compare overlapping ranges, not merely
equal base addresses. Inactive block splitting and strict coalescing are now implemented. Splitting
replaces one L1/L2 block with a fully populated child table and prepares all
child descriptors and metadata before committing the parent descriptor.
Coalescing is deliberately conservative: every child entry must be a leaf
mapping at the same level, with contiguous physical addresses and identical
protection, memory attribute, and shareability. It verifies the table's
actual descriptors against the metadata before replacing the parent table
descriptor with a block descriptor. If the old child table cannot be freed,
its now-unreachable backing remains tracked for destroy retry. Range unmap and protection operations now preflight continuous coverage and
split only boundary blocks. They preserve fully covered blocks when possible;
partial intersections are reduced to child blocks or pages. Range protection
validates descriptors and final W^X alias relationships before changing
leaves. If an unexpected structural inconsistency is discovered during the
commit pass, a prefix may already have been updated or removed. Concurrent
mutation is not implemented.

`xnubsd_arm64_pt_root_pa()` returns the physical address of the root,
not a host or XNU virtual address. `xnubsd_arm64_pt_destroy()` frees
all hierarchy pages only under the caller's guarantee that the root has never
been installed in a translation register and no hardware table walk can
reach it. The builder has no activation entry point; do not install the root
manually. If create returns an error with a non-NULL result, a rollback could
not release all backing; the caller owns that partial object and must retry
destroy rather than discard it.

### Important limits

- The direct map is a host access mechanism, not a temporary mapping and not
  a general solution for physical memory outside FreeBSD's direct map.
- The code has not been compiled against the target FreeBSD tree. Exact
  integration, include visibility, KLD symbol resolution, and style/build
  issues remain unverified.
- Table writes are made only while the root is inactive. No cache clean,
  DSB/ISB ordering, instruction synchronization, TLBI, ASID allocation, or
  remote shootdown is performed.
- The initial geometry supports 4 KiB and 16 KiB translation granules and
  VA/PA widths already accepted by the planner; it does not implement LPA2.
- The root table's eventual TTBR0/TTBR1 role, TCR settings, MAIR programming,
  kernel/user split, and XNU virtual layout still need an explicit contract.
- No table hierarchy has been activated on hardware or an emulator.

## Still required before page-table activation

The hierarchy builder is not yet an activatable XNU pmap. The next
implementation must resolve all of the following:

- A fallback host-access mechanism for reserved pages not covered by the
  ARM64 direct map. The current builder fails closed for such pages.
- Integration of page-table backing with a general XNU physical-page allocator
  and metadata lifecycle, beyond the current dedicated first-fit bitmap.
- Independent architectural review and hardware/emulator validation of the
  encoded table/block/page descriptor fields and memory-attribute policy.
- A defined MAIR layout and TCR/TTBR/SCTLR configuration.
- Cache maintenance for page-table writes and instruction visibility.
- ARM-required break-before-make for valid-to-valid descriptor changes,
  DSB/TLBI/DSB/ISB sequencing, ASID allocation and rollover, local
  invalidation, and remote shootdown.
- Failure rollback for partially constructed tables and all intermediate
  table pages (inactive map insertion has local rollback; activation and
  concurrent-operation rollback remain outstanding).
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
live arena, and no page-table memory has been written by a running kernel. Descriptor
encodings and inactive page/block map/unmap/protect transactions have not been checked
against an ARM64 emulator or hardware. Both 4 KiB and 16 KiB
configurations remain unvalidated.
