# XNUBSD

**An ARM64-only hosted-XNU research project for native FreeBSD/arm64.**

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
- `include` — host-neutral FKI ABI and kernel-private interfaces.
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

Not implemented: reserved physical-memory management, independent XNU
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
linkage, ABI compatibility, or runtime safety. This initial import has **not**
been compiled or loaded on FreeBSD/arm64.

## Safety

This is experimental kernel software. A defect can panic the host or corrupt
memory. Test only on disposable or recoverable hardware with console access
and backups. See [SECURITY.md](SECURITY.md) and
[docs/validation-matrix.md](docs/validation-matrix.md).

## Licensing

The existing BSD 3-Clause repository license is retained for this project
scaffolding and FreeBSD-side prototype. Any future XNU-derived source or
patches must retain the applicable Apple Public Source License terms and
provenance. Do not copy Linux GPL host implementation code into this tree.
