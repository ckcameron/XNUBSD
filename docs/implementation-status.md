# Implementation status

This import adds the prototype KLD source tree to the repository. It is a
source import, not a claim of a successful FreeBSD build.

| Component | State in this commit |
|---|---|
| `xnubsd.ko` | ARM64-only bootstrap module |
| `xnubsd_caps.ko` | Load-time host capability snapshot |
| `xnubsd_fki.ko` | Limited in-kernel FKI service provider |
| `xnubsd_pauth.ko` | Explicit UNKNOWN PAC status; no privileged probe |
| `xnubsd_pauth_domain.ko` | Five-key inert storage and zeroization |
| XNU execution | Not implemented |
| Independent XNU pmap/TLB | Not implemented |
| Reserved physical-memory arena | Not implemented |
| Exception/interrupt forwarding | Not implemented |
| PAC hardware key switching | Not implemented |

## Known engineering caveats

The KLD code has not been compiled against a specific FreeBSD branch. API
names, include paths, module dependencies, sysctl macros, and loader behavior
must be checked against the actual target source tree. In particular, the
prototype PAC domain lifecycle assumes callers do not destroy the same domain
concurrently or pass stale pointers; a production API needs opaque handles
with stronger ownership and reference semantics.

The FKI provider's consumer count is a lifetime convention for cooperating
kernel code, not protection against arbitrary in-kernel callers. The module
dependency graph must also ensure the provider cannot unload before dependent
consumer modules.

No XNU code is included in this import. The project still needs a source-level
comparison with xnulinux to define the shared XNU patch layer and a clean,
license-preserving FreeBSD host implementation.
