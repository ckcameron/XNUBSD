# XNULinux FKI v5 reference and XNUBSD porting contract

## Reference pin

This audit is against AFK-surf/xnulinux commit
`448198fbc65e2be1d129b220dc6ebfb9a0eef62f` (the repository's `main`
head when inspected). The reference ABI is `fki-ko/fki.h`, FKI version 5.
Its implementation is split across `fki_common.c`, `fki_hostcall.c`,
`fki_chan.c`, and `fki_arm64.c`.

The reference is a moving project. Re-audit and update this map when changing
the pinned reference revision. This document records contracts and semantics;
it does not import or reproduce GPL implementation code.

## Architectural significance

FKI v5 is not merely a set of convenience wrappers. It is the boundary that
lets XNU execute while the host remains responsible for physical resources,
CPU scheduling, interrupts, host I/O, networking, user processes, and device
services.

Three architectural contracts dominate the port:

1. **Foreign execution context:** enter/leave must preserve the complete host
   execution context, including interrupt/preemption state, PAC keys, FP/SIMD
   ownership, translation state, and per-CPU invariants. The reference
   explicitly treats the foreign kernel's registers as CPU-local while
   executing in a foreign context.
2. **Memory and translation ownership:** the interface distinguishes
   physically contiguous memory, host-managed foreign memory, high-window
   mappings, and independent user address spaces. Mapping transactions,
   cache attributes, instruction-cache maintenance, and TLB invalidation are
   part of the contract.
3. **Host cooperation while XNU runs:** yield, idle, file I/O, host calls,
   channel events, and network activity temporarily return execution to the
   host and then resume the foreign context with the required state restored.

A FreeBSD implementation must preserve these semantics. Replacing an FKI
operation with a similarly named FreeBSD call is not sufficient if its
preemption, interrupt, address-space, or lifetime behavior differs.

## Complete public API inventory

The reference header exposes 83 functions. Every function below is part of
the audit surface and must receive one of three dispositions: implemented
with validated parity, replaced by a documented FreeBSD-native equivalent,
or explicitly unsupported with a reviewed reason. No silent stubs.

### Version, capabilities, diagnostics, firmware, clocks, and entropy

- `fki_version`
- `fki_caps`
- `fki_cpu_id`
- `fki_log`
- `fki_log_alert`
- `fki_blob_get`
- `fki_blob_put`
- `fki_counter_frequency`
- `fki_counter`
- `fki_random`
- `fki_random_wait`
- `fki_realtime`

Port requirements:
- Version negotiation must reject incompatible major versions and permit
  compatible minor-version extension.
- Capability bits must describe actual validated support, not CPU feature
  presence alone. The reference advertises EL0 hosting, a host-managed high
  window, per-context PAC, and execute-only mappings.
- The counter must be monotonic, architecturally suitable for cross-CPU
  deadlines, and paired with a reported frequency. Wall-clock time is a
  separate interface.
- Firmware blobs need an opaque lifetime handle and explicit release.
- Random readiness and random-byte retrieval are distinct operations.

### Foreign execution and PAC state

- `fki_enter`
- `fki_leave`
- `fki_pac_swap`

Port requirements:
- Preserve the full FreeBSD host context before XNU state becomes active.
- Disable and restore preemption and interrupts in a rigorously defined
  sequence; every error and exception path must restore host state.
- Save/install/restore all applicable PAC key pairs and enable bits.
- Preserve FP/SIMD ownership and task association.
- Define nested-entry behavior, per-CPU ownership, migration prohibition,
  and panic/recovery behavior.
- A C wrapper around privileged register writes is not a valid world switch.
  This requires reviewed AArch64 assembly and integration with the host's
  exception/scheduler paths.

### Physical and kernel virtual memory

- `fki_region_alloc`
- `fki_region_free`
- `fki_contig_alloc`
- `fki_contig_free`
- `fki_window_l1`
- `fki_window_set`
- `fki_kmem_alloc`
- `fki_kmem_alias`
- `fki_kmem_free`
- `fki_high_map`
- `fki_high_unmap`
- `fki_high_flush`
- `fki_high_txn_begin`
- `fki_high_txn_restore`
- `fki_high_txn_end`
- `fki_high_read_u64x2`
- `fki_icache_flush`
- `fki_phys_peek`

Port requirements:
- Distinguish executable virtual allocations from physically contiguous
  allocations; they are not interchangeable.
- Define the XNU physical-address namespace and its relationship to actual
  FreeBSD physical extents. Synthetic XNU PAs must never be confused with
  host physical addresses.
- Replace the Linux TTBR1 high-window mechanism with a FreeBSD-specific,
  separately owned XNU translation design. Never edit or borrow FreeBSD's
  active page-table entries as an undocumented shortcut.
- Preserve high-map semantics: map, unmap, protection changes, cross-PFN
  replacement rules, transactional restore, and completed TLB invalidation.
- Keep host page size, XNU VM page size, and translation granule independent.
  All lengths, offsets, and alignments must be validated for the selected
  4 KiB or 16 KiB FreeBSD host configuration.
- Define cacheability, shareability, execute permission, W^X policy,
  instruction-cache maintenance, and DMA ownership explicitly.
- The physical peek operation is a diagnostic primitive and must be
  restricted to trusted kernel code; it must not become an arbitrary
  userspace physical-memory read.

### Independent address spaces and user execution contexts

- `fki_as_create`
- `fki_as_destroy`
- `fki_as_map`
- `fki_as_unmap`
- `fki_as_flush`
- `fki_utcb_create`
- `fki_utcb_destroy`
- `fki_utcb_set_as`
- `fki_utcb_set_pac`
- `fki_utcb_run`
- `fki_utcb_resume`
- `fki_utcb_sync_regs`
- `fki_utcb_fpu_read`
- `fki_utcb_fpu_write`

Port requirements:
- Address-space objects require opaque generation-checked handles, explicit
  ownership, mapping lifetime, and cross-CPU shootdown semantics.
- UTCBs require a stable register ABI, stop-reason ABI, fault metadata, and
  complete general-purpose, system, and FP/SIMD state handling.
- Run/resume must define whether the XNU context executes at EL0 or EL1 and
  must preserve the calling host thread's state across faults and migration.
- The reference's `FKI_CAP_EL0` is a real execution-model capability, not a
  label to set optimistically. XNUBSD must validate the FreeBSD implementation
  before advertising it.

### Scheduling, idle, and CPU topology

- `fki_idle_until`
- `fki_yield`
- `fki_bind_cpu`
- `fki_num_cpus`
- `fki_cpu_mpidr`
- `fki_kick_cpu`
- `fki_thread_start`
- `fki_thread_stop`
- `fki_thread_should_stop`
- `fki_thread_wait`
- `fki_thread_wake`
- `fki_msleep`

Port requirements:
- Define stable XNU CPU IDs and map them to FreeBSD CPU IDs and MPIDRs.
- Pin execution contexts where the reference requires CPU-local state.
- Provide safe wake/kick semantics when a CPU is idle inside an FKI call or
  actively executing XNU with interrupts masked.
- Helper threads need CPU binding, stop/wakeup semantics, and teardown
  barriers.
- Idle and yield must temporarily return control to FreeBSD and then resume
  XNU with its execution state intact. A normal sleep call is not equivalent.

### Fault and exception forwarding

- `fki_regs_pc`
- `fki_regs_lr`
- `fki_regs_pstate`
- `fki_regs_set_pc`
- `fki_regs_set_reg`
- `fki_regs_reg`
- `fki_fault_register`
- `fki_fault_unregister`

Port requirements:
- Register a bounded, serialized foreign-fault handler with explicit
  registration lifetime.
- Classify only faults belonging to the XNU execution domain; do not swallow
  or misroute FreeBSD faults.
- Preserve ESR/FAR/PC/register state and provide a controlled return-to-XNU
  or return-to-FreeBSD decision.
- Fault paths must not sleep or acquire locks that can recurse into the
  faulting subsystem. Deferred XNU fault work needs a separate, safe path.

### Host file backing and host calls

- `fki_file_open`
- `fki_file_rw`
- `fki_file_sync`
- `fki_file_close`
- `fki_file_pwrite`
- `fki_hostcall`

Port requirements:
- Opaque file handles, explicit rights, offset overflow checks, bounded
  bounce buffers, cancellation, partial-I/O rules, and durable sync semantics.
- Calls made while XNU owns the CPU must use a controlled host-upcall path;
  they cannot perform ordinary blocking VFS operations with interrupts and
  preemption disabled.
- Hostcall needs request/reply framing, bounded sizes, timeout/error
  semantics, service discovery, and process-disconnect behavior.

### Network bridge

- `fki_net_send`
- `fki_net_recv`
- `fki_net_pending`

Port requirements:
- Define an XNU-visible virtual Ethernet endpoint backed by a FreeBSD
  interface.
- Specify packet ownership, queue bounds, MTU, backpressure, drops, wakeups,
  and shutdown ordering.
- Preserve packet data and metadata without assuming Linux sk_buff semantics.

### Byte channels and event delivery

- `fki_chan_open`
- `fki_chan_close`
- `fki_chan_reopen`
- `fki_chan_read`
- `fki_chan_write`
- `fki_chan_state`
- `fki_events`

Port requirements:
- Preserve the two-ended ring-buffer contract, nonblocking foreign-side
  operations, single-reader/single-writer constraints, and stream boundaries.
- Preserve EOF/HUP and EPIPE behavior across close/reopen races.
- Host-side endpoints need a FreeBSD character-device or equivalent userland
  interface with poll/kqueue integration.
- Event bits must be atomically accumulated, delivered to the correct XNU CPU,
  and cleared without losing concurrent notifications.

## Reference-specific capabilities

The v5 capability mask has four advertised dimensions:

| Capability | Reference meaning | XNUBSD disposition |
|---|---|---|
| `FKI_CAP_EL0` | Hosted XNU user execution contexts at EL0 | Not implemented; do not advertise |
| `FKI_CAP_HIGH_WINDOW` | Host-managed foreign kernel high-window mappings | Not implemented; requires separate XNU pmap design |
| `FKI_CAP_PAC` | Per-context PAC keys | Not implemented; key storage alone is insufficient |
| `FKI_CAP_EXEC_ONLY` | Execute-only mappings | Not implemented; requires verified pmap protections |

The current XNUBSD capability query exposes only a small prototype service
subset. It is not yet ABI-compatible with FKI v5 and must not claim v5 parity.

## Porting and licensing boundary

The reference FKI implementation files are GPL-2.0-only. The public FKI
header is marked GPL-2.0-only WITH Linux-syscall-note. XNU-derived source and
patches have their own APSL and upstream provenance obligations.

XNUBSD must not copy the Linux host implementation into its BSD-licensed
FreeBSD provider. Re-specify the semantic contract in XNUBSD-owned,
host-neutral declarations and implement it using FreeBSD interfaces. Keep
reference attribution, source revision, and license review in the project
record. Consult the original notices before considering any literal reuse of
interface text or declarations.

## Implementation order

1. Establish a complete host-neutral ABI and version/capability negotiation.
2. Implement host identity, diagnostics, time, entropy, and firmware blobs.
3. Design memory ownership and independent XNU translation before exposing
   any memory mapping APIs.
4. Implement the ARM64 execution transition, PAC state, and CPU pinning.
5. Implement CPU topology, kick/yield/idle, and helper-thread lifecycle.
6. Implement fault forwarding and deferred-fault execution.
7. Implement file backing, hostcall, channels/events, and network.
8. Implement EL0/UTCB execution if the FreeBSD architecture supports the
   reference semantics; otherwise document the specific architectural gap.
9. Require per-API contract tests and end-to-end XNU boot/device tests before
   marking parity complete.
