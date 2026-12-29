# XNUBSD

![Platform: arm64](https://img.shields.io/badge/platform-arm64-176B87) ![Target: FreeBSD 16-CURRENT](https://img.shields.io/badge/target-FreeBSD%2016--CURRENT-9B2020) ![Status: research prototype](https://img.shields.io/badge/status-unbuilt%20kernel%20prototype-D97706) ![License: BSD 3-Clause](https://img.shields.io/badge/license-BSD%203--Clause-2563EB)

**An ARM64-only hosted-XNU research project for native FreeBSD/arm64.**

XNUBSD is being developed toward functional parity with xnulinux, adapted
for native FreeBSD/arm64 and the FreeBSD 16-CURRENT kernel environment.

XNUBSD investigates hosting an ARM64 XNU kernel inside native FreeBSD without
a hypervisor or Linuxulator. The repository contains an early two-KLD source
prototype; it does not yet execute XNU.

## Contents

- [Scope and platform constraints](#scope-and-platform-constraints)
- [Architecture at a glance](#architecture-at-a-glance)
- [Source tree and documentation map](#source-tree-and-documentation-map)
- [Current implementation boundary](#current-implementation-boundary)
- [Build and checks](#build-and-checks)
- [Safety](#safety)
- [Acknowledgements](#acknowledgements)
- [XNU provenance and attribution](#xnu-provenance-and-attribution)
- [Licensing](#licensing)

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

## Architecture at a glance

```mermaid
flowchart LR
  subgraph B["Bootstrap KLD · xnubsd.ko"]
    BOOT["Module load: acquire FKI, query geometry"]
    INV["Physical extent inventory"]
    PT["Inactive ARM64 table hierarchy"]
    ENC["Descriptor and pure TLBI operand encoders"]
    INV --> PT
    PT --> ENC
  end
  subgraph F["Host provider · xnubsd_fki.ko"]
    FKI["Trusted in-kernel dispatch + references"]
    MEM["Fragmented physical arena"]
    CAP["Capabilities / time / random / log"]
    PAC["PAC UNKNOWN + inert key storage"]
    FKI --> MEM
    FKI --> CAP
    FKI --> PAC
  end
  BOOT -->|"Actual load path"| FKI
  INV -.->|"Explicit import; not called at load"| MEM
  MEM --> VM["FreeBSD wired physical pages"]
  PT -.->|"No activation / no world switch"| GAP["XNU execution — absent"]
  classDef current fill:#174C67,color:#fff,stroke:#7DD3FC
  classDef boundary fill:#793B12,color:#fff,stroke:#FDBA74
  class BOOT,FKI,MEM,CAP,PAC,VM current
  class INV,PT,ENC,GAP boundary
```

Arrows describe source dependencies or explicit design boundaries, **not**
a running XNU environment. See the [maintenance guide](docs/maintainer-guide.md)
for ownership, teardown, inactive translation and known audit findings.

## Source tree and documentation map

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

### Documentation index

| Start here | Reference |
|---|---|
| Architecture, ownership, review gates | [Maintainer guide](docs/maintainer-guide.md), [Module reference](docs/module-reference.md) |
| What's present and what remains missing | [Implementation status](docs/implementation-status.md), [xnulinux parity ledger](docs/xnulinux-parity.md), [FKI v5 inventory](docs/xnulinux-fki-v5.md) |
| FKI and memory contracts | [FKI v0.3](docs/fki-v0.3.md), [FKI v0.2](docs/fki-v0.2.md), [Memory v0.2](docs/memory-interface-v0.2.md), [Memory v0.1](docs/memory-interface-v0.1.md), [Memory FKI contract](docs/xnubsd-memory-fki-contract.md) |
| Translation implementation and design | [Physical inventory and pmap bootstrap](docs/xnubsd-physmem-pmap-bootstrap.md), [ARM64 translation maintenance](docs/arm64-translation-maintenance.md) |
| FreeBSD compatibility audits | [VM allocation](docs/freebsd-16-current-vm-allocation-audit.md), [TLB and SMP](docs/freebsd-arm64-tlb-audit.md) |
| Testing, safety, and contributions | [Validation matrix](docs/validation-matrix.md), [Security](SECURITY.md), [Contributing](CONTRIBUTING.md), [Provenance](docs/third-party-notices.md) |
| Offline overview | [xnubsd(7)](man/xnubsd.7) (source; render with `mandoc -T utf8 man/xnubsd.7`) |

## Current implementation boundary

The current prototype contains a bootstrap boundary, a snapshot of basic host
properties, a small kernel-internal FKI service subset (capability query,
monotonic time, random bytes, bounded text logging), opaque storage for the
five architectural PAC key pairs, a preliminary physical-memory arena
provider, and an inactive XNU-owned ARM64 translation-table builder. The
builder contains page and L1/L2 block mapping, split/coalesce, range unmap,
and range protection, but it is not activated and has not been built or
executed against FreeBSD. These are scaffolding, not parity-level implementations. In particular, a source review found an incomplete block-coalescing metadata update; see the [known audit findings](docs/maintainer-guide.md#known-audit-findings).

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
