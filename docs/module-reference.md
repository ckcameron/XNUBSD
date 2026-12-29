# Kernel module reference

XNUBSD uses two loadable kernel modules. The split follows the reference
project's separation between the hosted-XNU runtime and host-side services.
Subsystems are separate source files, not separate KLDs.

| KLD | Responsibility | Important limitation |
|---|---|---|
| `xnubsd.ko` | ARM64-only XNU runtime/bootstrap boundary | Still a bootstrap stub; does not execute XNU |
| `xnubsd_fki.ko` | FreeBSD host-service provider | FKI services are kernel-internal; no guest-callable trampoline |

## XNU runtime module

The runtime KLD currently registers a module event handler and emits
load/unload diagnostics. Its compile-time guard rejects non-AArch64 builds.
No foreign code is entered and no exception level or translation regime is
changed.

| Source component | Responsibility | Limit |
|---|---|---|
| [xnubsd.c](../kmod/xnubsd/xnubsd.c) | Module event handler and geometry query | Acquires provider; no arena reservation at module load |
| [xnubsd_physmem.c](../kmod/xnubsd/xnubsd_physmem.c) | Explicit arena import, allocation granules and geometry checks | Caller serialization and separate arena/provider lifetime |
| [xnubsd_arm64_pmap.c](../kmod/xnubsd/xnubsd_arm64_pmap.c) | Table and leaf descriptor encoders | No register writes |
| [xnubsd_arm64_pt.c](../kmod/xnubsd/xnubsd_arm64_pt.c) | Inactive hierarchy and mapping operations | Not executed; known metadata gap in coalescing |
| [xnubsd_arm64_tlbi.c](../kmod/xnubsd/xnubsd_arm64_tlbi.c) | Pure operand encoders | No instructions, barriers or IPIs |

## FKI provider module

The provider owns the lifecycle of its internal components:

| Source component | Responsibility | Current limitation |
|---|---|---|
| `xnubsd_fki.c` | FKI service ABI, references, provider lifecycle | No guest-callable trampoline |
| `xnubsd_caps.c` | Host page size, CPU count, physical-memory snapshot | Snapshot only; no hotplug tracking or reservation |
| `xnubsd_pauth.c` | PAC capability status | Reports UNKNOWN; no privileged probe |
| `xnubsd_pauth_domain.c` | Five-key inert PAC-domain storage | Does not install keys in hardware |
| `xnubsd_memory.c` | Bounded physical arena extents, generation-tagged handles, rollback, references | Preliminary source implementation; no FreeBSD build or runtime validation; no XNU pmap transport |

The provider offers a size-checked capability query, monotonic time via
`nanouptime()`, kernel CSPRNG bytes bounded to 1 MiB per request, bounded
diagnostic logging (1024 bytes), and a cooperating-consumer reference count
that blocks unload while nonzero. The memory component allocates bounded physical runs with the pinned FreeBSD no-object contiguous allocator, publishes handles only after full success, and limits release to inactive RESERVED arenas.

Host page size is reported from the running FreeBSD kernel. The inventory
identifies 4 KiB and 16 KiB configurations as supported project targets;
this is not proof that either configuration has been compiled or validated.
No fixed page-size constant is part of the FKI ABI.

The reference count is a lifetime convention for cooperating kernel code,
not a security boundary against arbitrary kernel callers. Consumers must
also establish a KLD dependency on the provider and hold the reference while
using provider-owned facilities such as PAC domains.

## PAC status and key-domain storage

The PAC status component reports `-1` (unknown). A proper probe must use the
target FreeBSD branch's CPU feature framework and establish that the OS
enabled PAC on every eligible CPU.

The key-domain component stores five 128-bit key pairs: APIA, APIB, APDA,
APDB, and APGA. The bytes are initialized with the kernel CSPRNG and
explicitly zeroed before free. This is inert storage only; it does not save
FreeBSD keys, install XNU keys, restore host keys, or prevent interrupts or
preemption while a foreign key set is active.

## Build

Both KLDs use `bsd.kmod.mk`; the top-level directory uses
`bsd.subdir.mk`. Build against the exact FreeBSD source/build tree and
kernel configuration for the target. Source-pattern checks do not validate
API compatibility, linkage, module dependencies, or runtime behavior.
