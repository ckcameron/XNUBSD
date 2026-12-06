# Security policy

XNUBSD is experimental kernel software and is not suitable for production.
A kernel defect can panic the host, corrupt memory, expose privileged state,
or make a machine unbootable.

## Reporting

Do not publish exploit details or sensitive crash dumps in a public issue.
Use GitHub's private vulnerability reporting for this repository when
available. Include the affected commit, FreeBSD revision, architecture, CPU
model, configuration, reproduction steps, and sanitized logs.

## Current security boundary

The current prototype does not execute XNU and does not establish an isolation
boundary between FreeBSD and XNU.

- PAC key-domain storage is not hardware key isolation.
- PAC probe results are a load-time snapshot, not CPU-hotplug admission.
- No independent XNU pmap, TLB domain, exception path, or memory reservation
  exists.
- FKI routines are prototype kernel-internal interfaces, not a hardened
  untrusted-call boundary.

Do not load these modules on a machine whose availability or data matters.
