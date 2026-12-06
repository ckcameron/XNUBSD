# XNUBSD

**An ARM64-only hosted-XNU research project for native FreeBSD/arm64.**

XNUBSD now includes a host-neutral physical-memory arena interface design;
its FreeBSD allocator provider is not yet implemented.

XNUBSD investigates hosting an ARM64 XNU kernel inside native FreeBSD without
a hypervisor or Linuxulator. The repository now contains an initial KLD source
prototype; it does not yet execute XNU.

## Scope and platform constraints

- AArch64/arm64 only; no amd64 target.
- Initial design requires a 4 KiB host base page size.
- PAC must be available and enabled on every CPU admitted to XNU.
- Apple Silicon M1+ and NVIDIA DGX Spark/GB10 are reference hardware classes
  from xnulinux, not proof that native FreeBSD works on every such system.
- Port FKI contracts and semantics, not GPL-licensed Linux host code.
- Keep FreeBSD host implementation and APSL-licensed XNU-derived changes
  separately identifiable.

## Source tree

- `kmod/xnubsd` — bootstrap KLD.
- `kmod/xnubsd_caps` — load-time host capability snapshot.
- `kmod/xnubsd_fki` — initial host-service subset.
- `kmod/xnubsd_pauth` — conservative PAC status placeholder.
- `kmod/xnubsd_pauth_domain` — inert five-key PAC domain storage.
- `include` — host-neutral FKI and memory ABIs plus kernel-private interfaces.
- `tests/check-source.sh` — portable source-contract checks.
- `docs` — architecture, validation, and implementation notes.

## Current implementation boundary

The KLDs provide a bootstrap boundary, a snapshot of basic host properties,
a small kernel-internal FKI service subset (capability query, monotonic time,
random bytes, bounded text logging), and opaque storage for the five
architectural PAC key pairs.

The PAC module intentionally reports **UNKNOWN**. A generic KLD must not
assume that reading privileged feature registers is safe or that hardware
feature presence means FreeBSD has enabled the feature. PAC key storage does
not install keys into registers and does not isolate XNU's key domain.

Not implemented: physical-memory reservation, independent XNU
pmap/TLB ownership, CPU entry/exit assembly, PAC key save/install/restore,
exception and interrupt forwarding, IPI routing, XNU kernel collection
loading, or device bridges. No XNU code is entered.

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

See [docs/third-party-notices.md](docs/third-party-notices.md) for the
project's attribution and source-provenance policy.

## Licensing

The existing BSD 3-Clause repository license applies to XNUBSD-authored
scaffolding and FreeBSD-side code unless a file states otherwise. It does not
relicense third-party code. Any XNU-derived source or modifications must
retain the applicable Apple copyright notices, APSL terms, and provenance.
Any FreeBSD-derived source must retain its applicable notices and license
terms. Do not copy Linux GPL host implementation code into this tree.
