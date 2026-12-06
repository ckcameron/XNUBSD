# FKI provider v0.2 prototype

The current provider offers a narrow set of FreeBSD kernel services:
capability query, monotonic time, random bytes, bounded diagnostic logging,
and reference-counted provider lifetime.

## ABI boundary

`include/xnubsd_fki.h` is host-neutral and uses fixed-width fields.
`include/xnubsd_fki_kern.h` is FreeBSD-private and may use native kernel
types. The latter must never be included by XNU code.

The capability query checks the caller's declared structure size and fills a
local zeroed structure before copying it out. Feature flags describe only the
implemented service subset. The ABI is not yet a guest-callable trampoline
table, and there is no asynchronous event or memory-handle API.

## Lifetime

Consumers call `xnubsd_fki_acquire()` before retaining provider access and
call `xnubsd_fki_release()` when finished. Unload returns `EBUSY` while
references remain. The prototype assumes consumers are built as dependent
KLDs and obey the reference protocol; this is not a security boundary against
arbitrary kernel code.

## Services and limits

- Monotonic time: `nanouptime()`, returned as unsigned nanoseconds.
- Randomness: `arc4random_buf()`, maximum request 1 MiB.
- Logging: maximum 1024 bytes; treated as text, not binary.
- Capabilities: 4 KiB pages are advertised only when `PAGE_SIZE == 4096`.

## Not implemented

No reserved-memory allocator, opaque physical-memory handles, page-table
operations, fault dispatch, IPI routing, per-CPU callbacks, CPU lifecycle
notification, execution trampoline, or XNU entry/exit support exists.
