# XNUBSD physical-memory interface v0.1

## Purpose and boundary

The memory provider will reserve a private physical-memory arena for the hosted
XNU instance while FreeBSD remains the host kernel.  The provider is a
FreeBSD-side implementation detail.  XNU must see only a host-neutral FKI
contract; it must not include FreeBSD VM headers or depend on `vm_page_t`,
`vm_object_t`, `vm_map_t`, or allocator-private structures.

The initial platform contract is ARM64 with a 4 KiB host base page.  The
initial target reservation is at least 8 GiB, configurable at bootstrap.
This is a target size, not an instruction to allocate 8 GiB when a KLD loads.
Reservation must be explicit and must fail cleanly if the host cannot satisfy
it without violating FreeBSD's memory-reserve policy.

## Ownership model

1. FreeBSD owns all physical memory before a reservation succeeds.
2. A successful reserve operation transfers exclusive allocation ownership
   of the returned pages to the XNUBSD memory provider.  The pages remain
   wired/pinned and unavailable to ordinary FreeBSD VM reclamation.
3. The provider retains the authoritative allocation metadata and lifetime
   references.  XNU receives an opaque arena handle through the FKI boundary.
4. The provider may disclose a read-only list of physical extents to the
   trusted XNU bootstrap path.  The list is not a FreeBSD kernel pointer and
   does not confer allocator ownership.
5. XNU will eventually map those extents into its own pmap.  That mapping
   mechanism is a separate milestone; this interface does not create an XNU
   pmap or authorize direct manipulation of FreeBSD page tables.
6. Release is legal only before XNU has installed mappings or otherwise
   retained references.  Teardown must first stop XNU, remove all XNU mappings,
   complete required TLB invalidations, and prove that no CPU can still access
   the arena.  Until that protocol exists, production release must remain
   disabled for ACTIVE arenas.

## Allocation shape

The arena is a logical collection of physical extents, not one giant
physically-contiguous allocation.  The default policy should allocate
bounded extents (initial design ceiling: 256 MiB each) to avoid requiring an
8 GiB contiguous physical run.  Every extent is page-aligned, non-overlapping,
and wholly contained in the host's managed physical-memory ranges.

The provider must:
- Validate nonzero size, 4 KiB alignment, overflow, extent limits, and flags.
- Enforce the configured minimum/maximum reservation policy.
- Allocate in bounded chunks and track every page/extent.
- Zero memory before exposing it to XNU.
- Roll back every prior allocation if any chunk fails; partial success is not
  exposed to callers.
- Keep enough metadata to release each allocation through the matching
  FreeBSD VM API.
- Avoid allocating from interrupt context.
- Avoid starving FreeBSD: respect the target branch's VM allocation classes
  and reserve thresholds, and do not silently use emergency/system allocation
  classes to satisfy a large reservation.
- Keep provider metadata outside the reserved arena.
- Make reserve/release serialized and handle operations reference-safe.

The 256 MiB extent ceiling is a policy default, not a FreeBSD API guarantee.
The implementation must confirm the selected VM allocator's exact semantics
against the pinned FreeBSD source revision before using it.

## ABI objects

- `include/xnubsd_memory.h` is host-neutral and contains only fixed-width
  fields. Handles are opaque 64-bit values. The ABI intentionally contains no
  kernel pointers or FreeBSD object layouts.
- `include/xnubsd_memory_kern.h` is private to FreeBSD kernel consumers.
- `struct xnubsd_memory_request` describes a reservation request.
- `struct xnubsd_memory_info` reports reservation state and extent count.
- `struct xnubsd_memory_extent` reports one physical range to the trusted
  bootstrap path; callers enumerate by index.

All structures are versioned and size-tagged. Reserved fields must be zero on
input and ignored on output, allowing compatible extension.

## State machine

`NONE -> RESERVED -> ACTIVE -> RELEASING -> NONE`

- RESERVED: allocation complete; pages are pinned and owned by the provider.
- ACTIVE: at least one XNU bootstrap consumer has begun using the arena.
- RELEASING: teardown is underway; new references and mappings are rejected.
- A RESERVED arena may be released after its references reach zero.
- An ACTIVE arena may not be released until the future XNU shutdown protocol
  proves mappings are gone and all relevant TLB invalidations have completed.
- Failed reservation returns to NONE and exposes no handle.

The v0.1 declarations define the intended interface; they are not yet backed
by an allocator implementation. The provider must not claim isolation until
page ownership, wiring, zeroing, rollback, and lifecycle tests are implemented.

## Security and correctness constraints

- Never accept a caller-supplied physical address as an allocation.
- Never return a page to FreeBSD while XNU can still map or access it.
- Do not treat a handle as unforgeable merely because it is 64 bits; validate
  it against provider-owned records and generation state.
- Prevent stale-handle reuse and double release.
- Serialize state transitions and use reference counting for active consumers.
- Do not expose host virtual addresses to XNU.
- Physical extents are metadata only; they do not establish cacheability,
  shareability, stage-1 translation, or DMA properties.
- The host's PAC state and pmap remain independent of this memory interface.

## FreeBSD VM integration research

The current FreeBSD VM interface exposes page allocation primitives such as
`vm_page_alloc_contig()` and `vm_page_alloc_noobj_contig()`, with allocation
classes and optional wiring/zeroing flags varying by branch. These interfaces
must be checked against the exact FreeBSD branch selected for XNUBSD. A single
contiguous allocation is not appropriate for the full arena; bounded extents
are the intended strategy.

The provider must not directly edit `vm_page` fields or manipulate VM queues.
It must use supported VM APIs and the matching release operation for the
chosen allocation path. No allocator call is committed in v0.1 because the
repository has not yet been compiled against a pinned FreeBSD/arm64 source
tree.

## Implementation sequence

1. Pin the supported FreeBSD source branch and verify allocator signatures,
   flags, object requirements, and release semantics.
2. Implement a private reservation provider with bounded extents, complete
   rollback, zeroing, ownership records, generation-tagged handles, and
   serialized lifecycle.
3. Add unit/source tests for overflow, alignment, partial-allocation rollback,
   stale handles, duplicate release, reference handling, and extent bounds.
4. Compile the KLD on FreeBSD/arm64 and test reserve/release under memory
   pressure on disposable hardware.
5. Add the FKI transport for arena metadata and extent enumeration.
6. Only then design XNU-side physical map bootstrap and independent pmap/TLB
   integration.

## Current status

Interface specification and headers only. No physical pages are allocated,
reserved, wired, mapped, or transferred by this change.
