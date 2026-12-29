# Maintainer guide

This is a map of the repository's source boundaries, not an assertion of
kernel correctness. XNUBSD targets FreeBSD 16-CURRENT/arm64; neither 4 KiB
nor 16 KiB configurations have been compiled or loaded. No XNU image runs.

## References and ownership

```mermaid
sequenceDiagram
    participant K as xnubsd bootstrap
    participant F as FKI provider
    participant A as Arena provider
    participant I as Explicit inventory
    participant T as Inactive table builder
    K->>F: acquire provider reference
    K->>F: obtain dispatch / query geometry
    Note over K,F: Actual MOD_LOAD stops here
    Note over A,T: Later explicit construction paths, not called by MOD_LOAD
    F->>A: region_alloc (bounded wired extents)
    I->>A: acquire arena, query metadata/extents
    T->>I: allocate table backing
    T->>T: validate PA and direct-map coverage; write inactive descriptors
    T->>I: destroy table hierarchy, return backing
    I->>A: drop arena reference
    F->>A: region_free (only RESERVED and unreferenced)
    K->>F: release provider reference
```

The KLD dependency and cooperating FKI reference are both necessary.
The latter prevents provider unload while consumers hold dispatch-table
pointers. It is not a security boundary. `fki_lock` guards provider
availability and consumer count; the memory and PAC-domain components
each have their own mutex. Initialization is ordered and failure unwinds
preceding components. Provider unload refuses busy references, arenas, and
PAC domains; it does not authorize arbitrary kernel callers.

Arena construction uses sleepable metadata allocation and nonblocking
physical-run allocation. No handle is published until all runs succeed.
Handles have generation and allocation ID components. The memory component
mutex protects the registry and arena references; physical pages are freed
after the arena is removed from lookup. Inventory import separately pins
the arena, checks nonoverlapping extents, and tracks table backing by
whole host ownership units. The caller must serialize inventory and
inactive page-table operations, and must keep the inventory alive until
all tables are destroyed.

## Translation path

```mermaid
flowchart TD
    G["Independent host / XNU / granule geometry"] --> L["Derive start level and index widths"]
    L --> B["Allocate root and intermediate table backing"]
    B --> D["Verify each ownership unit in direct map"]
    D --> V["Canonical VA, alignment and PA extent validation"]
    V --> P["Descriptor encoder: level, protection, attributes"]
    P --> M["Inactive descriptor + mapping metadata"]
    M --> R["Range preparation / boundary block split"]
    R --> Q["Validate effective W^X aliases and operation"]
    Q --> S["Commit inactive descriptors, prune empty tables"]
    S -.-> N["Activation forbidden: BBM, TLB/SMP, ASID and world-switch absent"]
    classDef source fill:#174C67,color:#fff,stroke:#7DD3FC
    classDef gate fill:#793B12,color:#fff,stroke:#FDBA74
    class G,L,B,D,V,P,M,R,Q,S source
    class N gate
```

The direct map is used to access table storage, **not** to reuse FreeBSD's
active translation hierarchy. The encoder checks one full extent and
permission/attribute constraints. W^X alias checks within the inactive
builder depend on complete mapping metadata. Map operations retain rollback
metadata for new intermediate pages; range preparation may split blocks
without changing their effective mapping. Range unmapping can partially
complete if a structural error occurs during removal. Do not infer
atomicity of arbitrary operations. The separate TLBI helpers encode
operands only and emit no privileged instructions.

## Known audit findings

This inspection did not change kernel semantics.

- **Incomplete coalescing metadata:** in
  [pt_coalesce_block](../kmod/xnubsd/xnubsd_arm64_pt.c), the parent
  descriptor is replaced with a block descriptor and child mapping
  records are removed, but no replacement parent mapping record is
  installed. Subsequent metadata-based lookup or alias validation could
  omit that mapping. Do not rely on the coalescing path until the invariant
  is repaired and regression tests cover split/coalesce/unmap/protect
  and overlapping physical aliases.
- **Lifetime conventions are not runtime verification.** FKI references,
  arena references and caller serialization are required of trusted
  callers. Review error unwinds and stress races under a target diagnostic
  kernel before asserting correctness.
- **No executable host/XNU transition.** All activation, live BBM,
  shootdown, ASID rollover, interrupt handling and PAC hardware switching
  remain design work. Keep the root PA inactive.

## Verification checklist

1. Run the portable source-contract checks. They inspect source patterns,
   not compiler correctness or runtime behavior.
2. On native ARM64 FreeBSD with the exact matching kernel source/build
   tree, record compiler, source revision, kernel config, and page size;
   build both KLDs and resolve warnings/errors before any load.
3. Use disposable hardware and console recovery. Exercise provider
   reference refusal, arena acquisition/rollback, and PAC-domain teardown.
4. Test synthetic inactive mappings and metadata invariants for each
   granule/host page combination, including error paths and alias checks.
5. Before activation, require architecture review and dedicated hardware
   tests for barriers, TLB visibility, SMP acknowledgments, cache
   maintenance, register save/restore, and exception paths.

See [validation matrix](validation-matrix.md), [implementation status](implementation-status.md),
[translation maintenance](arm64-translation-maintenance.md), and
[third-party notices](third-party-notices.md). Keep upstream copyright and
license notices and provenance intact; do not copy Linux host implementation
into FreeBSD-side code.
