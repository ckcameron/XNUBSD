/*
 * Construction of an inactive ARM64 stage-1 translation-table hierarchy.
 *
 * Table memory is owned by the XNUBSD FKI arena. This code accesses it via
 * FreeBSD's pre-existing ARM64 direct map; it never installs a FreeBSD KVA
 * as an XNU virtual mapping. It refuses table pages that are not wholly
 * represented in the direct map. There is deliberately no fallback to
 * pmap_kenter(), pmap_mapdev(), or an unmanaged-PA guess.
 *
 * The resulting tables are never activated here. No TTBR/TCR/MAIR/SCTLR
 * writes, cache maintenance, barriers, TLB invalidations, ASID management,
 * or CPU-state transitions are performed by this component.
 */
#include <sys/param.h>
#include <sys/errno.h>
#include <sys/kernel.h>
#include <sys/libkern.h>
#include <sys/malloc.h>
#include <sys/systm.h>

#include <machine/pmap.h>
#include <machine/vmparam.h>

#include <xnubsd_physmem.h>

#ifndef PMAP_HAS_DMAP
#error "XNUBSD page-table construction requires the ARM64 direct map"
#endif

MALLOC_DEFINE(M_XNUBSD_PMAP, "xnubsd_pmap",
    "XNUBSD ARM64 translation-table metadata");

struct xnubsd_arm64_pt_page {
	struct xnubsd_arm64_pt_page *next;
	uint64_t physical_address;
};

struct xnubsd_arm64_pt_mapping {
	struct xnubsd_arm64_pt_mapping *next;
	uint64_t virtual_address;
	uint64_t physical_address;
	uint32_t protection;
	uint32_t memory_attribute;
	uint32_t shareability;
	uint32_t level;
	uint64_t length_bytes;
};

/* Caller serialization covers the page list, mapping records and inactive
 * descriptors together. Mapping metadata must match every installed leaf
 * for alias checks; there is no hardware-walker synchronization here. */
struct xnubsd_arm64_pt {
	struct xnubsd_physmem *inventory;
	struct xnubsd_arm64_pmap_geometry geometry;
	struct xnubsd_arm64_pmap_layout layout;
	struct xnubsd_arm64_pt_page *pages;
	struct xnubsd_arm64_pt_mapping *mappings;
	uint64_t root_pa;
};

static uint64_t
pt_output_mask(const struct xnubsd_arm64_pmap_geometry *geometry)
{
	uint64_t pa_mask, page_mask;

	pa_mask = (UINT64_C(1) << geometry->pa_bits) - 1;
	page_mask = (UINT64_C(1) <<
	    (geometry->translation_granule_size == XNUBSD_ARM64_GRANULE_4K ?
	    12 : 14)) - 1;
	return (pa_mask & ~page_mask);
}

/*
 * Direct-map validation covers the full ownership unit (max(host page,
 * translation granule)) at host-page intervals. A physical range lying
 * between dmap_phys_base and dmap_phys_max is not necessarily mapped: the
 * ARM64 direct map can contain holes.
 */
static void *
pt_table_address(struct xnubsd_physmem *inventory, uint32_t granule,
    uint64_t pa)
{
	uint64_t offset, mapping_bytes;

	mapping_bytes = MAX((uint64_t)inventory->host_page_size,
	    (uint64_t)granule);
	if (pa % granule != 0 || pa > UINT64_MAX - mapping_bytes)
		return (NULL);
	for (offset = 0; offset < mapping_bytes;
	    offset += inventory->host_page_size) {
		if (!PHYS_IN_DMAP(pa + offset))
			return (NULL);
	}
	if (!PHYS_IN_DMAP(pa + mapping_bytes - 1))
		return (NULL);
	return (PHYS_TO_DMAP(pa));
}

static int
pt_page_allocate(struct xnubsd_arm64_pt *pt,
    struct xnubsd_arm64_pt_page **record, uint64_t *pa, void **address)
{
	struct xnubsd_arm64_pt_page *page;
	int error;

	*record = NULL;
	*pa = 0;
	*address = NULL;
	page = malloc(sizeof(*page), M_XNUBSD_PMAP, M_WAITOK | M_ZERO);
	error = xnubsd_physmem_pt_page_alloc(pt->inventory,
	    pt->geometry.translation_granule_size, pa);
	if (error != 0) {
		free(page, M_XNUBSD_PMAP);
		return (error);
	}
	*address = pt_table_address(pt->inventory,
	    pt->geometry.translation_granule_size, *pa);
	if (*address == NULL) {
		error = xnubsd_physmem_pt_page_free(pt->inventory,
		    pt->geometry.translation_granule_size, *pa);
		if (error != 0) {
			/*
			 * Keep ownership metadata if the allocator refuses the
			 * rollback. The caller can retry destroy after resolving
			 * the direct-map or allocator failure.
			 */
			page->physical_address = *pa;
			page->next = pt->pages;
			pt->pages = page;
			*record = page;
			return (ENXIO);
		}
		free(page, M_XNUBSD_PMAP);
		*pa = 0;
		return (ENXIO);
	}
	bzero(*address, MAX((size_t)pt->inventory->host_page_size,
	    (size_t)pt->geometry.translation_granule_size));
	page->physical_address = *pa;
	*record = page;
	return (0);
}

static int
pt_page_release(struct xnubsd_arm64_pt *pt,
    struct xnubsd_arm64_pt_page *page)
{
	void *address;
	int error;

	address = pt_table_address(pt->inventory,
	    pt->geometry.translation_granule_size, page->physical_address);
	if (address == NULL)
		return (ENXIO);
	explicit_bzero(address, MAX((size_t)pt->inventory->host_page_size,
	    (size_t)pt->geometry.translation_granule_size));
	error = xnubsd_physmem_pt_page_free(pt->inventory,
	    pt->geometry.translation_granule_size, page->physical_address);
	if (error != 0)
		return (error);
	free(page, M_XNUBSD_PMAP);
	return (0);
}

static bool
pt_va_canonical(const struct xnubsd_arm64_pmap_geometry *geometry,
    uint64_t va)
{
	uint64_t low_mask, sign;

	low_mask = (UINT64_C(1) << geometry->va_bits) - 1;
	sign = UINT64_C(1) << (geometry->va_bits - 1);
	if ((va & sign) == 0)
		return ((va & ~low_mask) == 0);
	return ((va & ~low_mask) == ~low_mask);
}

static uint32_t
pt_index(const struct xnubsd_arm64_pt *pt, uint64_t va, uint32_t level)
{
	uint32_t bits, shift;
	uint64_t mask;

	bits = level == pt->layout.start_level ?
	    pt->layout.top_level_index_bits : pt->layout.index_bits;
	shift = pt->layout.page_shift +
	    (3 - level) * pt->layout.index_bits;
	mask = (UINT64_C(1) << bits) - 1;
	return ((uint32_t)((va >> shift) & mask));
}

int
xnubsd_arm64_pt_create(struct xnubsd_physmem *inventory,
    const struct xnubsd_arm64_pmap_geometry *geometry,
    struct xnubsd_arm64_pt **result)
{
	struct xnubsd_arm64_pt *pt;
	struct xnubsd_arm64_pt_page *root;
	void *address;
	uint64_t pa;
	int error;

	if (result == NULL)
		return (EINVAL);
	*result = NULL;
	error = xnubsd_arm64_pmap_geometry_validate(inventory, geometry);
	if (error != 0)
		return (error);
	pt = malloc(sizeof(*pt), M_XNUBSD_PMAP, M_WAITOK | M_ZERO);
	pt->inventory = inventory;
	pt->geometry = *geometry;
	error = xnubsd_arm64_pmap_layout_compute(inventory, geometry,
	    &pt->layout);
	if (error != 0)
		goto fail;
	error = pt_page_allocate(pt, &root, &pa, &address);
	if (error != 0)
		goto fail;
	pt->root_pa = pa;
	pt->pages = root;
	*result = pt;
	return (0);

fail:
	if (pt->pages != NULL) {
		/* A failed rollback left backing owned by this partial object. */
		*result = pt;
		return (error);
	}
	free(pt, M_XNUBSD_PMAP);
	return (error);
}


static struct xnubsd_arm64_pt_page *
pt_find_page(struct xnubsd_arm64_pt *pt, uint64_t pa,
    struct xnubsd_arm64_pt_page ***linkp)
{
	struct xnubsd_arm64_pt_page **link, *page;

	for (link = &pt->pages; (page = *link) != NULL; link = &page->next) {
		if (page->physical_address == pa) {
			if (linkp != NULL)
				*linkp = link;
			return (page);
		}
	}
	return (NULL);
}

/*
 * Resolve a leaf slot only through table pages owned by this hierarchy.
 * Merely being somewhere in the reserved arena is insufficient: a corrupted
 * descriptor must not redirect the walker into unrelated arena contents.
 */
static int
pt_mapping_slot(struct xnubsd_arm64_pt *pt, uint64_t va, uint32_t target_level,
    uint64_t **leaf,
    uint64_t *parent_slots[3],
    struct xnubsd_arm64_pt_page *children[3])
{
	struct xnubsd_arm64_pt_page *page;
	uint64_t child_pa, *table, *slot;
	uint32_t level, index;

	if (target_level < pt->layout.start_level || target_level > 3 ||
	    !pt_va_canonical(&pt->geometry, va) ||
	    (va & ((UINT64_C(1) << pt->layout.page_shift) - 1)) != 0)
		return (EINVAL);
	table = pt_table_address(pt->inventory,
	    pt->geometry.translation_granule_size, pt->root_pa);
	if (table == NULL)
		return (ENXIO);
	for (level = pt->layout.start_level; level < target_level; level++) {
		index = pt_index(pt, va, level);
		slot = &table[index];
		parent_slots[level - pt->layout.start_level] = &table[index];
		if ((*slot & 3) != 3)
			return ((*slot & 1) == 0 ? ENOENT : EFAULT);
		child_pa = *slot & pt_output_mask(&pt->geometry);
		page = pt_find_page(pt, child_pa, NULL);
		if (page == NULL)
			return (EFAULT);
		table = pt_table_address(pt->inventory,
		    pt->geometry.translation_granule_size, child_pa);
		if (table == NULL)
			return (ENXIO);
		children[level - pt->layout.start_level] = page;
	}
	index = pt_index(pt, va, target_level);
	*leaf = &table[index];
	if (((**leaf) & 1) == 0)
		return (ENOENT);
	if (target_level < 3 && ((**leaf) & 2) != 0)
		return (EFAULT);
	return (0);
}

static bool
pt_table_is_empty(struct xnubsd_arm64_pt *pt, uint64_t pa)
{
	uint64_t *table;
	uint32_t i;

	table = pt_table_address(pt->inventory,
	    pt->geometry.translation_granule_size, pa);
	if (table == NULL)
		return (false);
	for (i = 0; i < pt->layout.entries_per_table; i++) {
		if ((table[i] & 1) != 0)
			return (false);
	}
	return (true);
}

static int
pt_release_unreachable_page(struct xnubsd_arm64_pt *pt,
    struct xnubsd_arm64_pt_page *page)
{
	struct xnubsd_arm64_pt_page **link;
	int error;

	if (pt_find_page(pt, page->physical_address, &link) != page)
		return (EFAULT);
	*link = page->next;
	error = pt_page_release(pt, page);
	if (error != 0) {
		page->next = pt->pages;
		pt->pages = page;
	}
	return (error);
}

int
xnubsd_arm64_pt_map_page(struct xnubsd_arm64_pt *pt, uint64_t va,
    uint64_t output_pa, uint32_t protection, uint32_t memory_attribute,
    uint32_t shareability)
{
	struct xnubsd_arm64_pt_page *new_pages[3];
	struct xnubsd_arm64_pt_mapping *mapping, *existing;
	uint64_t leaf_descriptor, descriptor, child_pa, *table, *slot;
	uint64_t *new_slots[3];
	void *child_address;
	uint32_t indices[3], level, count, i;
	int error;

	if (pt == NULL || !pt_va_canonical(&pt->geometry, va) ||
	    va > UINT64_MAX - ((UINT64_C(1) << pt->layout.page_shift) - 1) ||
	    !pt_va_canonical(&pt->geometry, va +
	    (UINT64_C(1) << pt->layout.page_shift) - 1) ||
	    (va & ((UINT64_C(1) << pt->layout.page_shift) - 1)) != 0)
		return (EINVAL);
	error = xnubsd_arm64_pmap_leaf_descriptor(pt->inventory,
	    &pt->geometry, 3, output_pa, protection, memory_attribute,
	    shareability, &leaf_descriptor);
	if (error != 0)
		return (error);
	mapping = malloc(sizeof(*mapping), M_XNUBSD_PMAP, M_WAITOK | M_ZERO);
	for (existing = pt->mappings; existing != NULL;
	    existing = existing->next) {
		if (existing->virtual_address == va) {
			free(mapping, M_XNUBSD_PMAP);
			return (EEXIST);
		}
		if (output_pa >= existing->physical_address + existing->length_bytes ||
		    existing->physical_address >= output_pa +
		    (UINT64_C(1) << pt->layout.page_shift))
			continue;
		if (((protection & XNUBSD_PMAP_PROT_EXEC) != 0 &&
		    (existing->protection & XNUBSD_PMAP_PROT_WRITE) != 0) ||
		    ((protection & XNUBSD_PMAP_PROT_WRITE) != 0 &&
		    (existing->protection & XNUBSD_PMAP_PROT_EXEC) != 0)) {
			free(mapping, M_XNUBSD_PMAP);
			return (EACCES);
		}
		if (existing->memory_attribute != memory_attribute ||
		    existing->shareability != shareability) {
			free(mapping, M_XNUBSD_PMAP);
			return (EINVAL);
		}
	}
	mapping->virtual_address = va;
	mapping->physical_address = output_pa;
	mapping->protection = protection;
	mapping->memory_attribute = memory_attribute;
	mapping->shareability = shareability;
	mapping->level = 3;
	mapping->length_bytes = UINT64_C(1) << pt->layout.page_shift;

	bzero(new_pages, sizeof(new_pages));
	bzero(new_slots, sizeof(new_slots));
	count = 0;
	table = pt_table_address(pt->inventory,
	    pt->geometry.translation_granule_size, pt->root_pa);
	if (table == NULL) {
		free(mapping, M_XNUBSD_PMAP);
		return (ENXIO);
	}

	for (level = pt->layout.start_level; level < 3; level++) {
		indices[level - pt->layout.start_level] =
		    pt_index(pt, va, level);
		slot = &table[indices[level - pt->layout.start_level]];
		if ((*slot & 1) == 0) {
			struct xnubsd_arm64_pt_page *page;

			error = pt_page_allocate(pt, &page, &child_pa,
			    &child_address);
			if (error != 0)
				goto rollback;
			error = xnubsd_arm64_pmap_table_descriptor(
			    pt->inventory, &pt->geometry, level, child_pa,
			    &descriptor);
			if (error != 0) {
				if (pt_page_release(pt, page) != 0) {
					page->next = pt->pages;
					pt->pages = page;
				}
				goto rollback;
			}
			*slot = descriptor;
			new_pages[count] = page;
			new_slots[count] = slot;
			count++;
			table = child_address;
		} else {
			if ((*slot & 3) != 3) {
				error = EEXIST;
				goto rollback;
			}
			child_pa = *slot & pt_output_mask(&pt->geometry);
			if (pt_find_page(pt, child_pa, NULL) == NULL ||
			    !xnubsd_physmem_contains(pt->inventory, child_pa,
			    pt->geometry.translation_granule_size)) {
				error = EFAULT;
				goto rollback;
			}
			table = pt_table_address(pt->inventory,
			    pt->geometry.translation_granule_size, child_pa);
			if (table == NULL) {
				error = ENXIO;
				goto rollback;
			}
		}
	}

	i = pt_index(pt, va, 3);
	if ((table[i] & 1) != 0) {
		error = EEXIST;
		goto rollback;
	}
	table[i] = leaf_descriptor;
	while (count != 0) {
		struct xnubsd_arm64_pt_page *page;

		page = new_pages[--count];
		page->next = pt->pages;
		pt->pages = page;
	}
	mapping->next = pt->mappings;
	pt->mappings = mapping;
	return (0);

rollback:
	while (count != 0) {
		struct xnubsd_arm64_pt_page *page;

		count--;
		slot = new_slots[count];
		*slot = 0;
		page = new_pages[count];
		if (pt_page_release(pt, page) != 0) {
			page->next = pt->pages;
			pt->pages = page;
		}
	}
	free(mapping, M_XNUBSD_PMAP);
	return (error);
}
int
xnubsd_arm64_pt_map_block(struct xnubsd_arm64_pt *pt, uint64_t va,
    uint64_t output_pa, uint32_t target_level, uint32_t protection,
    uint32_t memory_attribute, uint32_t shareability)
{
	struct xnubsd_arm64_pt_page *new_pages[3];
	struct xnubsd_arm64_pt_mapping *mapping, *existing;
	uint64_t leaf_descriptor, descriptor, child_pa, *table, *slot;
	uint64_t *new_slots[3];
	void *child_address;
	uint32_t indices[3], level, count, i, shift;
	uint64_t mapping_size;
	int error;

	if (pt == NULL || (target_level != 1 && target_level != 2) ||
	    target_level < pt->layout.start_level)
		return (EINVAL);
	shift = pt->layout.page_shift +
	    (3 - target_level) * pt->layout.index_bits;
	mapping_size = UINT64_C(1) << shift;
	if (!pt_va_canonical(&pt->geometry, va) ||
	    va > UINT64_MAX - (mapping_size - 1) ||
	    !pt_va_canonical(&pt->geometry, va + mapping_size - 1) ||
	    (va & (mapping_size - 1)) != 0 ||
	    (output_pa & (mapping_size - 1)) != 0)
		return (EINVAL);
	error = xnubsd_arm64_pmap_leaf_descriptor(pt->inventory,
	    &pt->geometry, target_level, output_pa, protection, memory_attribute,
	    shareability, &leaf_descriptor);
	if (error != 0)
		return (error);
	mapping = malloc(sizeof(*mapping), M_XNUBSD_PMAP, M_WAITOK | M_ZERO);
	for (existing = pt->mappings; existing != NULL;
	    existing = existing->next) {
		if (existing->virtual_address == va) {
			free(mapping, M_XNUBSD_PMAP);
			return (EEXIST);
		}
		if (output_pa >= existing->physical_address + existing->length_bytes ||
		    existing->physical_address >= output_pa + mapping_size)
			continue;
		if (((protection & XNUBSD_PMAP_PROT_EXEC) != 0 &&
		    (existing->protection & XNUBSD_PMAP_PROT_WRITE) != 0) ||
		    ((protection & XNUBSD_PMAP_PROT_WRITE) != 0 &&
		    (existing->protection & XNUBSD_PMAP_PROT_EXEC) != 0)) {
			free(mapping, M_XNUBSD_PMAP);
			return (EACCES);
		}
		if (existing->memory_attribute != memory_attribute ||
		    existing->shareability != shareability) {
			free(mapping, M_XNUBSD_PMAP);
			return (EINVAL);
		}
	}
	mapping->virtual_address = va;
	mapping->physical_address = output_pa;
	mapping->protection = protection;
	mapping->memory_attribute = memory_attribute;
	mapping->shareability = shareability;
	mapping->level = target_level;
	mapping->length_bytes = mapping_size;

	bzero(new_pages, sizeof(new_pages));
	bzero(new_slots, sizeof(new_slots));
	count = 0;
	table = pt_table_address(pt->inventory,
	    pt->geometry.translation_granule_size, pt->root_pa);
	if (table == NULL) {
		free(mapping, M_XNUBSD_PMAP);
		return (ENXIO);
	}

	for (level = pt->layout.start_level; level < target_level; level++) {
		indices[level - pt->layout.start_level] =
		    pt_index(pt, va, level);
		slot = &table[indices[level - pt->layout.start_level]];
		if ((*slot & 1) == 0) {
			struct xnubsd_arm64_pt_page *page;

			error = pt_page_allocate(pt, &page, &child_pa,
			    &child_address);
			if (error != 0)
				goto rollback;
			error = xnubsd_arm64_pmap_table_descriptor(
			    pt->inventory, &pt->geometry, level, child_pa,
			    &descriptor);
			if (error != 0) {
				if (pt_page_release(pt, page) != 0) {
					page->next = pt->pages;
					pt->pages = page;
				}
				goto rollback;
			}
			*slot = descriptor;
			new_pages[count] = page;
			new_slots[count] = slot;
			count++;
			table = child_address;
		} else {
			if ((*slot & 3) != 3) {
				error = EEXIST;
				goto rollback;
			}
			child_pa = *slot & pt_output_mask(&pt->geometry);
			if (pt_find_page(pt, child_pa, NULL) == NULL ||
			    !xnubsd_physmem_contains(pt->inventory, child_pa,
			    pt->geometry.translation_granule_size)) {
				error = EFAULT;
				goto rollback;
			}
			table = pt_table_address(pt->inventory,
			    pt->geometry.translation_granule_size, child_pa);
			if (table == NULL) {
				error = ENXIO;
				goto rollback;
			}
		}
	}

	i = pt_index(pt, va, target_level);
	if ((table[i] & 1) != 0) {
		error = EEXIST;
		goto rollback;
	}
	table[i] = leaf_descriptor;
	while (count != 0) {
		struct xnubsd_arm64_pt_page *page;

		page = new_pages[--count];
		page->next = pt->pages;
		pt->pages = page;
	}
	mapping->next = pt->mappings;
	pt->mappings = mapping;
	return (0);

rollback:
	while (count != 0) {
		struct xnubsd_arm64_pt_page *page;

		count--;
		slot = new_slots[count];
		*slot = 0;
		page = new_pages[count];
		if (pt_page_release(pt, page) != 0) {
			page->next = pt->pages;
			pt->pages = page;
		}
	}
	free(mapping, M_XNUBSD_PMAP);
	return (error);
}


/*
 * Mapping records are indexed by exact base VA. Blocks are naturally
 * aligned; a page/range operation must split a containing block first.
 */
static struct xnubsd_arm64_pt_mapping *
pt_find_mapping(struct xnubsd_arm64_pt *pt, uint64_t va,
    struct xnubsd_arm64_pt_mapping ***linkp)
{
	struct xnubsd_arm64_pt_mapping **link, *mapping;

	for (link = &pt->mappings; (mapping = *link) != NULL;
	    link = &mapping->next) {
		if (mapping->virtual_address == va) {
			if (linkp != NULL)
				*linkp = link;
			return (mapping);
		}
	}
	return (NULL);
}

/*
 * Split one inactive L1/L2 block descriptor into a complete child table.
 * Every child descriptor and metadata node is prepared before the parent
 * descriptor is replaced. This transaction is valid only while the
 * hierarchy has never been installed in a translation register.
 */
static int
pt_split_block(struct xnubsd_arm64_pt *pt, uint64_t va)
{
	struct xnubsd_arm64_pt_mapping **old_link, *old, *mapping;
	struct xnubsd_arm64_pt_mapping **new_mappings;
	struct xnubsd_arm64_pt_page *page, *children[3];
	uint64_t *parent_slots[3], *leaf, *table;
	void *table_address;
	uint64_t child_size, child_pa, descriptor;
	uint32_t child_level, count, i;
	int error;

	old = pt_find_mapping(pt, va, &old_link);
	if (old == NULL || old->level >= 3)
		return (ENOENT);
	child_level = old->level + 1;
	count = pt->layout.entries_per_table;
	if (count == 0 || old->length_bytes % count != 0)
		return (EINVAL);
	child_size = old->length_bytes / count;
	bzero(parent_slots, sizeof(parent_slots));
	bzero(children, sizeof(children));
	error = pt_mapping_slot(pt, va, old->level, &leaf, parent_slots,
	    children);
	if (error != 0)
		return (error);

	new_mappings = mallocarray(count, sizeof(*new_mappings),
	    M_XNUBSD_PMAP, M_WAITOK | M_ZERO);
	if (new_mappings == NULL)
		return (ENOMEM);
	for (i = 0; i < count; i++) {
		new_mappings[i] = malloc(sizeof(*mapping), M_XNUBSD_PMAP,
		    M_WAITOK | M_ZERO);
		if (new_mappings[i] == NULL) {
			error = ENOMEM;
			goto fail_metadata;
		}
	}
	error = pt_page_allocate(pt, &page, &child_pa, &table_address);
	if (error != 0)
		goto fail_metadata;
	table = table_address;
	error = xnubsd_arm64_pmap_table_descriptor(pt->inventory,
	    &pt->geometry, old->level, child_pa, &descriptor);
	if (error != 0)
		goto fail_page;

	for (i = 0; i < count; i++) {
		uint64_t child_va, child_output_pa;

		child_va = old->virtual_address + (uint64_t)i * child_size;
		child_output_pa = old->physical_address +
		    (uint64_t)i * child_size;
		error = xnubsd_arm64_pmap_leaf_descriptor(pt->inventory,
		    &pt->geometry, child_level, child_output_pa,
		    old->protection, old->memory_attribute, old->shareability,
		    &table[i]);
		if (error != 0)
			goto fail_page;
		mapping = new_mappings[i];
		mapping->virtual_address = child_va;
		mapping->physical_address = child_output_pa;
		mapping->protection = old->protection;
		mapping->memory_attribute = old->memory_attribute;
		mapping->shareability = old->shareability;
		mapping->level = child_level;
		mapping->length_bytes = child_size;
		if (i + 1 < count)
			mapping->next = new_mappings[i + 1];
	}
	new_mappings[count - 1]->next = old->next;

	/* Commit contains no allocation or fallible operation. */
	*leaf = descriptor;
	page->next = pt->pages;
	pt->pages = page;
	*old_link = new_mappings[0];
	explicit_bzero(old, sizeof(*old));
	free(old, M_XNUBSD_PMAP);
	free(new_mappings, M_XNUBSD_PMAP);
	return (0);

fail_page:
	if (pt_page_release(pt, page) != 0) {
		page->next = pt->pages;
		pt->pages = page;
	}
fail_metadata:
	for (i = 0; i < count; i++) {
		if (new_mappings[i] != NULL)
			free(new_mappings[i], M_XNUBSD_PMAP);
	}
	free(new_mappings, M_XNUBSD_PMAP);
	return (error);
}

int
xnubsd_arm64_pt_split_block(struct xnubsd_arm64_pt *pt, uint64_t va)
{
	if (pt == NULL)
		return (EINVAL);
	return (pt_split_block(pt, va));
}


/*
 * Coalesce a complete child table back into one block descriptor. This is
 * deliberately strict: every entry must be a leaf at the same level, every
 * mapping record must agree on permissions/attributes, and physical ranges
 * must be contiguous. Partially populated or further-split tables are left
 * untouched.
 */
static int
pt_coalesce_block(struct xnubsd_arm64_pt *pt, uint64_t va)
{
	struct xnubsd_arm64_pt_mapping **mappings, *first, *mapping;
	struct xnubsd_arm64_pt_page *children[3], *child_page;
	uint64_t *parent_slots[3], *leaf, *table, descriptor, expected;
	uint64_t child_size, block_size, physical_base;
	uint32_t child_level, parent_level, slot_index, count, i;
	int error;

	first = pt_find_mapping(pt, va, NULL);
	if (first == NULL || first->level <= pt->layout.start_level ||
	    first->level > 3)
		return (ENOENT);
	child_level = first->level;
	parent_level = child_level - 1;
	count = pt->layout.entries_per_table;
	if (count == 0 || first->length_bytes == 0 ||
	    first->length_bytes > UINT64_MAX / count)
		return (EINVAL);
	child_size = first->length_bytes;
	block_size = child_size * count;
	if (first->virtual_address % block_size != 0 ||
	    first->virtual_address > UINT64_MAX - (block_size - 1))
		return (EINVAL);
	physical_base = first->physical_address;
	if ((physical_base & (block_size - 1)) != 0)
		return (EINVAL);

	mappings = mallocarray(count, sizeof(*mappings),
	    M_XNUBSD_PMAP, M_WAITOK | M_ZERO);
	if (mappings == NULL)
		return (ENOMEM);
	for (i = 0; i < count; i++) {
		uint64_t child_va, child_pa;

		child_va = first->virtual_address + (uint64_t)i * child_size;
		child_pa = physical_base + (uint64_t)i * child_size;
		mapping = pt_find_mapping(pt, child_va, NULL);
		if (mapping == NULL || mapping->level != child_level ||
		    mapping->physical_address != child_pa ||
		    mapping->length_bytes != child_size ||
		    mapping->protection != first->protection ||
		    mapping->memory_attribute != first->memory_attribute ||
		    mapping->shareability != first->shareability) {
			error = EBUSY;
			goto out;
		}
		mappings[i] = mapping;
	}
	bzero(parent_slots, sizeof(parent_slots));
	bzero(children, sizeof(children));
	error = pt_mapping_slot(pt, va, child_level, &leaf, parent_slots,
	    children);
	if (error != 0)
		goto out;
	slot_index = child_level - pt->layout.start_level - 1;
	child_page = children[slot_index];
	if (child_page == NULL) {
		error = EFAULT;
		goto out;
	}
	table = pt_table_address(pt->inventory,
	    pt->geometry.translation_granule_size,
	    child_page->physical_address);
	if (table == NULL) {
		error = ENXIO;
		goto out;
	}
	for (i = 0; i < count; i++) {
		error = xnubsd_arm64_pmap_leaf_descriptor(pt->inventory,
		    &pt->geometry, child_level, mappings[i]->physical_address,
		    mappings[i]->protection, mappings[i]->memory_attribute,
		    mappings[i]->shareability, &expected);
		if (error != 0 || table[i] != expected) {
			error = EFAULT;
			goto out;
		}
	}
	error = xnubsd_arm64_pmap_leaf_descriptor(pt->inventory,
	    &pt->geometry, parent_level, physical_base, first->protection,
	    first->memory_attribute, first->shareability, &descriptor);
	if (error != 0)
		goto out;

	/* Commit: replace the parent table descriptor with the coalesced block.
	 * TODO: retain a replacement parent mapping record; deleting all child
	 * records without it breaks metadata lookup and alias accounting.
	 * Keep this path experimental until the invariant is repaired. */
	*parent_slots[slot_index] = descriptor;
	for (i = 0; i < count; i++) {
		struct xnubsd_arm64_pt_mapping **link;

		for (link = &pt->mappings; *link != NULL;
		    link = &(*link)->next) {
			if (*link == mappings[i]) {
				*link = mappings[i]->next;
				break;
			}
		}
		explicit_bzero(mappings[i], sizeof(*mappings[i]));
		free(mappings[i], M_XNUBSD_PMAP);
	}
	/* The table is now unreachable; retain its record if release fails. */
	(void)pt_release_unreachable_page(pt, child_page);
	error = 0;
out:
	free(mappings, M_XNUBSD_PMAP);
	return (error);
}

int
xnubsd_arm64_pt_coalesce_block(struct xnubsd_arm64_pt *pt, uint64_t va)
{
	if (pt == NULL)
		return (EINVAL);
	return (pt_coalesce_block(pt, va));
}



int
xnubsd_arm64_pt_unmap_page(struct xnubsd_arm64_pt *pt, uint64_t va)
{
	struct xnubsd_arm64_pt_mapping **link, *mapping;
	struct xnubsd_arm64_pt_page *children[3];
	uint64_t *parent_slots[3], *leaf;
	uint32_t level, slot_index;
	int error;

	if (pt == NULL)
		return (EINVAL);
	mapping = pt_find_mapping(pt, va, NULL);
	if (mapping == NULL || mapping->level != 3)
		return (ENOENT);
	bzero(parent_slots, sizeof(parent_slots));
	bzero(children, sizeof(children));
	error = pt_mapping_slot(pt, va, 3, &leaf, parent_slots, children);
	if (error != 0)
		return (error);
	for (link = &pt->mappings; (mapping = *link) != NULL;
	    link = &mapping->next) {
		if (mapping->virtual_address == va)
			break;
	}
	if (mapping == NULL)
		return (EFAULT);
	*leaf = 0;
	*link = mapping->next;
	explicit_bzero(mapping, sizeof(*mapping));
	free(mapping, M_XNUBSD_PMAP);

	/*
	 * The hierarchy is never active, so no hardware walker or TLB can
	 * observe these edits. Remove empty child tables bottom-up. A page
	 * whose backing cannot be released remains owned by pt->pages and is
	 * reclaimed by a later destroy attempt.
	 */
	for (level = 3; level > pt->layout.start_level; level--) {
		slot_index = level - pt->layout.start_level - 1;
		if (!pt_table_is_empty(pt,
		    children[slot_index]->physical_address))
			break;
		*parent_slots[slot_index] = 0;
		(void)pt_release_unreachable_page(pt, children[slot_index]);
	}
	return (0);
}
int
xnubsd_arm64_pt_unmap_block(struct xnubsd_arm64_pt *pt, uint64_t va)
{
	struct xnubsd_arm64_pt_mapping **link, *mapping;
	struct xnubsd_arm64_pt_page *children[3];
	uint64_t *parent_slots[3], *leaf;
	uint32_t mapping_level, level, slot_index;
	int error;

	if (pt == NULL)
		return (EINVAL);
	mapping = NULL;
	for (mapping = pt->mappings; mapping != NULL; mapping = mapping->next) {
		if (mapping->virtual_address == va && mapping->level < 3)
			break;
	}
	if (mapping == NULL)
		return (ENOENT);
	bzero(parent_slots, sizeof(parent_slots));
	bzero(children, sizeof(children));
	error = pt_mapping_slot(pt, va, mapping->level, &leaf, parent_slots, children);
	if (error != 0)
		return (error);
	for (link = &pt->mappings; (mapping = *link) != NULL;
	    link = &mapping->next) {
		if (mapping->virtual_address == va)
			break;
	}
	if (mapping == NULL)
		return (EFAULT);
	mapping_level = mapping->level;
	*leaf = 0;
	*link = mapping->next;
	explicit_bzero(mapping, sizeof(*mapping));
	free(mapping, M_XNUBSD_PMAP);

	/*
	 * The hierarchy is never active, so no hardware walker or TLB can
	 * observe these edits. Remove empty child tables bottom-up. A page
	 * whose backing cannot be released remains owned by pt->pages and is
	 * reclaimed by a later destroy attempt.
	 */
	for (level = mapping_level; level > pt->layout.start_level; level--) {
		slot_index = level - pt->layout.start_level - 1;
		if (!pt_table_is_empty(pt,
		    children[slot_index]->physical_address))
			break;
		*parent_slots[slot_index] = 0;
		(void)pt_release_unreachable_page(pt, children[slot_index]);
	}
	return (0);
}

int
xnubsd_arm64_pt_protect_page(struct xnubsd_arm64_pt *pt, uint64_t va,
    uint32_t protection)
{
	struct xnubsd_arm64_pt_mapping *mapping, *other;
	struct xnubsd_arm64_pt_page *children[3];
	uint64_t *parent_slots[3], *leaf, descriptor;
	int error;

	if (pt == NULL)
		return (EINVAL);
	bzero(parent_slots, sizeof(parent_slots));
	bzero(children, sizeof(children));
	mapping = pt_find_mapping(pt, va, NULL);
	if (mapping == NULL || mapping->level != 3)
		return (ENOENT);
	error = pt_mapping_slot(pt, va, 3, &leaf, parent_slots, children);
	if (error != 0)
		return (error);
	for (mapping = pt->mappings; mapping != NULL; mapping = mapping->next) {
		if (mapping->virtual_address == va)
			break;
	}
	if (mapping == NULL)
		return (EFAULT);
	for (other = pt->mappings; other != NULL; other = other->next) {
		if (other == mapping ||
		    mapping->physical_address >= other->physical_address + other->length_bytes ||
		    other->physical_address >= mapping->physical_address + mapping->length_bytes)
			continue;
		if (((protection & XNUBSD_PMAP_PROT_EXEC) != 0 &&
		    (other->protection & XNUBSD_PMAP_PROT_WRITE) != 0) ||
		    ((protection & XNUBSD_PMAP_PROT_WRITE) != 0 &&
		    (other->protection & XNUBSD_PMAP_PROT_EXEC) != 0))
			return (EACCES);
	}
	error = xnubsd_arm64_pmap_leaf_descriptor(pt->inventory,
	    &pt->geometry, 3, mapping->physical_address, protection,
	    mapping->memory_attribute, mapping->shareability, &descriptor);
	if (error != 0)
		return (error);
	*leaf = descriptor;
	mapping->protection = protection;
	return (0);
}

int
xnubsd_arm64_pt_protect_block(struct xnubsd_arm64_pt *pt, uint64_t va,
    uint32_t protection)
{
	struct xnubsd_arm64_pt_mapping *mapping, *other;
	struct xnubsd_arm64_pt_page *children[3];
	uint64_t *parent_slots[3], *leaf, descriptor;
	int error;

	if (pt == NULL)
		return (EINVAL);
	for (mapping = pt->mappings; mapping != NULL; mapping = mapping->next) {
		if (mapping->virtual_address == va && mapping->level < 3)
			break;
	}
	if (mapping == NULL)
		return (ENOENT);
	bzero(parent_slots, sizeof(parent_slots));
	bzero(children, sizeof(children));
	error = pt_mapping_slot(pt, va, mapping->level, &leaf, parent_slots, children);
	if (error != 0)
		return (error);
	for (mapping = pt->mappings; mapping != NULL; mapping = mapping->next) {
		if (mapping->virtual_address == va)
			break;
	}
	if (mapping == NULL)
		return (EFAULT);
	for (other = pt->mappings; other != NULL; other = other->next) {
		if (other == mapping ||
		    mapping->physical_address >= other->physical_address +
		    other->length_bytes ||
		    other->physical_address >= mapping->physical_address +
		    mapping->length_bytes)
			continue;
		if (((protection & XNUBSD_PMAP_PROT_EXEC) != 0 &&
		    (other->protection & XNUBSD_PMAP_PROT_WRITE) != 0) ||
		    ((protection & XNUBSD_PMAP_PROT_WRITE) != 0 &&
		    (other->protection & XNUBSD_PMAP_PROT_EXEC) != 0))
			return (EACCES);
	}
	error = xnubsd_arm64_pmap_leaf_descriptor(pt->inventory,
	    &pt->geometry, mapping->level, mapping->physical_address, protection,
	    mapping->memory_attribute, mapping->shareability, &descriptor);
	if (error != 0)
		return (error);
	*leaf = descriptor;
	mapping->protection = protection;
	return (0);
}


/* Find the mapping whose half-open VA interval contains va. */
static struct xnubsd_arm64_pt_mapping *
pt_find_mapping_containing(struct xnubsd_arm64_pt *pt, uint64_t va)
{
	struct xnubsd_arm64_pt_mapping *mapping;

	for (mapping = pt->mappings; mapping != NULL; mapping = mapping->next) {
		if (va >= mapping->virtual_address &&
		    va - mapping->virtual_address < mapping->length_bytes)
			return (mapping);
	}
	return (NULL);
}

/*
 * Validate continuous coverage and split only blocks cut by either range
 * boundary. Splitting preserves the effective mapping if a later check fails.
 */
static int
pt_prepare_range(struct xnubsd_arm64_pt *pt, uint64_t va, uint64_t size)
{
	struct xnubsd_arm64_pt_mapping *mapping;
	uint64_t cursor, remaining, offset, available;
	int error;

	cursor = va;
	remaining = size;
	while (remaining != 0) {
		mapping = pt_find_mapping_containing(pt, cursor);
		if (mapping == NULL)
			return (ENOENT);
		offset = cursor - mapping->virtual_address;
		available = mapping->length_bytes - offset;
		if (mapping->level < 3 &&
		    (offset != 0 || remaining < mapping->length_bytes)) {
			error = pt_split_block(pt, mapping->virtual_address);
			if (error != 0)
				return (error);
			continue;
		}
		if (available > remaining)
			available = remaining;
		remaining -= available;
		if (remaining != 0)
			cursor += available;
	}
	return (0);
}

static bool
pt_mapping_va_in_range(const struct xnubsd_arm64_pt_mapping *mapping,
    uint64_t va, uint64_t size)
{
	return (mapping->virtual_address >= va &&
	    mapping->virtual_address - va < size);
}

/*
 * Remove a contiguous, page-aligned virtual range. Coverage is checked and
 * partially intersected blocks are split before any mapping is removed.
 * A structural error during the removal pass can still leave a prefix
 * removed; callers must treat nonzero returns as potentially partial.
 */
int
xnubsd_arm64_pt_unmap_range(struct xnubsd_arm64_pt *pt, uint64_t va,
    uint64_t size)
{
	struct xnubsd_arm64_pt_mapping *mapping;
	uint64_t cursor, remaining, length;
	int error;

	if (pt == NULL || size == 0 ||
	    (va & ((UINT64_C(1) << pt->layout.page_shift) - 1)) != 0 ||
	    (size & ((UINT64_C(1) << pt->layout.page_shift) - 1)) != 0 ||
	    va > UINT64_MAX - (size - 1) ||
	    !pt_va_canonical(&pt->geometry, va) ||
	    !pt_va_canonical(&pt->geometry, va + size - 1))
		return (EINVAL);
	error = pt_prepare_range(pt, va, size);
	if (error != 0)
		return (error);

	cursor = va;
	remaining = size;
	while (remaining != 0) {
		mapping = pt_find_mapping_containing(pt, cursor);
		if (mapping == NULL || mapping->virtual_address != cursor ||
		    mapping->length_bytes > remaining)
			return (EFAULT);
		length = mapping->length_bytes;
		if (mapping->level == 3)
			error = xnubsd_arm64_pt_unmap_page(pt, cursor);
		else
			error = xnubsd_arm64_pt_unmap_block(pt, cursor);
		if (error != 0)
			return (error);
		remaining -= length;
		if (remaining != 0)
			cursor += length;
	}
	return (0);
}

/*
 * Change protection over a contiguous range. First split boundary blocks
 * and validate every resulting descriptor and physical alias against the
 * final protection of all mappings in the requested range. Only then are
 * descriptors and metadata updated in a second pass.
 */
int
xnubsd_arm64_pt_protect_range(struct xnubsd_arm64_pt *pt, uint64_t va,
    uint64_t size, uint32_t protection)
{
	struct xnubsd_arm64_pt_mapping *mapping, *other;
	struct xnubsd_arm64_pt_page *children[3];
	uint64_t *parent_slots[3], *leaf, descriptor;
	uint64_t cursor, remaining, offset, length;
	uint32_t other_protection;
	int error;

	if (pt == NULL || size == 0 ||
	    (va & ((UINT64_C(1) << pt->layout.page_shift) - 1)) != 0 ||
	    (size & ((UINT64_C(1) << pt->layout.page_shift) - 1)) != 0 ||
	    va > UINT64_MAX - (size - 1) ||
	    !pt_va_canonical(&pt->geometry, va) ||
	    !pt_va_canonical(&pt->geometry, va + size - 1))
		return (EINVAL);
	error = pt_prepare_range(pt, va, size);
	if (error != 0)
		return (error);

	/* Validation pass: no leaf descriptors are changed here. */
	cursor = va;
	remaining = size;
	while (remaining != 0) {
		mapping = pt_find_mapping_containing(pt, cursor);
		if (mapping == NULL || mapping->virtual_address != cursor ||
		    mapping->length_bytes > remaining)
			return (EFAULT);
		error = xnubsd_arm64_pmap_leaf_descriptor(pt->inventory,
		    &pt->geometry, mapping->level, mapping->physical_address,
		    protection, mapping->memory_attribute, mapping->shareability,
		    &descriptor);
		if (error != 0)
			return (error);
		for (other = pt->mappings; other != NULL; other = other->next) {
			if (other == mapping ||
			    mapping->physical_address >= other->physical_address +
			    other->length_bytes ||
			    other->physical_address >= mapping->physical_address +
			    mapping->length_bytes)
				continue;
			other_protection = pt_mapping_va_in_range(other, va, size) ?
			    protection : other->protection;
			if (((protection & XNUBSD_PMAP_PROT_EXEC) != 0 &&
			    (other_protection & XNUBSD_PMAP_PROT_WRITE) != 0) ||
			    ((protection & XNUBSD_PMAP_PROT_WRITE) != 0 &&
			    (other_protection & XNUBSD_PMAP_PROT_EXEC) != 0))
				return (EACCES);
		}
		length = mapping->length_bytes;
		remaining -= length;
		if (remaining != 0)
			cursor += length;
	}

	/* Commit pass: caller serialization keeps the validated structure stable. */
	cursor = va;
	remaining = size;
	while (remaining != 0) {
		mapping = pt_find_mapping_containing(pt, cursor);
		if (mapping == NULL)
			return (EFAULT);
		length = mapping->length_bytes;
		offset = cursor - mapping->virtual_address;
		if (offset != 0 || length > remaining)
			return (EFAULT);
		bzero(parent_slots, sizeof(parent_slots));
		bzero(children, sizeof(children));
		error = pt_mapping_slot(pt, cursor, mapping->level, &leaf,
		    parent_slots, children);
		if (error != 0)
			return (error);
		error = xnubsd_arm64_pmap_leaf_descriptor(pt->inventory,
		    &pt->geometry, mapping->level, mapping->physical_address,
		    protection, mapping->memory_attribute, mapping->shareability,
		    &descriptor);
		if (error != 0)
			return (error);
		*leaf = descriptor;
		mapping->protection = protection;
		remaining -= length;
		if (remaining != 0)
			cursor += length;
	}
	return (0);
}


uint64_t
xnubsd_arm64_pt_root_pa(const struct xnubsd_arm64_pt *pt)
{
	return (pt == NULL ? 0 : pt->root_pa);
}

void
xnubsd_arm64_pt_layout(const struct xnubsd_arm64_pt *pt,
    struct xnubsd_arm64_pmap_layout *layout)
{
	if (pt != NULL && layout != NULL)
		*layout = pt->layout;
}

int
xnubsd_arm64_pt_destroy(struct xnubsd_arm64_pt *pt)
{
	struct xnubsd_arm64_pt_page *page, *next;
	struct xnubsd_arm64_pt_mapping *mapping, *mapping_next;
	int error;

	if (pt == NULL)
		return (EINVAL);
	/*
	 * Caller must guarantee that this root has never been installed in a
	 * translation register and that no hardware walker can reach it.
	 */
	while ((page = pt->pages) != NULL) {
		next = page->next;
		error = pt_page_release(pt, page);
		if (error != 0)
			return (error);
		pt->pages = next;
	}
	for (mapping = pt->mappings; mapping != NULL; mapping = mapping_next) {
		mapping_next = mapping->next;
		free(mapping, M_XNUBSD_PMAP);
	}
	explicit_bzero(pt, sizeof(*pt));
	free(pt, M_XNUBSD_PMAP);
	return (0);
}
