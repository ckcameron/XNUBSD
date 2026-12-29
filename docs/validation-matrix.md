# Validation matrix

| Check | Result for imported source | What it proves |
|---|---|---|
| `sh tests/check-source.sh` | Not run in a local checkout | Portable source-contract script now contains 134 positive source predicates; script not executed in this environment |
| In-memory source-contract review | The prior 114 predicates passed an in-memory review before the TLBI encoder additions. The current script has 134 predicates; the 20 new predicates have not yet been evaluated in this environment. | Presence and consistency checks only; not a C compile or execution test |
| Pinned FreeBSD VM allocator/release source audit | Completed against `7d5c3cf5c4aada6bf80b8f9c1416bb7036f2212f` | Candidate API and unmanaged-page release semantics documented; no module linkability or runtime claim |
| FreeBSD ARM64 direct-map API audit | Completed against `ba5f4f4a9ee3628812e7f6b673dd2c4c99a7140c` | `PHYS_IN_DMAP()` performs a mapping lookup and `PHYS_TO_DMAP()` derives the host VA; source audit only |
| Memory provider source implementation | Added to FKI KLD; not compiled | Bounded runs, rollback, opaque handles, references, RESERVED-only release path present in source |
| XNU physical-memory inventory | Added to bootstrap KLD; not compiled or invoked | Explicit arena import, extent validation, overlap checks, held arena reference |
| ARM64 pmap geometry planner | Added to bootstrap KLD; not compiled or executed | Validates initial geometry and derives table shape only |
| Page-table backing allocator | Added to bootstrap KLD; not compiled or exercised | Host-page ownership tags, granule-specific frees, and aligned first-fit allocation; no physical mappings |
| ARM64 descriptor encoders | Added to bootstrap KLD; not compiled or hardware/emulator-tested | Encodes table, block, and page descriptors with initial W^X/MAIR/shareability policy |
| ARM64 table hierarchy and inactive pmap transactions | Added to bootstrap KLD; not compiled or executed | Allocates/zeros root and intermediate tables; page and level-1/level-2 block map, unmap, protect, range-aware physical-alias W^X checks, empty-table pruning, transactional block splitting/coalescing, range unmap/protection, and partial-insertion rollback; no activation/cache/TLB work |
| FreeBSD ARM64 TLB/SMP source audit | Completed against FreeBSD 16-CURRENT commit `ba5f4f4a9ee3628812e7f6b673dd2c4c99a7140c` | Audits VA/ASID operand layout, DSB/TLBI/ISB sequencing, integrated ASID epochs, and generic rendezvous constraints; source audit only |
| Pure ARM64 TLBI operand encoders | Added to bootstrap KLD; not compiled or executed | Constructs VA[55:12]+ASID[63:48] and ASID-only operands; validates granule alignment, canonical VA, and configured ASID width; emits no privileged instructions |
| ARM64 BBM, shootdown, and ASID design | Design document added; no implementation or architecture review | Defines live-descriptor BBM, invalidation scopes, SMP acknowledgements, deferred table reclamation, ASID generations/rollover, cache maintenance, and activation gates; does not authorize live operations |
| FreeBSD 16-CURRENT/arm64 KLD build (4 KiB) | Not run | No compile claim |
| FreeBSD 16-CURRENT/arm64 KLD build (16 KiB) | Not run | No compile claim |
| Module load/unload on FreeBSD/arm64 | Not run | No runtime claim |
| PAC availability on hardware | Unknown / not probed | No PAC usability claim |
| PAC key-domain switching | Not implemented | No key isolation claim |
| XNU entry/exit | Not implemented | No hosted-XNU execution claim |

See the [maintainer audit findings](maintainer-guide.md#known-audit-findings) for required regression cases, including coalesced-block metadata retention.

## First target build record

Record the FreeBSD release and source revision, kernel configuration,
hardware and firmware, compiler/toolchain, build command, complete output,
and whether the modules were built against the running kernel's exact build
tree. Resolve all compiler warnings and errors before attempting to load.

## First runtime record

On disposable hardware with serial/console recovery:

1. Record `uname -a`, `dmesg`, `hw.machine_arch`, `hw.pagesize`,
   `hw.ncpu`, and relevant CPU feature output.
2. Load and unload modules in dependency order.
3. Record `kern.xnubsd*` sysctls and kernel messages.
4. Test unload refusal with a held FKI reference and a live PAC domain.
5. Do not interpret CPU online/offline tests as hotplug support; current
   capability values are snapshots.
6. Preserve sanitized crash dumps and logs for failures.

## Gate before XNU execution

Do not enable XNU execution until reserved-memory ownership, independent
pmap/TLB management, exception and interrupt handling, full CPU-state
save/restore, PAC key save/install/restore, CPU migration/hotplug policy,
and deterministic rollback have design reviews and hardware tests.
