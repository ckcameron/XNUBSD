#!/bin/sh
# Portable source-contract checks only. These do not compile kernel code.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
fail() { echo "FAIL: $*" >&2; exit 1; }
need() { grep -Fq -- "$2" "$root/$1" || fail "$1 lacks: $2"; }

need kmod/xnubsd/xnubsd.c '#ifndef __aarch64__'
need kmod/xnubsd_fki/xnubsd_fki.c 'xnubsd_fki_acquire'
need kmod/xnubsd_fki/xnubsd_fki.c 'arc4random_buf'
need kmod/xnubsd_fki/xnubsd_fki.c 'xnubsd_pauth_domain_component_init'
need kmod/xnubsd_fki/xnubsd_caps.c 'PAGE_SIZE == 16384'
need kmod/xnubsd_fki/xnubsd_pauth.c 'PAC status unknown'
need kmod/xnubsd_fki/xnubsd_pauth_domain.c 'explicit_bzero'
need kmod/xnubsd_fki/xnubsd_pauth_domain.c 'APIA, APIB, APDA, APDB, APGA'
need include/xnubsd_fki.h 'XNUBSD_FKI_ABI_MINOR 3u'
need docs/fki-v0.3.md 'Host page size is reported at runtime'

# The build must expose only the two intended KLDs.
need kmod/Makefile 'SUBDIR+=	xnubsd_fki'
if grep -Eq 'SUBDIR.*xnubsd_(caps|pauth|pauth_domain)' "$root/kmod/Makefile"; then
	fail "obsolete standalone component KLD remains in build list"
fi

# The host-page size must not be frozen at 4 KiB in ABI headers.
if grep -Eq 'XNUBSD_(FKI|MEMORY)_PAGE_SIZE[[:space:]]+4096' "$root/include"; then
	fail "fixed 4 KiB page-size ABI constant found"
fi

# Ensure no non-arm64 architecture target is introduced.
if grep -R -nE '(^|[^[:alnum:]_])amd64([^[:alnum:]_]|$)' \
    "$root/kmod" "$root/include"; then
	fail "non-arm64 target reference found in kernel sources"
fi

echo "XNUBSD source-contract checks: PASS"
