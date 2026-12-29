# Implementation status

This repository contains an early KLD prototype and host-neutral interface
designs. The target is functional parity with xnulinux, adapted to FreeBSD
16-CURRENT/ARM64. The loadable-module layout is consolidated to two KLDs:
the XNU runtime and the FreeBSD FKI host-service provider. This source-level
reorganization is not a claim of a successful FreeBSD build.

See [xnulinux-parity.md](xnulinux-parity.md) for the feature-parity ledger.

| Component | State |
|---|---|
| `xnubsd.ko` | ARM64-only bootstrap consumer; acquires FKI provider, validates host memory geometry, and releases provider reference on unload; does not execute XNU |
| `xnubsd_fki.ko` | FKI provider with capability, PAC-status, PAC-domain, and preliminary memory components; not yet FKI v5 compatible |
| Memory allocator ABI | v0.2 host-neutral arena request, handle, info, extent, and independent host/XNU geometry declarations |
| Memory FKI contract | v0.1 host-neutral allocation and mapping request vocabulary; not exported or callable |
| Memory provider | Preliminary source implementation in `xnubsd_fki.ko`; no FreeBSD build/runtime validation |
| XNU physical-memory inventory | Source implementation added; explicit import only; no runtime validation |
| ARM64 pmap geometry planner | Source implementation derives 4 KiB/16 KiB table layout; no register programming |
| Page-table backing allocator | Source implementation allocates granule-sized PA backing while accounting in host-page units |
| ARM64 descriptor encoders | Source implementation encodes table/page/block descriptors and initial MAIR policy; no hardware validation |
| ARM64 TLBI operand encoders | Pure VA+ASID and ASID-only operand construction with granule alignment, canonical-VA, and ASID-width validation; no TLBI instructions, barriers, or IPIs |
| Inactive ARM64 table hierarchy | Source implementation builds root/intermediate tables and installs page and level-1/level-2 block descriptors through validated FreeBSD direct-map access; inactive map/unmap/protect, transactional block splitting, strict block coalescing, range unmap/protection, and range-aware alias checks; not compiled or executed |
| Independent XNU pmap/TLB | Inactive page/block map/unmap/protect, block split/coalesce, range unmap/protection, and empty-table pruning implemented in source; BBM, SMP shootdown, ASID generation/rollover, cache maintenance, and transition integration are design-only |
| XNU execution | Not implemented |
| Exception/interrupt forwarding | Not implemented |
| PAC hardware key switching | Not implemented |

The inactive builder includes a coalescing path but its metadata invariant is not yet satisfied; see the [known audit findings](maintainer-guide.md#known-audit-findings).

## Consolidation milestone

The build list contains only `xnubsd` and `xnubsd_fki`. The previous
standalone capability, PAC-status, and PAC-domain KLDs have been converted
into internal source components linked into `xnubsd_fki.ko`. The FKI
provider initializes these components in order and unwinds initialized
components if a later initialization step fails. Unload is refused while
cooperating FKI consumers or PAC domains remain.

The FKI host capability ABI no longer defines a fixed 4 KiB page-size
constant. The reference FKI v5 surface has been inventoried in
[xnulinux-fki-v5.md](xnulinux-fki-v5.md): 83 public functions grouped by
execution, memory, CPU/SMP, faults, files, hostcalls, network, and channels.
The current implementation covers only a small subset. Host page size is
reported at runtime. The inventory identifies 4 KiB and 16 KiB as project
target configurations; this is not a validation result.

## Memory allocator milestone

See [memory-interface-v0.2.md](memory-interface-v0.2.md). The design keeps
FreeBSD host-page, XNU VM-page, and ARM64 translation-granule geometry
independent. It specifies a logical arena made of bounded physical extents,
initially targeting a configurable reservation of at least 8 GiB.

The host-neutral allocator ABI and private FreeBSD provider have a
preliminary source implementation inside `xnubsd_fki.ko`. A trusted
kernel-internal dispatch table now connects geometry, fragmented-region
allocation, metadata query, bootstrap-only extent enumeration, and release
to that provider. Consumers must hold an FKI provider reference across the
table lifetime and a separate arena reference while retaining an arena
handle across calls. This is not a guest-callable FKI gate. It allocates a
logical arena as bounded physically contiguous runs using the pinned
no-object allocator, publishes generation-tagged opaque handles only after
all runs succeed, tracks references, and rolls back partial reservations.
Release is limited to unmapped RESERVED arenas, re-zeroes pages, and drops
the allocator-established wire references. The physical extent allocator
uses `VM_ALLOC_NOWAIT`; metadata allocation and mutex use still require
sleepable thread context.

## XNU-facing memory contract milestone

See [xnubsd-memory-fki-contract.md](xnubsd-memory-fki-contract.md) and
[include/xnubsd_memory_fki.h](../include/xnubsd_memory_fki.h). This milestone
defines separate region and physically-contiguous allocation semantics,
opaque arena/address-space/mapping handles, arena-relative mapping requests,
W^X permission rules, semantic memory attributes, and the required
unmap/TLB/reference ordering.

The initial physical-address model uses actual host physical addresses only
as backing addresses disclosed to trusted in-kernel XNU bootstrap code. XNU
must build and own its own page tables; FreeBSD's active page tables and pmap
metadata are never reused or modified. The design also records the
translation-register, ASID, shootdown, cache-maintenance, instruction-cache,
and quiescence requirements.

The memory dispatch table is now implemented for the supported fragmented
region path. The `xnubsd.ko` bootstrap module now declares a dependency on
`xnubsd_fki.ko`, acquires a provider reference, obtains the dispatch table,
and queries host memory geometry at load. It does not reserve memory or
enter XNU. It is a trusted in-kernel API only. It requires the current
provider's 8 GiB minimum reservation and rejects contiguous allocations
with `EOPNOTSUPP`; the backend's bounded extents cannot satisfy the distinct
contiguous-allocation contract. An inactive XNU-owned page-table builder now
supports page/block mappings, split/coalesce, and range unmap/protection, but
it is not connected to the FKI call gate or an active translation regime. No
foreign-call gate, live BBM transaction, TLB shootdown, ASID allocator,
high-window transaction, or active-arena release protocol exists. The
architecture contract is documented in
[arm64-translation-maintenance.md](arm64-translation-maintenance.md); it is
design-only and authorizes no live translation operation. No memory-mapping capability is
advertised.

## Validation status and open gates

The KLD code has not been compiled against FreeBSD 16-CURRENT. No build or
runtime result validates the allocator source, ABI layout, symbol export,
external-KLD linkability, rollback, concurrency, or either host-page
configuration. A source audit of FreeBSD commit
`7d5c3cf5c4aada6bf80b8f9c1416bb7036f2212f` identifies
`vm_page_alloc_noobj_contig()` plus the unmanaged `vm_page_unwire()` path
as the leading candidate for wired, zeroed physical extents. See
[freebsd-16-current-vm-allocation-audit.md](freebsd-16-current-vm-allocation-audit.md).
This is not compile/link/runtime validation.

See [xnubsd-physmem-pmap-bootstrap.md](xnubsd-physmem-pmap-bootstrap.md). The bootstrap KLD now contains an explicit arena-import routine that validates and snapshots physical extents while retaining the arena reference. It is not invoked during module load, and the current bootstrap still does not reserve memory. A geometry planner validates the initial 4 KiB/16 KiB ARM64 translation configuration and derives table levels/index geometry. It rejects 52-bit PA/VA configurations pending LPA2/LVA work. It now includes a hierarchy builder that allocates and zeroes a root table, creates intermediate tables on demand, installs level-3 page descriptors, and provides inactive-only unmap/protect with empty-table pruning. Table pages are accessed only through FreeBSD's ARM64 direct map after per-host-page `PHYS_IN_DMAP()` checks; the code fails closed if any part is absent. This is a host access path, not an XNU mapping. The hierarchy remains inactive and must never be installed in TTBR by this prototype.

No XNU execution code is included in this prototype. The XNU machine layer, loader,
world switch, independent pmap, device bridges, tooling, and integration
tests remain to be ported or independently implemented with license
boundaries preserved.
