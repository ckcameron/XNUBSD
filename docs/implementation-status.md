# Implementation status

This repository contains an early KLD prototype and host-neutral interface designs.
The target is functional parity with xnulinux, adapted to FreeBSD 16-CURRENT/ARM64.
This is a source-level milestone, not a claim of a successful FreeBSD build.
See [xnulinux-parity.md](xnulinux-parity.md) for the workstream ledger.

| Component | State |
|---|---|
| `xnubsd.ko` | ARM64-only bootstrap module; intended XNU runtime boundary |
| `xnubsd_fki.ko` | Limited in-kernel FKI service provider; intended FreeBSD host-services boundary |
| Other existing prototype KLDs | Transitional scaffolding; planned consolidation into the two-module architecture |
| Memory ABI | v0.2 host-neutral request, handle, info, extent, and independent host/XNU geometry declarations |
| Memory provider | Not implemented; no physical pages are allocated or reserved |
| XNU execution | Not implemented |
| Independent XNU pmap/TLB | Not implemented |
| Exception/interrupt forwarding | Not implemented |
| PAC hardware key switching | Not implemented |

## Memory-interface milestone

See [memory-interface-v0.2.md](memory-interface-v0.2.md). The design uses a
logical arena made of bounded physical extents, initially targeting a
configurable reservation of at least 8 GiB. It deliberately avoids requiring
one physically contiguous 8 GiB range. Reservation is explicit, all-or-nothing,
zero-before-exposure, and pinned for the lifetime of the XNU consumer.

The headers define the intended host-neutral ABI and private FreeBSD kernel
provider calls. They are declarations only; the allocator, rollback path,
handle registry, reference management, and XNU mapping integration remain
unimplemented.

## Known engineering caveats

The KLD code has not been compiled against the FreeBSD 16-CURRENT source tree.
API names, include paths, module dependencies, sysctl macros, VM allocator
semantics, 4 KiB/16 KiB page configurations, and loader behavior must be checked
against the exact pinned target revision. The VM allocator API
and release semantics must be verified against the exact FreeBSD revision
before implementation.

No XNU code is included in this prototype. The project now tracks reference
capabilities in [xnulinux-parity.md](xnulinux-parity.md). The XNU machine layer,
loader, world switch, device bridges, tooling, and integration tests remain to
be ported or independently implemented with license boundaries preserved.
