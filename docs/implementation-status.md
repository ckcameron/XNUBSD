# Implementation status

This repository contains the initial KLD source tree and the first host-neutral
physical-memory arena interface. This is a source-level milestone, not a claim
of a successful FreeBSD build.

| Component | State |
|---|---|
| `xnubsd.ko` | ARM64-only bootstrap module |
| `xnubsd_caps.ko` | Load-time host capability snapshot |
| `xnubsd_fki.ko` | Limited in-kernel FKI service provider |
| `xnubsd_pauth.ko` | Explicit UNKNOWN PAC status; no privileged probe |
| `xnubsd_pauth_domain.ko` | Five-key inert storage and zeroization |
| Memory ABI | v0.1 host-neutral request, handle, info, and extent declarations |
| Memory provider | Not implemented; no physical pages are allocated or reserved |
| XNU execution | Not implemented |
| Independent XNU pmap/TLB | Not implemented |
| Exception/interrupt forwarding | Not implemented |
| PAC hardware key switching | Not implemented |

## Memory-interface milestone

See [memory-interface-v0.1.md](memory-interface-v0.1.md). The design uses a
logical arena made of bounded physical extents, initially targeting a
configurable reservation of at least 8 GiB. It deliberately avoids requiring
one physically contiguous 8 GiB range. Reservation is explicit, all-or-nothing,
zero-before-exposure, and pinned for the lifetime of the XNU consumer.

The headers define the intended host-neutral ABI and private FreeBSD kernel
provider calls. They are declarations only; the allocator, rollback path,
handle registry, reference management, and XNU mapping integration remain
unimplemented.

## Known engineering caveats

The KLD code has not been compiled against a specific FreeBSD branch. API
names, include paths, module dependencies, sysctl macros, and loader behavior
must be checked against the actual target source tree. The VM allocator API
and release semantics must be verified against the exact FreeBSD revision
before implementation.

No XNU code is included in this import. The project still needs a
source-level comparison with xnulinux to define the shared XNU patch layer and
a clean, license-preserving FreeBSD host implementation.
