# FreeBSD 16-CURRENT ARM64 TLB and SMP audit

## Audited source revision

This audit is pinned to FreeBSD src commit
`ba5f4f4a9ee3628812e7f6b673dd2c4c99a7140c` (the 16-CURRENT `main`
branch head inspected for this milestone). It is a source audit only; no
FreeBSD build tree or ARM64 target was available for compilation or runtime
testing.

Audited files:

- `sys/arm64/arm64/pmap.c` (blob
  `4f4c5a886390cfb2e5930ba36a4f2e58ee9467d9`)
- `sys/arm64/arm64/mp_machdep.c` (blob
  `77606a06dd83a6bd2ee880df51f64581399fe1ad`)
- `sys/arm64/include/sysinsn.h` (blob
  `f18c62081b7a84710bd9a8ad2606fc6ba071b052`)
- `sys/arm64/include/pmap.h` (blob
  `cf20827fa6669a4e71d5cc526671744097884358`)
- `sys/arm64/include/smp.h` (blob
  `4a5bfda3ac1c95bae54464785ea81e43b81d21ca`)
- `sys/sys/smp.h` (blob
  `12db98e84a62abbd59c5c97cd05d8f45aaca3fe2`)
- `sys/kern/subr_smp.c` (blob
  `3b55407212e74a02cb3cfbcd312fef4fcc4445b0`)

## Findings

### TLBI operand format

FreeBSD's ARM64 pmap implementation defines the single-address operand as:

- VA field: `(va >> 12) & ((1ULL << 44) - 1)`, i.e. VA[55:12];
- ASID field: the ASID shifted to bit 48;
- ASID width: taken from the runtime ID-register-derived pmap configuration.

The VA field's shift is 12 for both 4 KiB and 16 KiB translation granules.
The VA itself must still be aligned to the selected translation granule.
This distinction is important: using the host `PAGE_SHIFT` to form the TLBI
operand would be wrong for a 16 KiB configuration.

The implementation added in this milestone is deliberately limited to pure
operand construction for the `VAE1IS`/related VA+ASID operand family and
`ASIDE1IS`/related ASID-only family. It validates the configured ASID width,
ASID range, canonical VA form, and translation-granule alignment. It performs
no privileged operation.

### FreeBSD invalidation ordering

FreeBSD's internal stage-1 invalidation helpers in `pmap.c` use
`dsb(ishst)` before the TLBI operation, followed by `dsb(ish)` and
`isb()`. The selected instruction depends on whether the target is the
kernel map or a user map, and whether final-level-only invalidation is
sufficient. A pmap erratum path may perform an additional invalidation.

The live descriptor update helper clears the valid bit, performs the
appropriate invalidation, stores the replacement descriptor, and executes
`dsb(ishst)`. Its callers hold FreeBSD pmap synchronization and manage
interrupt state. These routines are private implementation details, not a
safe generic interface for an independent XNU translation regime.

FreeBSD's ASID allocator is also integrated with the scheduler and per-CPU
current-pmap state. Its epoch reset advances the epoch, orders that update,
performs a stage-1 all-EL1 invalidation, and reconstructs the allocated-ASID
bitmap from the pmap active on each CPU. XNUBSD cannot borrow this allocator:
it owns a separate logical translation namespace and must not mutate FreeBSD
pmap cookies or ASID bookkeeping.

### SMP mechanisms

The ARM64 machine-dependent SMP code registers its rendezvous IPI during CPU
startup and routes it to the generic `smp_rendezvous_action()` handler.
`ipi_selected()` dispatches an already registered IPI through the native
interrupt framework; it does not allocate a new IPI vector or install a
module-owned handler.

The generic `smp_rendezvous_cpus()` implementation can synchronously execute
callbacks on a supplied CPU set and wait for their completion. Its source
contract is restrictive: callbacks run in parallel and in an unknown lock
context, must be reentrant, must not schedule, and are wrapped in a nested
critical section. The caller must enter with interrupts enabled and without
a held spinlock count; the rendezvous serializes through the global
`smp_ipi_mtx`. This is a candidate primitive for later integration, not
yet an approved XNUBSD shootdown transport. In particular, its global
serialization, lock-order constraints, CPU-set snapshot semantics, and
interaction with a CPU executing XNU must be designed and tested before use.

No direct GIC programming or new module-owned IPI vector is appropriate.

## Implementation in this milestone

Added:

- `include/xnubsd_arm64_tlbi.h`
- `kmod/xnubsd/xnubsd_arm64_tlbi.c`

The new source is included in `xnubsd.ko`. It provides pure encoders for
single-VA-plus-ASID and ASID-only operands. The source contains no inline
assembly, barriers, register access, IPI dispatch, or page-table mutation.

The operand encoder intentionally does not implement TLBI range operands,
TTL hints, instruction-cache operations, BBM, shootdowns, or ASID allocation.
Those need independent feature detection, architecture review, and tests.

## Why no TLBI instruction or IPI call was added

A KLD executing as ordinary FreeBSD kernel code shares the host's active EL1
translation regime. Issuing `VMALLE1IS` from that context would invalidate
host EL1 translations, not safely switch into an isolated XNU domain.
Issuing VA+ASID operations is also unsafe until the XNU ASID namespace,
translation regime, CPU admission protocol, and host/XNU transition are
implemented and proven.

The current pmap helpers are private, and the native rendezvous mechanism is
not a drop-in guest shootdown API. Therefore this milestone stops at tested-
by-contract operand construction. No live pmap or CPU state is changed.

## Validation still required

- Compile the new source in FreeBSD 16-CURRENT/ARM64 kernel-module builds.
- Add executable unit tests for 4 KiB and 16 KiB granules, 8-bit and 16-bit
  ASID widths, ASID overflow, canonical lower/upper VA boundaries, unaligned
  VA rejection, and exact expected operands.
- Review the operand layout against the applicable ARM ARM revision and
  confirm the supported ASID width on every eligible CPU.
- Design an in-tree FreeBSD integration hook for XNUBSD shootdowns, or prove
  that a supported generic rendezvous API meets the required semantics.
- Do not enable live TLBI, ASID allocation, or table reclamation before the
  world-switch and exception/interrupt paths exist.
