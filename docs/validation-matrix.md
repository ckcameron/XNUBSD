# Validation matrix

| Check | Current result | Proves | Does not prove |
|---|---|---|---|
| tests/check-source.sh | Passes in the development container | Selected source-contract strings and architecture guards are present | C syntax, FreeBSD API compatibility, linking, ABI, runtime safety |
| FreeBSD/arm64 KLD build | Not run | — | No compile claim |
| Module load/unload on FreeBSD/arm64 | Not run | — | No runtime claim |
| PAC probe on hardware | Not run | — | No PAC usability claim |
| PAC key-domain switching | Not implemented | — | No key isolation claim |
| XNU entry/exit | Not implemented | — | No hosted-XNU execution claim |

## First target build record

Record the FreeBSD release and source revision, kernel configuration,
hardware and firmware, compiler/toolchain, build command, complete output,
and whether the modules were built against the running kernel's exact build
tree.

## First runtime record

On disposable hardware with serial/console recovery:

1. Record uname, dmesg, hw.machine_arch, hw.pagesize, hw.ncpu, and CPU features.
2. Load and unload modules in the documented order.
3. Record kern.xnubsd* sysctls and kernel messages.
4. Verify EBUSY unload behavior with a held FKI reference and a live PAC domain.
5. If CPU online/offline is supported, document that current snapshots do not
   track it; do not interpret the test as hotplug support.
6. Preserve sanitized crash dumps and logs for failures.

## Gate before XNU execution

Do not enable execution until reserved-memory ownership, independent pmap/TLB
management, exception and interrupt handling, full CPU-state save/restore,
PAC key save/install/restore, CPU migration/hotplug policy, and deterministic
rollback have design reviews and hardware tests.
