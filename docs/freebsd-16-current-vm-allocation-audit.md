# FreeBSD 16-CURRENT VM allocation audit

## Pinned source snapshot

This audit is against the FreeBSD source repository `freebsd/freebsd-src` at:

- Commit: `7d5c3cf5c4aada6bf80b8f9c1416bb7036f2212f`
- Branch observed: `main`
- Snapshot date: 2026-12-06
- Relevant source files:
  - `sys/vm/vm_page.h`
  - `sys/vm/vm_page.c`
  - `sys/arm64/arm64/pmap.c`

This is a reproducible source snapshot, not a promise that FreeBSD `main` will remain at this revision. Before a build or implementation is accepted, refresh the audit against the exact FreeBSD 16-CURRENT checkout and kernel build tree used for validation. Record that checkout's commit separately.

## Verified allocator contract

At the pinned revision, `sys/vm/vm_page.h` declares:

```c
vm_page_t vm_page_alloc_noobj_contig(int req, u_long npages,
    vm_paddr_t low, vm_paddr_t high, u_long alignment,
    vm_paddr_t boundary, vm_memattr_t memattr);
```

The companion domain-specific form is also declared. The no-object contiguous allocator is a closer fit for an arena whose pages are not owned by a vnode or ordinary VM object than the object-backed `vm_page_alloc_contig()` API.

The implementation in `sys/vm/vm_page.c` establishes these relevant properties:

- `npages` must be greater than zero.
- `alignment` and nonzero `boundary` are power-of-two physical-address constraints.
- The returned run is physically contiguous; this is a per-extent allocator, not an 8 GiB fragmented-arena allocator.
- It initializes the returned pages as unmanaged (`VPO_UNMANAGED`) and removes them from normal page queues.
- `VM_ALLOC_WIRED` establishes one wiring reference for each returned page and increments the global wired-page accounting.
- `VM_ALLOC_ZERO` zeroes pages that are not already zero before the pages are exposed.
- `VM_ALLOC_NODUMP` marks the pages so they are excluded from kernel dumps.
- The function returns the first `vm_page_t` in the contiguous run or `NULL`.

The accepted flag mask is `VPANC_FLAGS` in the no-object contiguous allocator: `VM_ALLOC_COMMON | VM_ALLOC_COUNT_MASK | VM_ALLOC_NORECLAIM | VM_ALLOC_WAITOK`. `VM_ALLOC_COMMON` includes class, `VM_ALLOC_NODUMP`, `VM_ALLOC_NOWAIT`, `VM_ALLOC_WAITFAIL`, `VM_ALLOC_WIRED`, and `VM_ALLOC_ZERO`. The implementation explicitly rejects the simultaneous `VM_ALLOC_WAITOK | VM_ALLOC_NORECLAIM` combination. Do not infer accepted flags from the object-backed allocator; the no-object contiguous path has its own contract.

## Matching release path

The same revision's `vm_page_unwire()` dispatches unmanaged pages to `vm_page_unwire_unmanaged()`. The latter drops a wiring reference and calls `vm_page_free()` when the last reference is released. Thus, for pages returned by `vm_page_alloc_noobj_contig(..., VM_ALLOC_WIRED | ...)`, the matching per-page release operation is an unwire of the allocator-established reference, using the unmanaged-page path.

This is materially different from treating the returned pages as ordinary object-backed pages and freeing them with an assumed generic object teardown. Do not use `vm_page_free_toq()` directly on these wired pages. The allocator-established wire reference must be released exactly once per page, after the XNU consumer has stopped accessing it and all mappings have been removed.

The provider must retain enough metadata to enumerate every page in every run and to roll back partial arena construction. The release loop must be written against the exact kernel API and page-descriptor semantics in the target tree; do not assume that a generic `vm_page_t` pointer can be treated as an array unless the implementation's documented allocation contract supports that iteration.

## Recommended implementation direction

For each bounded arena extent:

1. Convert the requested byte count to host pages using checked arithmetic and the runtime host `PAGE_SIZE`.
2. Call `vm_page_alloc_noobj_contig()` for one physically contiguous extent, using `VM_ALLOC_NORMAL`, `VM_ALLOC_NOWAIT`, `VM_ALLOC_WIRED`, and `VM_ALLOC_ZERO` (plus `VM_ALLOC_NODUMP` when requested). `VPANC_FLAGS` accepts both `VM_ALLOC_NOWAIT` and `VM_ALLOC_WAITOK`; the provider deliberately chooses NOWAIT because physical fragmentation can prevent a large contiguous run from ever becoming available, making a sleep/retry loop an undesirable reservation policy. The small metadata allocations still use `M_WAITOK`, so the API remains a sleepable-thread-context operation. Add `VM_ALLOC_NODUMP` only when the provider policy requires it and the target header confirms it is supported.
3. Use the host base-page size as the minimum alignment and ensure all physical-address constraints are powers of two as required by the allocator.
4. Record the returned page run and exact page count before publishing the reservation handle.
5. If any later extent allocation fails, unwind every prior run by dropping exactly the references established by the allocator. Do not publish a partial reservation.
6. Keep the arena's ownership records private to the FKI provider. Only the trusted bootstrap path may obtain physical extent descriptors.
7. Keep release disabled for ACTIVE arenas until XNU stop, unmap, TLB invalidation, and quiescence are implemented and proven.

The 256 MiB extent ceiling remains a policy choice, not a property of FreeBSD's VM allocator. An extent of that size is still a large contiguous physical allocation and may fail under fragmentation; the provider must handle failure cleanly. The logical arena should therefore consist of multiple bounded runs, not one contiguous allocation.

## Important unresolved points

This source audit does not yet establish:

- That every relevant VM allocator symbol is exported for use by an external KLD in the target kernel configuration.
- That the proposed calls compile and link in an out-of-tree module against the exact 16-CURRENT kernel build tree.
- That 256 MiB is a practical extent size on supported hardware or under memory fragmentation.
- That the chosen memory attribute is correct for the eventual XNU pmap mapping and any DMA/device use.
- That external KLD code can rely on the same page-descriptor array iteration pattern; the allocator implementation itself uses pointer iteration across the returned run, but KLD ABI/linkage remains untested.
- That module unload, concurrent reserve/release, and partial rollback are correct.
- That either 4 KiB or 16 KiB ARM64 host configuration has been built or boot-tested.

These are implementation and validation gates, not assumptions to paper over. No allocator implementation is claimed by this audit.

## ARM64 page-size observation

At the pinned revision, `sys/arm64/arm64/pmap.c` selects translation invalidation encodings using the kernel's compile-time `PAGE_SIZE`, with explicit 4 KiB and 16 KiB cases. This confirms that the FreeBSD ARM64 pmap implementation has page-size-specific translation handling. It does not establish that a particular board/firmware/kernel configuration boots successfully with a 16 KiB host page, nor does it couple the XNU translation granule to FreeBSD's host page size.

Keep these values separate in XNUBSD:

- FreeBSD host base page: runtime `PAGE_SIZE`.
- XNU VM page: build/runtime property of the XNU image.
- XNU stage-1 translation granule: selected translation regime for the XNU world.

## Source navigation

- [Pinned vm_page.h](https://github.com/freebsd/freebsd-src/blob/7d5c3cf5c4aada6bf80b8f9c1416bb7036f2212f/sys/vm/vm_page.h)
- [Pinned vm_page.c](https://github.com/freebsd/freebsd-src/blob/7d5c3cf5c4aada6bf80b8f9c1416bb7036f2212f/sys/vm/vm_page.c)
- [Pinned ARM64 pmap.c](https://github.com/freebsd/freebsd-src/blob/7d5c3cf5c4aada6bf80b8f9c1416bb7036f2212f/sys/arm64/arm64/pmap.c)
