# Implementation status

This repository contains an early KLD prototype and host-neutral interface
designs. The target is functional parity with xnulinux, adapted to FreeBSD
16-CURRENT/ARM64. The loadable-module layout is consolidated to two KLDs:
the XNU runtime and the FreeBSD FKI host-service provider. This source-level
reorganization is not a claim of a successful FreeBSD build.

See [xnulinux-parity.md](xnulinux-parity.md) for the feature-parity ledger.

| Component | State |
|---|---|
| `xnubsd.ko` | ARM64-only bootstrap module; intended XNU runtime boundary |
| `xnubsd_fki.ko` | FKI provider with capability, PAC-status, PAC-domain, and preliminary memory components; not yet FKI v5 compatible |
| Memory ABI | v0.2 host-neutral request, handle, info, extent, and independent host/XNU geometry declarations |
| Memory provider | Preliminary source implementation in `xnubsd_fki.ko`; no FreeBSD build/runtime validation |
| XNU execution | Not implemented |
| Independent XNU pmap/TLB | Not implemented |
| Exception/interrupt forwarding | Not implemented |
| PAC hardware key switching | Not implemented |

## Consolidation milestone

The build list contains only `xnubsd` and `xnubsd_fki`. The previous
standalone capability, PAC-status, and PAC-domain KLDs have been converted
into internal source components linked into `xnubsd_fki.ko`. The FKI
provider initializes these components in order and unwinds initialized
components if a later initialization step fails. Unload is refused while
cooperating FKI consumers or PAC domains remain.

The FKI host capability ABI no longer defines a fixed 4 KiB page-size
constant. The reference FKI v5 surface has now been inventoried in
[xnulinux-fki-v5.md](xnulinux-fki-v5.md): 83 public functions grouped by
execution, memory, CPU/SMP, faults, files, hostcalls, network, and channels.
The current implementation covers only a small subset. Host page size is reported at runtime. The inventory identifies
4 KiB and 16 KiB as project target configurations; this flag is not a
validation result.

## Memory-interface milestone

See [memory-interface-v0.2.md](memory-interface-v0.2.md). The design keeps
FreeBSD host-page, XNU VM-page, and ARM64 translation-granule geometry
independent. It specifies a logical arena made of bounded physical extents,
initially targeting a configurable reservation of at least 8 GiB.

The host-neutral ABI and private FreeBSD provider now have a preliminary
implementation inside `xnubsd_fki.ko`. It allocates a logical arena as
bounded physically contiguous runs using the pinned no-object allocator,
publishes generation-tagged opaque handles only after all runs succeed,
tracks references, and rolls back partial reservations. Release is limited to
unmapped RESERVED arenas, re-zeroes pages, and drops the allocator-established
wire references. The physical extent allocator uses `VM_ALLOC_NOWAIT` to avoid unbounded
sleep/retry when physical fragmentation prevents a large contiguous run.
Metadata allocation and mutex use still require sleepable thread context.

This is source implementation only. No FreeBSD KLD build has verified symbol
export or linkability, and no runtime test has exercised allocation, rollback,
or release. XNU pmap integration, ACTIVE-state transitions, and the foreign
extent-enumeration transport remain unimplemented.

## Known engineering caveats

The KLD code has not been compiled against the FreeBSD 16-CURRENT source tree.
API names, include paths, module dependencies, sysctl registration, VM
allocator semantics, 4 KiB/16 KiB page configurations, and loader behavior
must be checked against the exact pinned target revision. A source audit of
FreeBSD commit `7d5c3cf5c4aada6bf80b8f9c1416bb7036f2212f` now identifies
`vm_page_alloc_noobj_contig()` plus the unmanaged `vm_page_unwire()` path as
the leading candidate for wired, zeroed physical extents. See
[freebsd-16-current-vm-allocation-audit.md](freebsd-16-current-vm-allocation-audit.md).
This is not yet a compile/link/runtime validation; exported-symbol availability,
external-KLD module compatibility, runtime rollback under memory pressure,
concurrency, and hardware testing remain open.

No XNU code is included in this prototype. The XNU machine layer, loader,
world switch, device bridges, tooling, and integration tests remain to be
ported or independently implemented with license boundaries preserved.
