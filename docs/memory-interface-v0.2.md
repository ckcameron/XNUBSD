# XNUBSD physical-memory interface v0.2

## Purpose and platform geometry

The memory provider reserves a private physical-memory arena for hosted XNU
while FreeBSD remains the host kernel. The provider is a FreeBSD-side
implementation detail. XNU sees only a host-neutral FKI contract; it must not
include FreeBSD VM headers or depend on `vm_page_t`, `vm_object_t`,
`vm_map_t`, or allocator-private structures.

The compatibility baseline is FreeBSD 16-CURRENT/ARM64. Both 4 KiB and
16 KiB FreeBSD host base-page configurations are target configurations.
The exact 16 KiB kernel configuration, boot path, and module-loading behavior
must be validated against the pinned FreeBSD source revision.

There are three distinct geometry values:

1. **Host base page:** FreeBSD's VM allocation and ownership granule, reported
   from the running host kernel.
2. **XNU VM page:** the page size for which the hosted XNU kernel was built
   and which its VM subsystem manages.
3. **XNU translation granule:** the ARM64 stage-1 translation granule used by
   the XNU world when it owns the relevant translation registers.

They must never be silently treated as the same value. The ABI reports them
separately. Unknown XNU geometry is represented as zero with its known flag
clear; it is not guessed from the host's `PAGE_SIZE`.

The reference xnulinux README currently describes a 4 KiB Linux host. Its
16 KiB-related XNU and graphics patches are context-specific and do not prove
that its Linux host base-page requirement has changed. Supporting a 16 KiB
FreeBSD host is therefore an explicit XNUBSD porting requirement.

## Ownership model

1. FreeBSD owns all physical memory before a reservation succeeds.
2. A successful reserve transfers exclusive allocation ownership of the
   returned host pages to the XNUBSD memory provider. The pages remain
   wired/pinned and unavailable to ordinary FreeBSD VM reclamation.
3. The provider retains authoritative allocation metadata and lifetime
   references. XNU receives an opaque arena handle through FKI.
4. The provider may disclose a read-only list of physical extents to the
   trusted XNU bootstrap path. The list is not a FreeBSD kernel pointer and
   does not confer allocator ownership.
5. XNU eventually maps those extents into its own pmap. That mapping mechanism
   is a separate milestone; this interface does not create an XNU pmap or
   authorize direct manipulation of FreeBSD page tables.
6. Release is legal only before XNU has installed mappings or retained
   references. Teardown must stop XNU, remove all XNU mappings, complete
   required TLB invalidations, and prove no CPU can still access the arena.
   Until that protocol exists, release must remain disabled for ACTIVE arenas.

## Allocation shape and alignment

The arena is a logical collection of physical extents, not one giant
physically-contiguous allocation. The default policy should allocate bounded
extents (initial design ceiling: 256 MiB each) to avoid requiring one
physically-contiguous 8 GiB range.

- Every allocation and extent boundary is aligned to the actual host base
  page size.
- `alignment_bytes` must be a power of two and a multiple of the host base
  page size.
- Every extent length is a multiple of the host base page size.
- XNU-specific alignment requirements are additional constraints and must be
  validated when constructing XNU mappings.
- The provider reports host, XNU, and translation-granule geometry; it does
  not assume that an extent aligned for FreeBSD is automatically suitable for
  every XNU mapping.
- The implementation must test each supported host/XNU page-size pairing
  rather than infer compatibility from arithmetic alone.

The provider must validate nonzero size, overflow, extent limits, alignment,
and flags; allocate bounded chunks; zero memory before exposure; roll back all
prior allocations if a chunk fails; and retain enough metadata to release each
allocation through the matching FreeBSD VM API. It must avoid interrupt
context and respect FreeBSD's VM reserve policy. The 256 MiB extent ceiling is
a policy default, not a FreeBSD API guarantee.

## ABI objects

- `include/xnubsd_memory.h` is host-neutral and contains fixed-width fields
  only. It exposes no kernel pointers or FreeBSD object layouts.
- `include/xnubsd_memory_kern.h` is private to FreeBSD kernel consumers.
- `xnubsd_memory_get_geometry()` reports host and known XNU geometry.
- `xnubsd_memory_reserve()` creates an all-or-nothing arena reservation.
- `xnubsd_memory_query()` returns immutable reservation metadata.
- `xnubsd_memory_get_extent()` exposes one physical extent to trusted
  bootstrap code.
- `xnubsd_memory_acquire/drop()` manage provider-owned references.
- `xnubsd_memory_release()` releases only an eligible inactive reservation.

Structures are versioned and size-tagged. Reserved fields must be zero on
input and ignored on output. ABI v0.2 removes the fixed 4096-byte page-size
constant and adds explicit host/XNU/translation geometry. It is a pre-provider
interface revision, so no compatibility promise to an implemented v0.1
provider is required.

## State machine

`NONE -> RESERVED -> ACTIVE -> RELEASING -> NONE`

- RESERVED: allocation complete; pages are pinned and owned by the provider.
- ACTIVE: an XNU consumer has begun using the arena.
- RELEASING: teardown is underway; new references and mappings are rejected.
- A RESERVED arena may be released after references reach zero.
- An ACTIVE arena may not be released until a future shutdown protocol proves
  mappings are gone and all relevant TLB invalidations have completed.
- Failed reservation returns to NONE and exposes no handle.

## Correctness and security

- Never accept caller-supplied physical addresses as allocations.
- Never return a host page to FreeBSD while XNU can still access any part of it.
- Validate opaque handles against provider-owned records and generation state.
- Prevent stale-handle reuse and double release.
- Serialize state transitions and reference changes.
- Do not expose host virtual addresses to XNU.
- Physical extents alone do not establish cacheability, shareability,
  translation attributes, or DMA properties.
- Do not claim host/XNU page-size interoperability until the XNU pmap path and
  hardware translation configuration have been tested.
- Keep host PAC state and pmap ownership independent of this memory interface.

## FreeBSD VM integration

Allocator signatures, allocation flags, wiring semantics, and matching release
operations have been audited against the pinned source snapshot documented in
[freebsd-16-current-vm-allocation-audit.md](freebsd-16-current-vm-allocation-audit.md).
At that snapshot, `vm_page_alloc_noobj_contig()` is the leading candidate for
bounded physical extents: it returns unmanaged pages, supports wired and
zeroed allocation, and has a matching unmanaged-page unwire path through
`vm_page_unwire()`. This is a source-level finding, not a KLD build result.

Do not edit `vm_page` internals or VM queues. Do not use an assumed generic
free routine. The allocator implementation itself iterates the returned run
as `m_ret` through `&m_ret[npages]`, supporting the same descriptor-array
iteration used by this provider. The provider implementation is now present,
but the exact target checkout must be re-audited and symbol export,
out-of-tree module linkability, runtime rollback, memory-pressure behavior,
and 4 KiB/16 KiB boot behavior remain open gates.

## Implementation sequence

1. Pin the exact FreeBSD 16-CURRENT source revision and document the 4 KiB
   and 16 KiB kernel configurations. The source audit is pinned; target-build
   checkout identity still needs to be recorded.
2. Re-audit allocator APIs and confirm that the required symbols are exported
   to external KLDs.
3. Compile the provider and fix all target-branch API and linkage issues.
4. Test geometry reporting, overflow, alignment, rollback, stale handles,
   duplicate release, references, and extent bounds under real memory pressure.
5. Test both host-page configurations on disposable ARM64 hardware.
6. Add FKI transport for geometry, arena metadata, and trusted extent
   enumeration.
7. Implement and validate XNU pmap bootstrap independently of FreeBSD pmap.

## Current status

The provider source is now implemented in `kmod/xnubsd_fki/xnubsd_memory.c`
and linked into the existing FKI KLD. It uses bounded no-object contiguous
allocations, generation-tagged opaque handles, reference accounting, and
all-or-nothing publication with rollback. The physical extent allocator uses `VM_ALLOC_NOWAIT` even though the pinned
API also supports `VM_ALLOC_WAITOK`. This avoids unbounded sleep/retry on
fragmented physical memory. Metadata allocation and mutex use still require
sleepable thread context. Release is restricted
to RESERVED arenas and zeroes each page before unwiring it.

This remains an unbuilt implementation. Exported-symbol availability,
external-KLD linkability, concurrency under a real kernel, memory pressure,
and both host-page configurations are unverified. No XNU pmap or foreign
extent transport exists yet.
