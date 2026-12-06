# Contributing

XNUBSD is experimental kernel software. Contributions must favor explicit
invariants, reviewable transitions, and fail-closed behavior over early
feature claims. A KLD that compiles is not evidence that hosted XNU execution
is safe.

## Scope

- AArch64/arm64 only. Do not add amd64 compatibility paths.
- Native FreeBSD/arm64 is the host. Linux is a behavioral reference, not a
  source of host-kernel implementation code.
- Keep FreeBSD host code separate from XNU-derived code and preserve all
  applicable license notices and provenance.
- Cross-boundary structures must be fixed-width and versioned. Do not expose
  FreeBSD kernel structures, pointers, locks, or allocator objects as ABI.
- Never advertise a capability until its complete lifecycle, failure handling,
  and validation exist.

## Code commentary

Comments should explain why a constraint, ordering rule, ownership boundary,
or hardware interaction exists. For privileged code, document:

1. Execution level and CPU context.
2. Ownership of each register and memory range.
3. State saved, changed, and restored.
4. Locking, preemption, and interrupt assumptions.
5. Partial-failure, interruption, migration, and unload behavior.
6. Whether a behavior is architectural, FreeBSD-version-specific, or unverified.

## Validation

Run the portable source checks:

```sh
./tests/check-source.sh
```

Kernel changes must also be built against the exact FreeBSD source/build tree
for the target. Record the FreeBSD revision, target architecture, toolchain,
and command. Runtime changes require disposable or recoverable hardware with
console access. Record dmesg, relevant sysctls, and the exact test performed.

Source-pattern tests do not establish C correctness, ABI compatibility,
linkage, or runtime safety.

## Pull requests

Every change should state the invariant being added, ownership/lifetime rules,
failure and rollback behavior, tests and their limitations, and documentation
updates. Do not bundle speculative pmap, TLB, exception, interrupt, or PAC
register manipulation into unrelated changes. Those require dedicated design
reviews and FreeBSD source-tree integration.
