#!/bin/sh
# Portable source-contract checks only. These do not compile kernel code.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
fail() { echo "FAIL: $*" >&2; exit 1; }
need() { grep -Fq -- "$2" "$root/$1" || fail "$1 lacks: $2"; }

need kmod/xnubsd/xnubsd.c '#ifndef __aarch64__'
need kmod/xnubsd_caps/xnubsd_caps.c 'PAGE_SIZE == 4096'
need kmod/xnubsd_fki/xnubsd_fki.c 'xnubsd_fki_acquire'
need kmod/xnubsd_fki/xnubsd_fki.c 'arc4random_buf'
need kmod/xnubsd_pauth/xnubsd_pauth.c 'PAC status unknown'
need kmod/xnubsd_pauth_domain/xnubsd_pauth_domain.c 'explicit_bzero'
need kmod/xnubsd_pauth_domain/xnubsd_pauth_domain.c 'APIA, APIB, APDA, APDB, and APGA'
need include/xnubsd_fki.h 'XNUBSD_FKI_ABI_MINOR 2u'
need docs/fki-v0.2.md 'Not implemented'

# Ensure no non-arm64 compatibility target is accidentally introduced.
if grep -R -nE '(^|[^[:alnum:]_])amd64([^[:alnum:]_]|$)' "$root/kmod" "$root/include"; then
	fail "non-arm64 target reference found in kernel sources"
fi

echo "XNUBSD source-contract checks: PASS"
