# XNUBSD

**An ARM64-only hosted-XNU research project for native FreeBSD/arm64.**

XNUBSD is being developed toward functional parity with xnulinux, adapted
for native FreeBSD/arm64 and the FreeBSD 16-CURRENT kernel environment.

XNUBSD investigates hosting an ARM64 XNU kernel inside native FreeBSD without
a hypervisor or Linuxulator. The repository contains an early two-KLD source
prototype; it does not yet execute XNU.

## Scope and platform constraints

- AArch64/arm64 only; no amd64 target.
- FreeBSD 16-CURRENT/arm64 is the compatibility baseline.
- 4 KiB and 16 KiB host base-page configurations are compatibility targets;
  host and XNU page geometry must remain independent.
- PAC must be available and enabled on every CPU admitted to XNU.
- Apple Silicon M1+ and NVIDIA DGX Spark/GB10 are reference hardware classes
  from xnulinux, not proof that native FreeBSD works on every such system.
- Port FKI contracts and semantics, not GPL-licensed Linux host code.
- Keep FreeBSD host implementation and APSL-licensed XNU-derived changes
  separately identifiable.

## Source tree

- `kmod/xnubsd` — XNU bootstrap consumer; acquires the FKI provider and queries host memory geometry, but does not enter XNU.
- `kmod/xnubsd_fki` — FreeBSD host-service provider module, with internal capability, PAC, and preliminary physical-memory arena components.
- Capabilities, memory, CPU, PAC, and device services are internal components,
  not separate KLDs unless a concrete isolation or lifecycle requirement emerges.
- `include` — host-neutral FKI and memory ABIs plus kernel-private interfaces.
- `tests/check-source.sh` — portable source-contract checks.
- `docs` — architecture, validation, implementation notes, the complete
  [xnulinux FKI v5 porting map](docs/xnulinux-fki-v5.md), and the
  [ARM64 translation-maintenance design](docs/arm64-translation-maintenance.md),
  and the [FreeBSD ARM64 TLB/SMP source audit](docs/freebsd-arm64-tlb-audit.md).

## Current implementation boundary

The current prototype contains a bootstrap boundary, a snapshot of basic host
properties, a small kernel-internal FKI service subset (capability query,
monotonic time, random bytes, bounded text logging), opaque storage for the
five architectural PAC key pairs, a preliminary physical-memory arena
provider, and an inactive XNU-owned ARM64 translation-table builder. The
builder supports page and L1/L2 block mappings, split/coalesce, range unmap,
and range protection, but it is not activated and has not been built or
executed against FreeBSD. These are scaffolding, not parity-level implementations.

The PAC component intentionally reports **UNKNOWN**. A generic KLD must not
assume that reading privileged feature registers is safe or that hardware
feature presence means FreeBSD has enabled the feature. PAC key storage does
not install keys into registers and does not isolate XNU's key domain.

Pure ARM64 VA+ASID and ASID-only TLBI operand encoders exist, but they do not
issue instructions. Not implemented: active independent XNU pmap/TLB
ownership, live BBM and SMP shootdown, ASID allocation/rollover, CPU
entry/exit assembly, PAC key
save/install/restore, exception and interrupt forwarding,
IPI routing, XNU kernel collection loading, or device bridges. Physical-memory
reservation and inactive page-table construction exist only as unbuilt source
prototypes; no XNU mapping is active and no extent transport or XNU execution
path exists. No XNU code is entered.

## Build and checks

Build on a matching FreeBSD/arm64 system using the exact target kernel source
or build tree:

```sh
make
```

Run portable source checks on any POSIX development host:

```sh
sh tests/check-source.sh
```

The source checks do not establish C correctness, FreeBSD API compatibility,
linkage, ABI compatibility, or runtime safety. The KLD source has **not**
been compiled or loaded on FreeBSD/arm64.

## Safety

This is experimental kernel software. A defect can panic the host or corrupt
memory. Test only on disposable or recoverable hardware with console access
and backups. See [SECURITY.md](SECURITY.md) and
[docs/validation-matrix.md](docs/validation-matrix.md).

## Acknowledgements

XNUBSD acknowledges and thanks the developers and contributors to
[AFK-surf/xnulinux](https://github.com/AFK-surf/xnulinux). That project is
the principal architectural reference for this effort, particularly its
ARM64 hosted-XNU approach and the separation of XNU-facing functionality
from host-kernel services through the Foreign Kernel Interface (FKI).
XNUBSD adapts those architectural ideas to the FreeBSD kernel environment;
it is an independent implementation, not a port of the Linux host-kernel
code. This acknowledgement recognizes the project's technical influence
and does not imply endorsement by its maintainers.

## XNU provenance and attribution

XNUBSD is an independent research and porting effort. It builds on the
architecture and source history of Apple's XNU kernel; it is not an Apple
project and is not endorsed by Apple or Carnegie Mellon University.

- **XNU source:** [Apple's official XNU source repository](https://github.com/apple-oss-distributions/xnu).
- **Apple attribution:** XNU is part of Darwin and is published by Apple.
  Apple-originated source files and modifications remain subject to the
  applicable notices and license terms in those files, including the
  [Apple Public Source License 2.0 (APSL-2.0)](https://opensource.apple.com/apsl/).
- **Carnegie Mellon University attribution:** XNU incorporates the Mach
  kernel, which was developed at Carnegie Mellon University. The Mach
  heritage is acknowledged here; this does not imply that Carnegie Mellon
  University authored or endorses XNUBSD.
- **FreeBSD attribution:** XNU also incorporates BSD components, including
  code with FreeBSD lineage. Any imported or adapted FreeBSD-originated code
  must retain its original copyright and license notices.

See [docs/xnulinux-parity.md](docs/xnulinux-parity.md) for the feature-parity
ledger and [docs/third-party-notices.md](docs/third-party-notices.md) for the
project's attribution and source-provenance policy.

## Licensing

The existing BSD 3-Clause repository license applies to XNUBSD-authored
scaffolding and FreeBSD-side code unless a file states otherwise. It does not
relicense third-party code. Any XNU-derived source or modifications must
retain the applicable Apple copyright notices, APSL terms, and provenance.
Any FreeBSD-derived source must retain its applicable notices and license
terms. Do not copy Linux GPL host implementation code into this tree.
