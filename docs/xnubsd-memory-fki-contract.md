# XNUBSD memory FKI contract and ARM64 translation boundary

## Status and scope

This document turns the memory portion of the pinned XNULinux FKI v5
reference into an XNUBSD-owned FreeBSD contract. It defines the next
implementation boundary; it does not claim that these operations are
implemented or callable. The current FreeBSD arena provider remains a
private allocation component in `xnubsd_fki.ko`.

The contract is split into three owners:

- **FreeBSD memory provider:** reserves and releases host physical pages,
  retains allocator metadata, and reports immutable extents to trusted
  bootstrap code.
- **XNU memory/pmap layer:** owns XNU virtual address spaces, page tables,
  mapping protections, and XNU-visible physical-memory bookkeeping.
- **ARM64 transition/SMP layer:** owns translation-register transitions,
  TLB shootdowns, cache maintenance, and CPU rendezvous while XNU mappings
  are active.

No owner may mutate another owner's page tables or allocator metadata.

## Physical-address model

The initial implementation will use the actual host physical addresses of
the reserved pages as the backing addresses visible to the XNU bootstrap.
There is no synthetic-PA alias layer in this milestone. This choice has
important constraints:

1. A physical address is disclosed only through the trusted in-kernel
   bootstrap path; it is never returned to userspace or a sysctl.
2. The XNU pmap builds its own translation tables mapping XNU virtual
   addresses to those backing physical addresses. FreeBSD's active page
   tables are never reused or edited.
3. The XNU physical-memory allocator must be taught which physical ranges
   belong to the reserved arena. It must not treat arbitrary host RAM as
   XNU-owned merely because the host and XNU use the same physical-address
   width.
4. DMA/device mappings are outside the initial contract. A host PA does not
   imply an IOVA, DMA-safe address, cacheability, or device ownership.
5. If a future XNU subsystem requires a discontiguous or remapped PA
   namespace, add an explicit translation object. Do not silently reinterpret
   the physical-address field.

The ABI's extent record remains a host physical extent. An arena-relative
offset is the only physical backing selector accepted by the mapping request;
callers cannot inject arbitrary physical addresses into map operations.

## Allocation operations

The intended FKI surface distinguishes:

| Operation | Contract |
|---|---|
| `region_alloc` | Allocate a logical region from one or more bounded extents. |
| `region_free` | Release a region only after all mappings and references are gone. |
| `contig_alloc` | Allocate one physically contiguous extent; fail if unavailable. |
| `contig_free` | Release the contiguous allocation under the same quiescence rules. |

All requests are byte-sized, versioned, size-tagged, and overflow checked.
Alignment must be a power of two and a multiple of the host base page size.
The provider rounds neither requested size nor alignment silently; it reports
the actual reserved size and extent lengths. A region allocation may be
fragmented. A contiguous allocation must never fall back to a fragmented
region.

The current provider's 8 GiB minimum reservation is an arena policy, not a
requirement that each FKI allocation be 8 GiB. The 256 MiB extent ceiling is
a configurable fragmentation policy, not an allocator guarantee.

## Address spaces and mapping contract

Each XNU address space has an opaque generation-checked handle and is owned
by the XNU pmap implementation. The initial kernel address space is created
as part of XNU bootstrap; user address spaces are a later milestone.

A map request identifies:

- XNU address-space handle;
- opaque provider arena handle;
- byte offset into that arena;
- XNU virtual address and length;
- requested access permissions;
- a semantic memory-attribute identifier.

The request does not contain a host PA, FreeBSD VA, `vm_page_t`, or page
table pointer. Validation includes overflow-safe range checks, arena bounds,
XNU VM-page alignment, translation-granule alignment, and legal permission
combinations.

Mapping rules:

- Reject WRITE+EXECUTE mappings. Executable memory must be populated and
  synchronized before it becomes executable.
- Do not permit a mapping to outlive its arena reference.
- Do not permit overlapping mappings in one address space unless a
  separately specified replacement transaction explicitly allows them.
- Unmap must remove the translation, perform the required local and remote
  TLB invalidation, wait for completion, and only then drop the mapping's
  arena reference.
- A failed map must leave no partially published mapping. Page-table
  allocation and intermediate table cleanup are transactional.
- A mapping handle is opaque and unique within its provider/address-space
  lifetime. It is not a VA or PA.

The initial memory-attribute vocabulary is semantic: normal write-back,
normal non-cacheable, and device nGnRnE. These values are not raw MAIR
indices. The ARM64 pmap implementation maps them to the chosen translation
regime and rejects unsupported combinations. Device memory is not accepted
for general arena pages in the initial implementation.

## Independent ARM64 pmap requirements

The XNU pmap must have its own root table, page-table allocator, translation
configuration, and per-CPU activation protocol. It must never borrow
FreeBSD's current TTBR tables or modify FreeBSD pmap metadata.

Before enabling the XNU translation regime, the transition layer must define:

1. The exact EL and execution model for the XNU kernel.
2. TCR, MAIR, TTBR, and SCTLR state required by the XNU image.
3. Which translation granule is selected and how it relates to XNU VM pages
   and FreeBSD host pages.
4. Per-CPU save/restore of the complete FreeBSD translation context.
5. ASID allocation, reuse, rollover, and cross-CPU shootdown rules.
6. Local invalidation sequences and remote rendezvous/acknowledgement.
7. Data-cache clean/invalidate requirements for page-table publication and
   data visibility.
8. Instruction-cache synchronization before executable mappings are used.
9. Interrupt, exception, preemption, migration, panic, and CPU-offline
   behavior while a foreign translation regime is active.

The XNU translation granule is a boot-time property of the XNU world, not
something inferred from FreeBSD `PAGE_SIZE`. A 16 KiB FreeBSD host does not
by itself prove that XNU can use a 16 KiB granule, and a 4 KiB XNU VM page
cannot be assumed to map one-to-one to a 16 KiB host allocation page. The
pmap must explicitly support each tested geometry pairing.

## High-window and transactional mapping semantics

The XNULinux reference's high-window functions are not copied as Linux
TTBR1 mechanics. XNUBSD will provide equivalent semantics only through
XNU-owned mappings:

- A high-map operation installs or replaces a bounded mapping in a reserved
  XNU virtual window.
- A high-unmap operation removes it and completes TLB invalidation.
- A high-flush operation completes invalidation for a specified range.
- A transaction records enough prior mapping state to restore the window
  after temporary remapping.
- Restore is idempotent or returns a precise stale-transaction error; it may
  not partially restore a mixture of old and new entries.
- Cross-extent remapping is allowed only at translation-granule boundaries.
- The window is unavailable until pmap activation, per-CPU ownership, and
  shootdown semantics are implemented.

The first implementation should favor a small, serialized bootstrap window
over a general concurrent high-map facility. The latter requires per-CPU
window ownership and exception-safe cleanup.

## Capability and lifecycle rules

No memory mapping capability is advertised until all of the following exist:
arena transport, XNU-owned pmap, mapping/unmapping, TLB completion, cache
maintenance, and teardown barriers. Merely allocating physical pages or
enumerating extents is insufficient.

Arena release is legal only when:

- XNU execution is stopped on every CPU;
- all XNU mappings of the arena have been removed;
- all local and remote TLB invalidations have completed;
- no bootstrap, pmap, DMA, or asynchronous worker retains an arena reference;
- the provider confirms the arena is RESERVED and has zero references.

Until a cross-CPU stop/quiesce protocol exists, active arenas must be
non-releasable. A timeout or uncertain CPU state means retain the memory;
never optimistically return it to FreeBSD.

## Implementation sequence

1. Freeze this host-neutral request/mapping vocabulary and review its ABI
   layout on 32-bit and 64-bit compilers.
2. Add a trusted in-kernel FKI dispatch path for geometry, allocation,
   metadata, and extent enumeration. Do not expose it to arbitrary callers.
   **Implemented as a kernel-private ops table:** consumers first acquire
   the provider reference, then obtain the static dispatch table. The table
   exposes arena acquire/drop separately from the provider reference so a
   caller can pin an arena while querying and enumerating its extents. The
   current adapter supports fragmented region allocation only, subject to
   the provider's 8 GiB minimum; contiguous allocation returns
   `EOPNOTSUPP`. Extent enumeration is restricted to trusted bootstrap code.
3. **Partially implemented:** `xnubsd_physmem_import()` snapshots and validates a reserved arena's physical ranges, retaining an arena reference. It is not yet invoked by the bootstrap loader. See [xnubsd-physmem-pmap-bootstrap.md](xnubsd-physmem-pmap-bootstrap.md).
4. **Partially implemented:** the geometry planner validates supported 4 KiB/16 KiB granules and derives the translation-table shape. A pmap root and page-table allocator remain unimplemented.
5. Add map/unmap and TLB shootdown with a single bootstrap address space.
6. Add cache and instruction-cache maintenance and W^X transitions.
7. Add high-window transaction semantics.
8. Add stop/quiesce and safe arena release.
9. Validate on FreeBSD 16-CURRENT/ARM64 with 4 KiB and 16 KiB host-page
   kernels and every supported XNU translation-granule pairing.

## Reference

The semantic comparison is pinned to AFK-surf/xnulinux commit
`448198fbc65e2be1d129b220dc6ebfb9a0eef62f`, audited in
[`xnulinux-fki-v5.md`](xnulinux-fki-v5.md). This is an independent
re-specification, not a copy of the Linux host implementation.
