# FKI provider ABI v0.3 and module lifecycle

## Purpose

`xnubsd_fki.ko` is the FreeBSD-side host-service provider. It is the sole
KLD entry point for capability inventory, PAC status, PAC key-domain storage,
and future host services. Those facilities remain separate source
components, but do not have independent module load/unload lifecycles.

The XNU runtime is a separate KLD, `xnubsd.ko`. This mirrors the principal
module boundary in AFK-surf/xnulinux: hosted-XNU runtime on one side and host
services behind FKI on the other.

## ABI v0.3 changes

The host-neutral header `include/xnubsd_fki.h` no longer defines a fixed
4 KiB page-size constant or a 4 KiB-specific capability flag. The provider
reports the actual FreeBSD `PAGE_SIZE` at runtime in the `host_page_size`
field of the host capability structure. This supports distinct 4 KiB and 16 KiB FreeBSD build targets
without pretending either has already passed validation.

The capability structure continues to report:
- ABI version and structure size;
- FreeBSD host base-page size in bytes;
- online CPU count snapshot;
- installed physical-memory bytes;
- implemented FKI service flags.

The ABI remains a prototype contract, not a guest-callable trampoline or a
complete xnulinux FKI port.

## Internal component layout

`kmod/xnubsd_fki/Makefile` links the following components into one KLD:

- `xnubsd_fki.c`: provider lifecycle, FKI service functions, consumer refs;
- `xnubsd_caps.c`: host capability snapshot and sysctls;
- `xnubsd_pauth.c`: conservative PAC capability placeholder;
- `xnubsd_pauth_domain.c`: inert five-key PAC domain storage;
- `xnubsd_fki_internal.h`: private component lifecycle declarations.

The provider initializes components in dependency order and unwinds already
initialized components on failure. Unload is refused while cooperating FKI
consumers or PAC domains remain. Consumers must acquire the provider before
using its internal facilities, retain that reference for the full lifetime
of any provider-owned object, and release it only after destroying those
objects.

## Existing FKI services

- Capability query with structure-size validation and zero-initialized output.
- Monotonic time using `nanouptime()`, returned in nanoseconds.
- Random bytes using the kernel CSPRNG, limited to 1 MiB per request.
- Bounded diagnostic text logging, limited to 1024 bytes.
- Cooperating-consumer reference count preventing provider unload.

The capability snapshot is not hotplug-aware and does not reserve memory.
The PAC status remains UNKNOWN. PAC key-domain storage does not install
architectural keys or isolate XNU's PAC state.

## Not implemented

No foreign-kernel call gate, asynchronous completion mechanism, or event queue
exists. A preliminary physical-memory allocator and inactive XNU-owned ARM64
page-table builder now exist as source prototypes, including page/block map,
unmap, protect, split/coalesce, and range operations. They are not connected
to a guest-callable FKI transport, are not activated, and have not been built
or exercised on FreeBSD. Per-CPU callback paths, CPU lifecycle notification,
interrupt/IPI forwarding, and XNU entry/exit assembly remain unimplemented.

## Build and validation

The two KLDs use FreeBSD's `bsd.kmod.mk`; the repository's KLD directory
uses `bsd.subdir.mk`. Build against the exact FreeBSD 16-CURRENT source and
configured kernel build tree for the target ARM64 system. Run source-contract
checks separately, but do not treat them as a substitute for a native KLD
build or runtime tests.

The compatibility matrix must include both 4 KiB and 16 KiB host-page
configurations. Record the exact FreeBSD source revision, kernel config,
toolchain, hardware, build output, and runtime results.
