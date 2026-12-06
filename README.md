# XNUBSD

**An ARM64-only hosted-XNU research project for native FreeBSD/arm64.**

XNUBSD is a research prototype intended to host an ARM64 XNU kernel inside
FreeBSD without a hypervisor or Linuxulator. The repository currently contains
a KLD bootstrap and experimental host-service, capability-inventory, and
pointer-authentication components. It does **not** execute XNU.

## Current implementation snapshot

- `xnubsd.ko`: ARM64-only load/unload bootstrap.
- `xnubsd_caps.ko`: load-time snapshot of page size, online CPU count, and
  installed physical memory.
- `xnubsd_fki.ko`: limited FKI v0.2 services: capability query, monotonic
  time, kernel CSPRNG, bounded diagnostic logging, and consumer references.
- `xnubsd_pauth.ko`: experimental PAC feature/status probe and helpers that
  use the current FreeBSD PAC context.
- `xnubsd_pauth_domain.ko`: opaque storage for independently generated APIA,
  APIB, APDA, APDB, and APGA keys. It does not install keys in hardware.

## Hard limitations

No XNU code is executed. There is no XNU-owned pmap/TLB domain, boot-time
physical-memory reservation, exception or interrupt forwarding, CPU entry/exit
assembly, PAC key switching, CPU-hotplug admission, or device bridge.

PAC storage is not PAC isolation. The PAC probe is a load-time snapshot, not a
complete platform qualification mechanism. The source has not been compiled
or runtime-tested on FreeBSD/arm64.

## Platform boundary

- FreeBSD/arm64 only; no amd64 target.
- Initial memory/page design assumes 4 KiB host pages.
- PAC must be architecturally available and enabled on every CPU admitted to
  the eventual XNU execution set.
- Apple Silicon and NVIDIA DGX Spark/GB10 are reference hardware classes from
  xnulinux; this does not establish FreeBSD support on every such machine.

## Build and source checks

Build the KLDs against the exact FreeBSD source/build tree for the target:

```sh
cd kmod
make
```

Run the portable source-contract checks:

```sh
./tests/check-source.sh
```

Static source checks do not validate FreeBSD API compatibility, C compilation,
linking, module dependency behavior, or runtime safety.

## Documentation

- [Architecture and safety boundaries](docs/architecture.md)
- [Module reference](docs/module-reference.md)
- [FKI v0.2](docs/fki-v0.2.md)
- [Pointer authentication](docs/pointer-authentication.md)
- [Implementation roadmap](docs/roadmap.md)
- [Validation matrix](docs/validation-matrix.md)
- [Contributing](CONTRIBUTING.md)
- [Security policy](SECURITY.md)

## Licensing

The FreeBSD host-side prototype is BSD-2-Clause. XNU-derived code and patches
must retain applicable Apple Public Source License terms. Do not copy GPL
Linux host implementation code into this repository.

## Disclaimer

Experimental kernel software can panic the host, corrupt memory, or make a
machine unbootable. Test only on disposable or recoverable hardware with
console access and backups. No warranty is provided, including merchantability
or fitness for a particular purpose.
