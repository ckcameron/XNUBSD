# Kernel module reference

This documents the initial imported KLD prototype. It is not a claim that the
modules compile or have been validated on FreeBSD/arm64.

| KLD | Responsibility | Important limitation |
|---|---|---|
| `xnubsd.ko` | ARM64-only load/unload bootstrap | Does not execute XNU |
| `xnubsd_caps.ko` | Snapshot page size, CPU count, physical memory | No reservation or hotplug tracking |
| `xnubsd_fki.ko` | Limited kernel-internal FKI services | No guest-callable trampoline |
| `xnubsd_pauth.ko` | PAC status placeholder | Reports UNKNOWN; no privileged probe |
| `xnubsd_pauth_domain.ko` | Inert five-key domain storage | Does not install keys in hardware |

## Bootstrap

The bootstrap KLD registers a module event handler and emits load/unload
diagnostics. Its compile-time guard rejects non-AArch64 builds. No foreign
code is entered and no exception level or translation regime is changed.

## Capability inventory

The inventory module captures `PAGE_SIZE`, `mp_ncpus`, and the physical
memory count at load time. The 4 KiB result is a compatibility comparison,
not a memory reservation. Values are snapshots and do not track hotplug.

## FKI provider

The current provider offers:

- Size-checked, zero-initialized capability query.
- Monotonic time from `nanouptime()`, converted to nanoseconds.
- Kernel CSPRNG bytes, bounded to 1 MiB per request.
- Bounded diagnostic text logging, maximum 1024 bytes.
- A cooperating-consumer reference count that blocks unload while nonzero.

The fixed-width host-neutral declarations are in
`include/xnubsd_fki.h`; FreeBSD-private declarations are in
`include/xnubsd_fki_kern.h`. This API is not the final XNU-facing ABI.
There is no event queue, opaque memory handle, per-CPU callback, asynchronous
completion protocol, or guest-callable trampoline.

The reference count is a lifetime convention for cooperating kernel code,
not a security boundary against arbitrary kernel callers. Consumers must
also establish a KLD dependency on the provider.

## PAC status

The PAC module reports status `-1` (unknown). This is intentional. A proper
probe must use the target FreeBSD branch's CPU feature framework and establish
that the OS enabled PAC on every eligible CPU. The prototype does not read
privileged ID or control registers and does not modify PAC state.

## PAC key-domain storage

The domain storage reserves five 128-bit key pairs: APIA, APIB, APDA, APDB,
and APGA. The bytes are initialized with the kernel CSPRNG and explicitly
zeroed before free. The API is kernel-private.

This is inert storage only. It does not save FreeBSD keys, install XNU keys,
restore host keys, or prevent interrupts/preemption while a foreign key set
is active. A production interface needs stronger opaque-handle ownership
and concurrent-destruction rules.

## Build

Each KLD uses `bsd.kmod.mk`; the top-level directories use
`bsd.subdir.mk`. Build against the exact FreeBSD source/build tree for the
target. Source-pattern checks on another OS do not validate API compatibility,
linkage, module dependencies, or runtime behavior.
