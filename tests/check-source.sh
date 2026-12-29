#!/bin/sh
# Portable source-contract checks only. These do not compile kernel code.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
fail() { echo "FAIL: $*" >&2; exit 1; }
need() { grep -Fq -- "$2" "$root/$1" || fail "$1 lacks: $2"; }

need kmod/xnubsd/xnubsd.c '#ifndef __aarch64__'
need kmod/xnubsd/xnubsd.c 'xnubsd_fki_acquire'
need kmod/xnubsd/xnubsd.c 'xnubsd_fki_memory_ops'
need kmod/xnubsd/xnubsd.c 'get_geometry'
need kmod/xnubsd/xnubsd.c 'MODULE_DEPEND(xnubsd, xnubsd_fki'
need kmod/xnubsd/xnubsd_physmem.c 'xnubsd_physmem_import'
need kmod/xnubsd/xnubsd_physmem.c 'xnubsd_physmem_pt_page_alloc'
need kmod/xnubsd/xnubsd_physmem.c 'page_table_pages_allocated != 0'
need kmod/xnubsd/xnubsd_physmem.c 'allocation_granules'
need kmod/xnubsd/xnubsd_arm64_pmap.c 'xnubsd_arm64_pmap_table_descriptor'
need kmod/xnubsd/xnubsd_arm64_pmap.c 'xnubsd_arm64_pmap_leaf_descriptor'
need kmod/xnubsd/xnubsd_arm64_pmap.c 'xnubsd_physmem_contains(inventory, next_table_pa'
need kmod/xnubsd/xnubsd_arm64_pmap.c 'level < layout.start_level'
need kmod/xnubsd/xnubsd_arm64_pmap.c 'shareability != XNUBSD_PMAP_SH_INNER'
need kmod/xnubsd/xnubsd_arm64_pmap.c 'PTE_PXN'
need kmod/xnubsd/xnubsd_arm64_pt.c 'xnubsd_arm64_pt_create'
need kmod/xnubsd/xnubsd_arm64_pt.c 'xnubsd_arm64_pt_map_page'
need kmod/xnubsd/xnubsd_arm64_pt.c 'xnubsd_arm64_pt_map_block'
need kmod/xnubsd/xnubsd_arm64_pt.c 'pt_split_block'
need kmod/xnubsd/xnubsd_arm64_pt.c 'xnubsd_arm64_pt_split_block'
need kmod/xnubsd/xnubsd_arm64_pt.c 'pt_coalesce_block'
need kmod/xnubsd/xnubsd_arm64_pt.c 'xnubsd_arm64_pt_coalesce_block'
need kmod/xnubsd/xnubsd_arm64_pt.c 'pt_prepare_range'
need kmod/xnubsd/xnubsd_arm64_pt.c 'xnubsd_arm64_pt_unmap_range'
need kmod/xnubsd/xnubsd_arm64_pt.c 'xnubsd_arm64_pt_protect_range'
need kmod/xnubsd/xnubsd_arm64_pt.c 'pt_mapping_va_in_range'
need kmod/xnubsd/xnubsd_arm64_pt.c 'table[i] != expected'
need kmod/xnubsd/xnubsd_arm64_pt.c 'child_page = children[slot_index]'
need kmod/xnubsd/xnubsd_arm64_pt.c 'child_level = old->level + 1'
need kmod/xnubsd/xnubsd_arm64_pt.c 'new_mappings[count - 1]->next = old->next'
need kmod/xnubsd/xnubsd_arm64_pt.c 'UINT64_MAX - ((UINT64_C(1) << pt->layout.page_shift) - 1)'
need kmod/xnubsd/xnubsd_arm64_pt.c 'xnubsd_arm64_pt_unmap_block'
need kmod/xnubsd/xnubsd_arm64_pt.c 'xnubsd_arm64_pt_protect_block'
need kmod/xnubsd/xnubsd_arm64_pt.c 'mapping->length_bytes = mapping_size'
need kmod/xnubsd/xnubsd_arm64_pt.c 'target_level < pt->layout.start_level'
need include/xnubsd_physmem.h 'xnubsd_arm64_pt_map_block'
need include/xnubsd_physmem.h 'xnubsd_arm64_pt_split_block'
need include/xnubsd_physmem.h 'xnubsd_arm64_pt_coalesce_block'
need include/xnubsd_physmem.h 'xnubsd_arm64_pt_unmap_range'
need include/xnubsd_physmem.h 'xnubsd_arm64_pt_protect_range'
need kmod/xnubsd/xnubsd_arm64_pt.c 'xnubsd_arm64_pt_unmap_page'
need kmod/xnubsd/xnubsd_arm64_pt.c 'xnubsd_arm64_pt_protect_page'
need kmod/xnubsd/xnubsd_arm64_pt.c 'pt_release_unreachable_page'
need kmod/xnubsd/xnubsd_arm64_pt.c 'pt_table_is_empty'
need kmod/xnubsd/xnubsd_arm64_pt.c 'pt_find_page(pt, child_pa, NULL)'
need kmod/xnubsd/xnubsd_arm64_pt.c 'xnubsd_arm64_pt_destroy'
need kmod/xnubsd/xnubsd_arm64_pt.c 'PHYS_IN_DMAP'
need kmod/xnubsd/xnubsd_arm64_pt.c 'PHYS_TO_DMAP'
need kmod/xnubsd/xnubsd_arm64_pt.c 'PMAP_HAS_DMAP'
need kmod/xnubsd/xnubsd_arm64_pt.c 'pt_va_canonical'
need kmod/xnubsd/xnubsd_arm64_pt.c 'goto rollback'
need kmod/xnubsd/xnubsd_arm64_pt.c 'xnubsd_physmem_pt_page_free'
need kmod/xnubsd/xnubsd_arm64_pt.c 'existing->physical_address >= output_pa +'
need kmod/xnubsd/xnubsd_arm64_pt.c 'existing->memory_attribute != memory_attribute'
need kmod/xnubsd/Makefile 'xnubsd_arm64_pt.c'
need include/xnubsd_physmem.h 'struct xnubsd_arm64_pt;'
need include/xnubsd_physmem.h 'xnubsd_arm64_pt_root_pa'
need kmod/xnubsd/xnubsd_physmem.c 'page_table_pages_allocated == UINT64_MAX'
need kmod/xnubsd/xnubsd_physmem.c 'allocation_granules[first + j] != granule'
need kmod/xnubsd/xnubsd_physmem.c 'return (EBUSY)'
need include/xnubsd_physmem.h 'int xnubsd_physmem_destroy'
need kmod/xnubsd/xnubsd_arm64_pmap.c 'PTE_UXNTABLE'
need kmod/xnubsd/xnubsd_arm64_pmap.c 'XNUBSD_PMAP_PROT_WRITE'
need kmod/xnubsd/xnubsd_arm64_pmap.c 'XNUBSD_PMAP_ATTR_DEVICE_nGnRnE'
need kmod/xnubsd/Makefile 'xnubsd_arm64_pmap.c'
need include/xnubsd_physmem.h 'XNUBSD_ARM64_MAIR_VALUE'
need kmod/xnubsd/xnubsd_physmem.c 'inventory->arena_reference_held || inventory->ranges != NULL'
need kmod/xnubsd/xnubsd_physmem.c 'memory_ops->acquire(arena)'
need kmod/xnubsd/xnubsd_physmem.c 'xnubsd_physmem_extent_valid'
need kmod/xnubsd/xnubsd_physmem.c 'Allocator extents must be disjoint'
need kmod/xnubsd/xnubsd_physmem.c 'xnubsd_physmem_contains'
need kmod/xnubsd/xnubsd_physmem.c 'XNUBSD_ARM64_GRANULE_16K'
need kmod/xnubsd/xnubsd_physmem.c 'geometry->pa_bits > 48'
need kmod/xnubsd/xnubsd_physmem.c 'xnubsd_arm64_pmap_layout_compute'
need kmod/xnubsd/Makefile 'xnubsd_physmem.c'
need include/xnubsd_physmem.h 'struct xnubsd_physmem_range'
need include/xnubsd_physmem.h 'top_level_index_bits'
need docs/xnubsd-physmem-pmap-bootstrap.md 'It does **not** allocate the arena'
need docs/implementation-status.md 'XNU physical-memory inventory'
need kmod/xnubsd_fki/xnubsd_fki.c 'xnubsd_fki_acquire'
need kmod/xnubsd_fki/xnubsd_fki.c 'arc4random_buf'
need kmod/xnubsd_fki/xnubsd_fki.c 'xnubsd_pauth_domain_component_init'
need kmod/xnubsd_fki/xnubsd_memory.c 'vm_page_alloc_noobj_contig'
need kmod/xnubsd_fki/xnubsd_memory.c 'VM_ALLOC_NOWAIT'
need kmod/xnubsd_fki/xnubsd_memory.c 'vm_page_unwire'
need kmod/xnubsd_fki/xnubsd_memory.c 'memory_free_runs'
need kmod/xnubsd_fki/xnubsd_memory.c 'xnubsd_memory_fki_region_alloc'
need kmod/xnubsd_fki/xnubsd_memory.c 'XNUBSD_MEMORY_FKI_ALLOC_CONTIG'
need kmod/xnubsd_fki/xnubsd_fki.c 'fki_memory_dispatch'
need kmod/xnubsd_fki/xnubsd_fki.c 'xnubsd_fki_memory_ops'
need kmod/xnubsd_fki/xnubsd_fki.c 'xnubsd_memory_kern.h'
need include/xnubsd_fki_kern.h 'struct xnubsd_fki_memory_ops'
need include/xnubsd_fki_kern.h 'xnubsd_fki_acquire()'
need include/xnubsd_fki_kern.h '(*acquire)'
need include/xnubsd_fki_kern.h '(*drop)'
need kmod/xnubsd_fki/xnubsd_fki.c '.acquire = xnubsd_memory_acquire'
need kmod/xnubsd_fki/xnubsd_fki.c '.drop = xnubsd_memory_drop'
need kmod/xnubsd_fki/xnubsd_memory.c 'XNUBSD_MEMORY_STATE_RESERVED'
need kmod/xnubsd_fki/xnubsd_fki.c 'xnubsd_memory_component_init'
need kmod/xnubsd_fki/xnubsd_fki.c 'xnubsd_memory_component_busy'
need kmod/xnubsd_fki/xnubsd_caps.c 'PAGE_SIZE == 16384'
need kmod/xnubsd_fki/xnubsd_pauth.c 'PAC status unknown'
need kmod/xnubsd_fki/xnubsd_pauth_domain.c 'explicit_bzero'
need kmod/xnubsd_fki/xnubsd_pauth_domain.c 'APIA, APIB, APDA, APDB, APGA'
need include/xnubsd_fki.h 'XNUBSD_FKI_ABI_MINOR 3u'
need docs/fki-v0.3.md 'host_page_size'
need include/xnubsd_memory_fki.h 'XNUBSD_MEMORY_FKI_ALLOC_REGION'
need include/xnubsd_memory_fki.h 'XNUBSD_MEMORY_FKI_ALLOC_CONTIG'
need include/xnubsd_memory_fki.h 'xnubsd_memory_fki_map_request'
need include/xnubsd_memory_fki.h 'WRITE|EXECUTE'
need docs/xnubsd-memory-fki-contract.md "FreeBSD's active"
need docs/xnubsd-memory-fki-contract.md 'Unmap must remove the translation'
need docs/xnubsd-memory-fki-contract.md 'No memory mapping capability is advertised'
need docs/implementation-status.md 'Memory FKI contract'


# TLBI operand encoders are pure and do not execute host-sensitive instructions.
need kmod/xnubsd/xnubsd_arm64_tlbi.c 'xnubsd_arm64_tlbi_vae1is_operand'
need kmod/xnubsd/xnubsd_arm64_tlbi.c 'xnubsd_arm64_tlbi_aside1is_operand'
need kmod/xnubsd/xnubsd_arm64_tlbi.c 'XNUBSD_ARM64_TLBI_VA_SHIFT'
need kmod/xnubsd/xnubsd_arm64_tlbi.c 'geometry->translation_granule_size - 1'
need kmod/xnubsd/xnubsd_arm64_tlbi.c 'geometry->asid_bits > 16'
need kmod/xnubsd/xnubsd_arm64_tlbi.c 'tlbi_va_is_canonical'
need kmod/xnubsd/xnubsd_arm64_tlbi.c 'value = ((uint64_t)asid << XNUBSD_ARM64_TLBI_ASID_SHIFT)'
need kmod/xnubsd/xnubsd_arm64_tlbi.c 'no inline assembly'
need include/xnubsd_arm64_tlbi.h 'XNUBSD_ARM64_TLBI_ASID_SHIFT'
need include/xnubsd_arm64_tlbi.h 'xnubsd_arm64_tlbi_vae1is_operand'
need include/xnubsd_arm64_tlbi.h 'xnubsd_arm64_tlbi_aside1is_operand'
need kmod/xnubsd/Makefile 'xnubsd_arm64_tlbi.c'

# Translation maintenance is a design contract, not an activated implementation.
need docs/arm64-translation-maintenance.md 'Break-before-make'
need docs/arm64-translation-maintenance.md 'SMP shootdown protocol'
need docs/arm64-translation-maintenance.md 'ASID allocation and rollover'
need docs/arm64-translation-maintenance.md 'Timeout is not success'
need docs/arm64-translation-maintenance.md 'must remain inactive'
need docs/implementation-status.md 'live BBM transaction'
need docs/validation-matrix.md 'ARM64 BBM, shootdown, and ASID design'

# The build must expose only the two intended KLDs.
need kmod/Makefile 'SUBDIR+=	xnubsd_fki'
if grep -Eq 'SUBDIR.*xnubsd_(caps|pauth|pauth_domain)' "$root/kmod/Makefile"; then
	fail "obsolete standalone component KLD remains in build list"
else
  status=$?
  [ "$status" -eq 1 ] || fail "unable to check module build list"
fi

# The host-page size must not be frozen at 4 KiB in ABI headers.
for header in "$root"/include/*.h; do
  if grep -Eq 'XNUBSD_(FKI|MEMORY)_PAGE_SIZE[[:space:]]+4096' "$header"; then
    fail "fixed 4 KiB page-size ABI constant found in $header"
  else
    status=$?
    [ "$status" -eq 1 ] || fail "unable to check ABI header $header"
  fi
done

# Ensure no non-arm64 architecture target is introduced.
# Check regular files individually; recursive grep differs across hosts.
# Distinguish no match (1) from a read/tool failure, which must fail closed.
if ! find "$root/kmod" "$root/include" -type f -exec sh -c '
  for source do
    if grep -nE "(^|[^[:alnum:]_])amd64([^[:alnum:]_]|$)" "$source"; then
      exit 1
    else
      status=$?
      [ "$status" -eq 1 ] || exit "$status"
    fi
  done
' sh {} +; then
  fail "non-arm64 target reference or source read failure"
fi

echo "XNUBSD source-contract checks: PASS"
