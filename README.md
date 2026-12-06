# XNUBSD

**An ARM64-only hosted-XNU research project for native FreeBSD/arm64.**

XNUBSD is intended to host an ARM64 XNU kernel inside native FreeBSD without
a hypervisor or Linuxulator. This repository is in its initial documentation
and source-import stage.

## Scope

- FreeBSD/arm64 only; no amd64 target.
- Initial platform design assumes 4 KiB host pages.
- PAC must be available and enabled on every CPU eventually admitted to XNU.
- Apple Silicon and NVIDIA DGX Spark/GB10 are reference hardware classes from
  xnulinux, not proof of FreeBSD support on every such configuration.
- Do not copy GPL-licensed Linux host implementation code into this project.
  Port the FKI contract and semantics, not Linux kernel implementation.

## Implementation status

The current prototype snapshot has been assembled separately as
the Bootstrap v6 package shared separately with the project maintainer. It contains
five experimental KLD components: bootstrap, capability inventory, FKI
host-service subset, PAC probe/helpers, and PAC key-domain storage.

**The KLD source tree has not yet been imported into this GitHub repository.**
The current repository commits contain the project README and documentation
scaffold only. No XNU instruction has been executed. The prototype has not
been compiled or runtime-tested on FreeBSD/arm64.

PAC key storage is not hardware key isolation. The PAC probe is a load-time
snapshot, not a CPU-hotplug admission mechanism. There is no independent XNU
pmap/TLB domain, boot-time physical-memory reservation, exception or interrupt
forwarding, CPU entry/exit assembly, PAC key switching, or device bridge.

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

The existing repository license is retained. FreeBSD host-side implementation
code is intended to use BSD-2-Clause licensing. XNU-derived code and patches
must retain applicable Apple Public Source License terms.

## Disclaimer

Experimental kernel software can panic the host, corrupt memory, or make a
machine unbootable. Test only on disposable or recoverable hardware with
console access and backups. No warranty is provided, including merchantability
or fitness for a particular purpose.
