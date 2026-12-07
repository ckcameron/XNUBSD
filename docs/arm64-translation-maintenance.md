# ARM64 translation maintenance and ASID design

## Status and safety boundary

This document defines the next architecture milestone for the inactive XNU-owned
stage-1 translation-table builder. It is a design contract, not an implementation
or validation claim. The current hierarchy must remain inactive. No caller may
install its root in TTBR0_EL1 or TTBR1_EL1, change TCR_EL1/MAIR_EL1, issue a
guest-scoped TLBI, or reclaim a table page on the assumption that this document
has made those operations safe.

The implementation must be reviewed against the ARM Architecture Reference
Manual for the exact supported ARMv8-A revisions and against the pinned
FreeBSD 16-CURRENT/arm64 source before architecture instructions or FreeBSD
IPI interfaces are added.

## Reference behavior

The pinned AFK-surf/xnulinux reference uses a local full EL1 translation
invalidation when changing the user translation regime during world entry and
return. Its world-switch assembly saves/restores TTBR0_EL1 and TCR_EL1, executes
an ISB, performs TLBI VMALLE1, then executes DSB/ISB sequencing. This is useful
evidence that the two worlds' translation identifiers and regimes cannot be
assumed to be interchangeable. It is not a FreeBSD implementation template:
XNUBSD must account for FreeBSD's own active address spaces, scheduler,
interrupts, CPU topology, and the exact shareability and ordering requirements
of the selected ARM architecture.

## Translation context model

A translation context is not just a root physical address. Before activation,
XNUBSD must represent and validate at least:

- translation regime: EL1&0 stage-1, with the selected TTBR0/TTBR1 ownership;
- TCR fields that determine VA size, granule, shareability, cacheability,
  and physical-address size;
- MAIR_EL1 contents and the descriptor attribute indices that depend on it;
- root table PA and the translation-table walk attributes;
- ASID value and allocator generation;
- the CPU set that may currently cache translations for the context;
- the context's active/running state and a monotonically changing invalidation
  sequence number.

The XNU and FreeBSD ASID namespaces are separate logical ownership domains.
A numeric ASID collision is not proof of isolation. On a world transition,
XNUBSD must switch the relevant translation regime and perform the invalidation
required by the selected regime before executing with the new context. The
implementation must not rely on a stale FreeBSD TTBR0 snapshot across a host
schedule or migration; the XNULinux reference explicitly refreshes the host
state around upcalls for this reason.

## Descriptor mutation: Break-before-make

Every live descriptor replacement must be classified by the ARM ARM rules for
the descriptor type, output address, attributes, and translation regime.
Where break-before-make (BBM) is required, the transaction is:

1. Validate the complete proposed change and allocate all replacement
   metadata/table pages before touching the live descriptor.
2. Publish an invalid descriptor to the relevant slot.
3. Complete the required store-to-translation-walk ordering barrier.
4. Invalidate every potentially cached translation covered by the old
   descriptor, on every CPU that may have used the context.
5. Wait for the architecture-required completion barrier and all remote CPU
   acknowledgements.
6. Publish the replacement descriptor only after invalidation completion.
7. Complete the required table-write visibility barrier before allowing a
   hardware table walk or guest execution to observe the new mapping.

The precise DSB domain, TLBI operation, operand encoding, and ISB placement
must be selected from the ARM ARM for each operation. Do not implement one
generic barrier sequence and assume it is correct for every TLBI scope or
translation regime. In particular, inner-shareable operations require a
correctly configured shareability domain; an IPI acknowledgement alone is not
a substitute for architectural TLBI completion.

A failed transaction after the break phase must leave the mapping absent,
retain all backing pages and metadata needed for safe recovery, and report the
failure. It must never restore the old valid descriptor without re-establishing
the old translation's validity and cache state.

## Invalidation scopes

The architecture layer needs separately reviewed operations for:

- one VA at one ASID in the selected EL1 regime;
- all VAs for one ASID;
- all guest-owned EL1 translations;
- all relevant EL1 translations when changing the translation regime;
- instruction-cache maintenance for executable code publication.

The VA operand must be derived from the architectural granule and the exact
TLBI operand encoding. The ASID must be placed in the architecturally defined
operand field and masked to the implemented ASID width. The code must not
reuse Linux macros or infer operand layout from the FreeBSD host page size.

The initial implementation should prefer conservative context-wide
invalidation over range invalidation until the latter's operand, range
scaling, alignment, and feature dependencies are independently reviewed.
This is a correctness-first policy, not a performance target.

## SMP shootdown protocol

A shootdown request is a generation-tagged transaction containing the
translation-context identity, ASID generation, invalidation scope, VA/range
when applicable, and a monotonically increasing request sequence.

The initiator must:

1. Serialize mutation of the context and snapshot the exact target CPU set.
2. Mark the context as invalidating so no new CPU can enter it.
3. Perform the local invalidation if the initiating CPU is a target.
4. Send a FreeBSD-native IPI/rendezvous request to every other target CPU.
5. Each target must execute the required local TLBI and completion barriers,
   record the completed request sequence, and acknowledge.
6. Wait until every target has acknowledged the exact sequence, not merely
   until an interrupt was delivered.
7. Recheck context membership/generation before publishing completion.
8. Permit descriptor reuse or table-page reclamation only after the complete
   acknowledgement set has been observed.

CPU admission to or removal from a context must serialize with shootdown target
snapshotting. A CPU joining during invalidation must either be excluded before
it can use the context or perform the current generation's required invalidation
before entering. A CPU going offline must quiesce the context and complete or
transfer its outstanding obligations before its identity is removed from the
target set. Timeout is not success: a missing acknowledgement leaves the
context quiesced and the affected backing unreclaimed.

The actual IPI mechanism must be selected from the pinned FreeBSD ARM64
implementation and must not conflict with host interrupt ownership. No direct
GIC programming from XNUBSD is permitted as a substitute for FreeBSD's IPI
framework.

## Table-page lifetime and reclamation

A child table becomes reclaimable only after all of the following hold:

- its parent descriptor is invalidated using the required BBM procedure;
- all CPUs that could have cached a walk or translation have completed the
  relevant invalidation;
- no CPU can enter or continue using the affected translation context;
- no software walker, fault handler, or deferred operation retains a reference
  to the table;
- the page-table metadata no longer publishes the page as reachable.

Until those conditions are true, the page remains allocated, wired, zeroing or
freeing is forbidden, and the physical-memory inventory must retain ownership.
A software-only empty-table check is not sufficient to reclaim a table that
was ever reachable by a hardware table walker.

The current inactive builder may continue to release unreachable table pages
only under its existing invariant: the hierarchy has never been installed and
no hardware walker can reach it. Once activation is introduced, the existing
immediate release path must be replaced with deferred reclamation tied to a
completed shootdown generation.

## ASID allocation and rollover

ASIDs are allocated from the width reported by the validated translation
configuration, not from a compile-time assumption. The allocator must track
a global generation in addition to the numeric ASID. An ASID may be reused
only after every CPU that could retain translations from its prior generation
has completed the required invalidation.

Rollover is a global quiescence event:

1. Stop new XNU context entry and prevent context switches into XNU.
2. Snapshot all CPUs that may have run an XNU context.
3. Invalidate the complete XNU translation domain on those CPUs.
4. Wait for all architectural completion and remote acknowledgements.
5. Advance the generation and rebuild free-ASID state.
6. Resume context admission.

If any CPU cannot participate, rollover fails closed and XNU execution remains
disabled. Do not implement ASID rollover before the SMP shootdown protocol and
CPU lifecycle hooks exist. Do not treat a context switch or a local TLBI as
proof that a numeric ASID is globally reusable.

## Cache maintenance and executable mappings

Page-table writes must be made visible to hardware table walkers using the
required cache-maintenance and barrier sequence for the actual coherency
attributes and platform. The implementation must verify whether the target
platform provides coherent table walks for the selected memory attributes;
it must not assume that a direct-map CPU store alone publishes descriptors.

Executable mapping publication is a separate operation from data mapping.
Before executing newly written code, perform the architecture-required data
cache clean to the point of unification, instruction-cache invalidation to the
point of unification, and required barriers on all relevant CPUs. A pmap
protection change from writable to executable must also respect W^X aliases
and BBM requirements.

## Required API boundaries before activation

The future internal API should separate:

- descriptor construction (pure, no hardware side effects);
- inactive hierarchy edits (current prototype);
- live descriptor transactions (BBM + shootdown);
- local architecture TLBI/cache operations;
- SMP request/acknowledgement transport;
- ASID allocation/generation;
- context admission, activation, and quiescence;
- deferred table-page reclamation.

No live operation may be exposed until all lower layers have explicit
failure semantics and tests. The FKI guest-call ABI must not expose raw TLBI,
TTBR, TCR, or cache-maintenance instructions; those remain trusted host/runtime
operations.

## Validation gates

Before any activation code is merged:

- Review every TLBI and barrier sequence against the ARM ARM and record the
  applicable architectural rule and feature dependencies.
- Compile the architecture code for the supported ARM64 toolchain.
- Unit-test operand encoding for both 4 KiB and 16 KiB granules, minimum and
  maximum supported ASID widths, and boundary VAs.
- Test descriptor transitions and injected failures before and after the break
  phase.
- Stress concurrent shootdowns, context entry/exit, CPU online/offline, ASID
  rollover, and deferred reclamation on SMP hardware or a faithful emulator.
- Prove that no page-table page is freed before all target acknowledgements.
- Verify host FreeBSD translation state is restored on every XNU exit, abort,
  exception, preemption, and interrupt path.
- Keep the XNU execution gate closed until PAC, exception, interrupt, scheduler,
  and complete CPU-state transitions are independently validated.

## Provenance

The world-switch comparison is based on AFK-surf/xnulinux commit
`448198fbc65e2be1d129b220dc6ebfb9a0eef62f`, particularly
`xnu-ko/world.S` and `fki-ko/fki.h`. XNUBSD uses this as a behavioral
reference and independently implements the FreeBSD side. The Linux host
implementation remains GPL-2.0-only and is not copied into this repository.
