# XNULinux feature-parity ledger

## Purpose

This document defines the engineering target for XNUBSD. The project uses
[AFK-surf/xnulinux](https://github.com/AFK-surf/xnulinux) as its primary
architectural and behavioral guide. The goal is functional parity with the
reference project's hosted-XNU capabilities, adapted to FreeBSD's kernel,
VM, scheduler, interrupt, device, and build interfaces.

Parity means equivalent observable XNU-hosting behavior, not source-code
identity and not copying Linux-specific implementation code. The FreeBSD
implementation must be independently designed against the FreeBSD 16-CURRENT
ARM64 source tree.

This is a living implementation ledger. A feature is not complete because a
header, stub, sysctl, or design document exists. Completion requires working
implementation, relevant tests, and evidence recorded in
[validation-matrix.md](validation-matrix.md). The current FKI reference audit is
pinned to xnulinux commit `448198fbc65e2be1d129b220dc6ebfb9a0eef62f`; see
[fki-v5 porting contract](xnulinux-fki-v5.md) for the full 83-function ABI map.

## Platform contract

- Host OS baseline: FreeBSD 16-CURRENT.
- Host architecture: AArch64/ARM64 only.
- Host memory configurations: 4 KiB and 16 KiB base-page builds are explicit
  compatibility targets. The exact 16 KiB kernel configuration and boot path
  must be validated against the pinned 16-CURRENT source revision.
- XNU's own VM page geometry is independent of the FreeBSD host page geometry.
  All host-page, XNU-page, and hardware translation-granule sizes must be
  represented separately.
- PAC is required for an ARM64e configuration that depends on pointer
  authentication. Feature discovery must account for all eligible CPUs and
  the algorithms actually implemented by the CPU.
- No hypervisor or Linuxulator is part of the target architecture.
- The reference project's Linux implementation is a behavioral and
  architectural guide. Linux GPL host code is not copied into XNUBSD.

## Kernel-module boundary

The loadable-module layout is two modules, mirroring xnulinux's
separation of the XNU runtime from host services:

| Module | Responsibility |
|---|---|
| `xnubsd.ko` | XNU image/collection loader, XNU world, execution transition, XNU-side host-call client, and lifecycle orchestration |
| `xnubsd_fki.ko` | FreeBSD host-service provider: memory, CPU topology and execution support, timers, interrupts/IPIs, files, networking, channels, PAC host operations, and capability reporting |

Each module may contain multiple independently maintained source components.
The split is a loadable ABI/lifecycle boundary, not a requirement to put each
subsystem in its own KLD. Optional device functionality should normally live
in XNU kexts or userland services, following the reference architecture,
rather than creating more FreeBSD kernel modules without a demonstrated need.

The prototype now includes an inactive XNU-owned ARM64 table hierarchy with page and L1/L2 block mappings, transactional split, strict coalescing, and range unmap/protection. It remains inactive and unvalidated. The prototype's capability, PAC-status, and PAC-domain code has been moved
into internal source components of `xnubsd_fki.ko`. Only `xnubsd.ko` and
`xnubsd_fki.ko` are listed in the KLD build. The source split remains visible
for testing and review without creating separate module lifecycles.

## Feature-parity workstreams

Status values: **Not started**, **Design**, **Prototype**, **Implemented**,
**Validated**. The status must describe evidence, not intent.

| Workstream | xnulinux reference surface | XNUBSD parity requirement | Current status |
|---|---|---|---|
| XNU build and source integration | Pinned XNU source, toolchain, patch series, kernel collection build | Reproducible ARM64 XNU build; pinned upstream revisions; FreeBSD-specific machine layer and patches; no Apple binaries committed | Not started |
| Runtime image loading | `xnu-ko/macho.c`, `adt.c`, `xnu_main.c` | Validate Mach-O segments, relocations, slide, entry points, boot arguments, ADT/device tree, and kernel collection inputs; reject malformed or unsupported images | Not started |
| Execution world | `xnu-ko/world.S`, `world.h` | Audited ARM64 assembly transition with complete host/XNU register, translation, exception-mask, TLS, vector, and stack-state handling | Not started |
| Foreign Kernel Interface | `fki-ko/fki.h`, `fki-ko/fki_*.c` | Versioned, narrow host-call ABI; stable error semantics; capability negotiation; no direct FreeBSD-private calls from XNU code | Prototype |
| Physical memory | FKI memory region and XNU-owned pmap | Reserve and pin host pages; describe extents; map an independent XNU physical/virtual memory arena; enforce cacheability and lifetime rules | Prototype (arena provider plus inactive pmap source; unbuilt, no active mappings) |
| Page geometry | Reference host's 4 KiB pages and XNU page-size adaptations | Support 4 KiB and 16 KiB FreeBSD host base-page builds without conflating host and XNU page sizes; validate all alignment and mapping combinations | Prototype (4 KiB/16 KiB granule planner and inactive table builder; unvalidated) |
| CPU topology and SMP | Per-CPU XNU worlds, CPU start, CPU slots and topology | Discover and cap supported CPUs; create per-CPU execution contexts; start/stop secondary XNU CPUs; maintain CPU identity across migration | Not started |
| Scheduling and preemption | Bound host tasks, yield/preemption calls, stop protocol | Safe host scheduling integration, explicit non-sleeping upcall rules, preemption accounting, quiescence and unload protocol | Not started |
| Interrupts and exceptions | Host fault forwarding, XNU exception delivery, pending events | FreeBSD-safe exception/vector ownership, fault classification and forwarding, interrupt masking, deferred work, and complete host recovery | Not started |
| IPI and TLB | XNU IPI forwarding and per-world translation invalidation | Cross-CPU IPI delivery, XNU TLB shootdown semantics, ASID separation, local invalidation at world transitions, race-tested teardown | Partial groundwork: pure VA+ASID and ASID-only operand encoders; BBM, TLBI execution, SMP shootdown, ASID allocation, and reclamation remain design-only |
| Pointer authentication | PAC capability checks, key domains, world-switch key handling, XNU PAC patch | Per-CPU PAC capability/algorithm detection; save host keys, install XNU keys, restore host keys on every exit; exception/preemption-safe transitions | Prototype |
| Files and storage | FKI file access; XnuDisk; host-backed and image-backed storage | FKI file operations and block-device bridge sufficient for XNU root/system volumes, with bounded I/O, cancellation, synchronization, and error translation | Not started |
| Network | XnuEthernet and host network bridge | XNU-visible Ethernet interface backed by a FreeBSD network interface, including packet ownership, offload constraints, lifecycle, and tests | Not started |
| Console and channels | FKI byte channels and XnuChan | Bidirectional byte channels, wakeups, close/hangup semantics, console input/output, and userland endpoints | Not started |
| Input | XnuInput and hosted input tooling | Keyboard/pointer event bridge and userland injection tools | Not started |
| Display | XnuDisplay and framebuffer bridge | Boot framebuffer handoff, display kext compatibility, safe framebuffer ownership, and userland capture/input tooling | Not started |
| GPU | XnuDrm, XnuCpuMetal, Venus/Mesa and optional remote bridge | Reproduce the reference GPU path where FreeBSD drivers and userspace permit; provide a documented software-rendering fallback | Not started |
| Keystore and crypto | XnuEAN, host keystore, corecrypto integration | Secure host-backed keystore interface; preserve XNU crypto provenance and behavior; no fake hardware-security claims | Not started |
| Boot assets and device tree | ADT, RAM disk, trust cache, boot arguments, system disk | Reproducible boot-asset construction and validation; host-backed or image-backed disk; no redistribution of Apple binaries | Not started |
| Diagnostics and controls | kprintf, stop controls, monitor, framebuffer dump and host tools | Structured logs, deterministic stop, health/status reporting, serial console, diagnostics, and operator tooling | Not started |
| Tests and CI | Module builds, XNU build, FKI, host, patch, script and device tests | FreeBSD 16-CURRENT ARM64 CI; unit/ABI tests; 4K and 16K build/test matrix; hardware integration tests; reproducible failure artifacts | Not started |
| Licensing and provenance | GPL host FKI / APSL XNU side / third-party licenses | Preserve FreeBSD and XNU notices; keep host and XNU-derived code separable; review every imported patch and dependency | Design |

## Reference implementation map

The reference repository is organized around these principal surfaces:

- `xnu-ko/`: XNU image loading and execution runtime.
- `fki-ko/`: out-of-tree host-service provider and FKI ABI; current audit is
  recorded in [xnulinux-fki-v5.md](xnulinux-fki-v5.md).
- `xnu-patches/`: XNU machine layer and hosted-kernel adaptations.
- `kexts/`: XNU-visible CPU, disk, display, input, Ethernet, channels,
  keystore, and graphics devices.
- `gpu/`: Metal/Vulkan/DRM bridges and optional rendering paths.
- `scripts/` and `tools/`: build, boot, disk preparation, console, input,
  and diagnostics.
- `tests/` and `.github/workflows/`: source, module, patch, tooling, and
  integration validation.

The reference project's current README describes a 4 KiB Linux host. Its
16 KiB-related patches and graphics compatibility work must be read in their
specific contexts; they do not establish that the Linux host's base-page
requirement has changed. XNUBSD's 16 KiB FreeBSD host-page target is therefore
an explicit porting extension, not an assumed inherited feature.

## Porting and licensing rules

1. Read the relevant xnulinux implementation and tests before designing each
   corresponding XNUBSD subsystem.
2. Port contracts, invariants, algorithms, and observable behavior. Replace
   Linux APIs with appropriate FreeBSD mechanisms.
3. Do not copy GPL-licensed Linux host implementation into the BSD-licensed
   XNUBSD tree.
4. Keep XNU-derived changes separately identifiable and preserve APSL and
   upstream notices.
5. Pin reference and upstream revisions in the engineering record. A moving
   `main` branch is useful for research but is not a reproducible build input.
6. Do not claim parity from compilation alone. Require functional tests and
   record hardware, kernel revision, page geometry, configuration, and results.
7. Every behavior that is unsupported on FreeBSD must be documented as a
   deliberate gap, not silently stubbed or reported as successful.

## Immediate implementation sequence

1. Complete and validate the two-module `xnubsd.ko` / `xnubsd_fki.ko`
   consolidation.
2. Pin the exact FreeBSD 16-CURRENT source revision and record the ARM64
   kernel configurations used for 4 KiB and 16 KiB host pages.
3. Implement the memory provider against verified FreeBSD 16-CURRENT VM APIs.
4. Turn the ARM64 translation-maintenance contract into reviewed local TLBI,
   cache-maintenance, and FreeBSD-native SMP shootdown primitives; add operand
   and BBM failure tests before connecting them to the hierarchy.
5. Implement generation-tagged ASID allocation only after shootdown and CPU
   lifecycle protocols can prove global invalidation and safe reuse.
6. Port the FKI ABI and CPU services from the reference contracts, using
   FreeBSD-native mechanisms.
7. Design and test the ARM64 world switch and PAC key transition before
   entering XNU.
8. Port the XNU machine layer as a clearly attributed, reviewable patch series.
9. Add boot, device, graphics, tooling, and integration workstreams until the
   ledger reaches validated parity.

## Completion criterion

XNUBSD reaches feature parity when every reference capability that is
applicable to the FreeBSD target is implemented and validated, and every
non-applicable or unavailable capability has an explicit, reviewed rationale
and documented alternative. The parity ledger and validation matrix must agree.
