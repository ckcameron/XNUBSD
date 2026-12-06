# Kernel module reference

This is an inventory of the prototype source, not a claim that the modules
have been built or validated on FreeBSD/arm64.

| KLD | Responsibility | Limitation |
|---|---|---|
| xnubsd.ko | ARM64-only load/unload bootstrap | Does not load or execute XNU |
| xnubsd_caps.ko | Snapshot page size, CPU count, physical memory | No reservation or hotplug tracking |
| xnubsd_fki.ko | Limited FKI host services | No guest trampoline, event queue, or memory handles |
| xnubsd_pauth.ko | PAC probe and host-context helpers | Uses FreeBSD's PAC context; no XNU key switching |
| xnubsd_pauth_domain.ko | Opaque five-key domain storage | Does not install keys in hardware |

## Bootstrap

The bootstrap KLD registers a module event handler and emits load/unload
diagnostics. The compile-time architecture guard intentionally rejects
non-AArch64 builds. No foreign code is entered.

## Capability inventory

The inventory module records PAGE_SIZE, mp_ncpus, and the physical-page count
at load time. Its 4 KiB result is a compatibility comparison, not a memory
reservation. The values are snapshots and do not track CPU or memory hotplug.

## FKI provider

The kernel-side API currently provides:

- Size-checked, zero-initialized capability query.
- Monotonic time converted from nanouptime() to nanoseconds.
- Kernel CSPRNG bytes with a 1 MiB request bound.
- Bounded diagnostic logging with a 1024-byte maximum.
- Consumer references that prevent unload while held.

This API is not itself the guest ABI. XNU must eventually call a versioned
trampoline table, not import FreeBSD kernel symbols. There is no event queue,
opaque memory handle, per-CPU context, or asynchronous completion protocol.

The logging routine treats input as a byte string and appends a NUL terminator;
embedded NUL bytes truncate the rendered message. It is not binary logging.

## PAC probe and helpers

The PAC module performs a load-time SMP rendezvous and records per-CPU counts
for architectural feature fields, SCTLR enable bits, and PAC round trips.
This is not a complete platform qualification mechanism: CPU hotplug and
hosted-XNU CPU admission are not integrated. Verify register definitions and
CPU feature interfaces against the exact FreeBSD branch before relying on it.

The sign/auth helpers use the current FreeBSD execution context's APIA/APDA
keys. They must not be used for XNU pointers.

## PAC key-domain storage

The domain module allocates opaque storage for APIA, APIB, APDA, APDB, and
APGA key pairs, initializes the bytes from the kernel CSPRNG, and explicitly
zeroes the allocation before freeing it. It refuses unload while domains
remain live.

This is storage only. It is not connected to a consumer or hardware key
registers. It does not save host keys, install guest keys, restore host keys,
or prevent preemption/interrupts while a guest key set is active.

## Build system

Each KLD directory uses bsd.kmod.mk; the top-level directory uses
bsd.subdir.mk. Build against the exact FreeBSD source/build tree for the
target. Static checks on another OS do not validate FreeBSD API compatibility,
linkage, module dependencies, or runtime behavior.
