# Third-party source notices and attribution

This document records upstream projects relevant to XNUBSD's design and
potential source imports. It is an attribution and provenance guide, not a
substitute for reviewing the license header and license file accompanying
each imported file.

## xnulinux (AFK-surf)

- **Project:** xnulinux.
- **Repository:** https://github.com/AFK-surf/xnulinux
- **Acknowledgement:** XNUBSD acknowledges the developers and contributors
  to xnulinux as the principal architectural reference for its ARM64
  hosted-XNU research, including the host/guest service separation expressed
  through the Foreign Kernel Interface (FKI).
- **Relationship:** XNUBSD is an independent FreeBSD-oriented implementation.
  It draws on xnulinux's published architecture and design concepts; it does
  not copy or port the Linux host-kernel implementation. This acknowledgement
  is not an assertion of endorsement by xnulinux's maintainers.

## Apple XNU

- **Project:** XNU, the hybrid kernel used in Apple's Darwin operating system.
- **Official source:** https://github.com/apple-oss-distributions/xnu
- **Attribution:** Copyright and other notices in Apple-originated source
  must be preserved. XNU source is distributed under the terms identified
  by its own files and repository, including the Apple Public Source License
  2.0 where applicable.
- **License text:** https://opensource.apple.com/apsl/
- **Handling rule:** Do not assume the repository's BSD 3-Clause license
  applies to XNU files. Keep Apple-originated files, modifications, and
  their provenance identifiable, and satisfy the applicable APSL notice,
  source-availability, and redistribution requirements.

## Mach and Carnegie Mellon University

XNU incorporates the Mach kernel, which was developed at Carnegie Mellon
University. XNUBSD acknowledges Carnegie Mellon University's contribution to
the development of Mach and the resulting Mach heritage in XNU.

This attribution is historical and technical. It does not state that
Carnegie Mellon University authored XNU as a whole, contributed to XNUBSD,
or endorses this project. For any Mach-derived source actually copied or
adapted into XNUBSD, preserve the exact copyright and license notices present
in that source and determine its applicable license independently; do not
infer licensing terms from this general acknowledgement.

## FreeBSD

XNU also contains BSD components, including components with FreeBSD
lineage. Any source imported from FreeBSD must retain the copyright and
license notices applicable to that source. The XNUBSD FreeBSD-side code
remains subject to the license stated in its own files and the repository
unless otherwise noted.

## Project authorship and endorsement

XNUBSD is an independent project. Apple Inc. and Carnegie Mellon University
are acknowledged as upstream/historical contributors as described above;
neither organization is represented as a sponsor, contributor to XNUBSD, or
endorser of this project.

## Required source-import practice

Before importing or adapting third-party code:

1. Record the upstream repository and exact revision or release.
2. Preserve file-level copyright, license, and attribution notices.
3. Record modifications and the identity of the upstream source in the
   relevant file header or adjacent provenance documentation.
4. Verify redistribution and source-disclosure obligations for the
   applicable license.
5. Do not combine incompatible licensing assumptions or remove notices.
