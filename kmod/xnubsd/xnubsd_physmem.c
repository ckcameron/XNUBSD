/*
 * XNU-owned physical-range inventory and ARM64 pmap geometry checks.
 *
 * This is a bootstrap metadata component, not a pmap implementation. It
 * records only physical extents explicitly reserved by the FKI provider.
 * It never exposes FreeBSD vm_page_t values or host virtual addresses.
 */
#include <sys/param.h>
#include <sys/errno.h>
#include <sys/kernel.h>
#include <sys/libkern.h>
#include <sys/malloc.h>
#include <sys/systm.h>

#include <xnubsd_memory.h>
#include <xnubsd_physmem.h>

MALLOC_DEFINE(M_XNUBSD_PHYSMEM, "xnubsd_physmem",
    "XNUBSD XNU physical-memory inventory");

static bool
xnubsd_physmem_reserved_zero(const uint32_t *fields, size_t count)
{
	size_t i;

	for (i = 0; i < count; i++) {
		if (fields[i] != 0)
			return (false);
	}
	return (true);
}

static bool
xnubsd_physmem_extent_valid(const struct xnubsd_memory_extent *extent,
    uint32_t host_page_size)
{
	uint64_t end;

	if (extent->length_bytes == 0 ||
	    extent->physical_address % host_page_size != 0 ||
	    extent->length_bytes % host_page_size != 0 ||
	    extent->physical_address > UINT64_MAX - extent->length_bytes)
		return (false);
	end = extent->physical_address + extent->length_bytes;
	return (end > extent->physical_address);
}

int
xnubsd_physmem_import(struct xnubsd_physmem *inventory,
    const struct xnubsd_fki_memory_ops *memory_ops,
    xnubsd_memory_handle_t arena)
{
	struct xnubsd_memory_geometry geometry;
	struct xnubsd_memory_info info;
	struct xnubsd_memory_extent extent;
	uint64_t total, end_i, end_j;
	uint32_t i, j;
	uint64_t bitmap_bytes;
	int error;

	if (inventory == NULL || memory_ops == NULL || arena == 0)
		return (EINVAL);
	if (inventory->arena_reference_held || inventory->ranges != NULL)
		return (EBUSY);
	if (memory_ops->get_geometry == NULL || memory_ops->query == NULL ||
	    memory_ops->get_extent == NULL || memory_ops->acquire == NULL ||
	    memory_ops->drop == NULL)
		return (EINVAL);
	bzero(inventory, sizeof(*inventory));

	/*
	 * Pin the arena before querying metadata. The caller separately pins the
	 * FKI provider, which owns the dispatch table and its function pointers.
	 */
	error = memory_ops->acquire(arena);
	if (error != 0)
		return (error);
	inventory->memory_ops = memory_ops;
	inventory->arena = arena;
	inventory->arena_reference_held = true;

	bzero(&geometry, sizeof(geometry));
	geometry.version.major = XNUBSD_MEMORY_ABI_MAJOR;
	geometry.version.minor = XNUBSD_MEMORY_ABI_MINOR;
	geometry.version.struct_size = sizeof(geometry);
	error = memory_ops->get_geometry(&geometry);
	if (error != 0)
		goto fail;
	if (geometry.host_page_size == 0 ||
	    !powerof2(geometry.host_page_size) ||
	    geometry.host_page_size < XNUBSD_ARM64_GRANULE_4K) {
		error = EINVAL;
		goto fail;
	}

	bzero(&info, sizeof(info));
	info.version.major = XNUBSD_MEMORY_ABI_MAJOR;
	info.version.minor = XNUBSD_MEMORY_ABI_MINOR;
	info.version.struct_size = sizeof(info);
	error = memory_ops->query(arena, &info);
	if (error != 0)
		goto fail;
	if (info.state != XNUBSD_MEMORY_STATE_RESERVED ||
	    info.host_page_size != geometry.host_page_size ||
	    info.extent_count == 0 ||
	    info.extent_count > XNUBSD_MEMORY_MAX_EXTENTS ||
	    info.reserved_bytes == 0 ||
	    info.reserved_bytes < info.requested_bytes) {
		error = EINVAL;
		goto fail;
	}

	inventory->ranges = mallocarray((size_t)info.extent_count,
	    sizeof(*inventory->ranges), M_XNUBSD_PHYSMEM, M_WAITOK | M_ZERO);
	if (inventory->ranges == NULL) {
		error = ENOMEM;
		goto fail;
	}

	inventory->host_page_size = geometry.host_page_size;
	inventory->range_count = (uint32_t)info.extent_count;
	inventory->reserved_bytes = info.reserved_bytes;
	total = 0;
	for (i = 0; i < inventory->range_count; i++) {
		error = memory_ops->get_extent(arena, i, &extent);
		if (error != 0)
			goto fail;
		if (!xnubsd_physmem_extent_valid(&extent,
		    inventory->host_page_size) ||
		    total > UINT64_MAX - extent.length_bytes) {
			error = EINVAL;
			goto fail;
		}
		inventory->ranges[i].physical_address = extent.physical_address;
		inventory->ranges[i].length_bytes = extent.length_bytes;
		inventory->ranges[i].arena_offset = total;
		total += extent.length_bytes;
	}

	if (total != info.reserved_bytes) {
		error = EINVAL;
		goto fail;
	}

	/*
	 * Allocator extents must be disjoint. Validate this rather than relying
	 * on the allocator implementation as an undocumented ownership rule.
	 * O(n^2) is bounded by XNUBSD_MEMORY_MAX_EXTENTS and runs once at import.
	 */
	for (i = 0; i < inventory->range_count; i++) {
		end_i = inventory->ranges[i].physical_address +
		    inventory->ranges[i].length_bytes;
		for (j = i + 1; j < inventory->range_count; j++) {
			end_j = inventory->ranges[j].physical_address +
			    inventory->ranges[j].length_bytes;
			if (inventory->ranges[i].physical_address < end_j &&
			    inventory->ranges[j].physical_address < end_i) {
				error = EINVAL;
				goto fail;
			}
		}
	}

	for (i = 0; i < inventory->range_count; i++) {
		inventory->ranges[i].host_page_count =
		    inventory->ranges[i].length_bytes / inventory->host_page_size;
		if (inventory->ranges[i].host_page_count > UINT64_MAX - 7) {
			error = EOVERFLOW;
			goto fail;
		}
		bitmap_bytes = (inventory->ranges[i].host_page_count + 7) / 8;
		if (bitmap_bytes > SIZE_MAX) {
			error = EOVERFLOW;
			goto fail;
		}
		inventory->ranges[i].allocation_map = malloc((size_t)bitmap_bytes,
		    M_XNUBSD_PHYSMEM, M_WAITOK | M_ZERO);
		if (inventory->ranges[i].allocation_map == NULL) {
			error = ENOMEM;
			goto fail;
		}
	}

	return (0);

fail:
	xnubsd_physmem_destroy(inventory);
	return (error);
}

int
xnubsd_physmem_destroy(struct xnubsd_physmem *inventory)
{
	if (inventory == NULL)
		return (EINVAL);
	if (inventory->page_table_pages_allocated != 0)
		return (EBUSY);
	if (inventory->ranges != NULL) {
		uint32_t i;

		for (i = 0; i < inventory->range_count; i++) {
			if (inventory->ranges[i].allocation_map != NULL) {
				uint64_t bytes =
				    (inventory->ranges[i].host_page_count + 7) / 8;
				explicit_bzero(inventory->ranges[i].allocation_map,
				    (size_t)bytes);
				free(inventory->ranges[i].allocation_map,
				    M_XNUBSD_PHYSMEM);
			}
		}
		explicit_bzero(inventory->ranges,
		    (size_t)inventory->range_count * sizeof(*inventory->ranges));
		free(inventory->ranges, M_XNUBSD_PHYSMEM);
	}
	if (inventory->arena_reference_held && inventory->memory_ops != NULL &&
	    inventory->memory_ops->drop != NULL)
		inventory->memory_ops->drop(inventory->arena);
	bzero(inventory, sizeof(*inventory));
	return (0);
}

static bool
physmem_bit_test(const uint8_t *map, uint64_t bit)
{
	return ((map[bit / 8] & (uint8_t)(1u << (bit % 8))) != 0);
}

static void
physmem_bit_set(uint8_t *map, uint64_t bit)
{
	map[bit / 8] |= (uint8_t)(1u << (bit % 8));
}

static void
physmem_bit_clear(uint8_t *map, uint64_t bit)
{
	map[bit / 8] &= (uint8_t)~(1u << (bit % 8));
}

static bool
physmem_granule_valid(const struct xnubsd_physmem *inventory,
    uint32_t granule, uint64_t *host_pages)
{
	if (inventory == NULL || inventory->ranges == NULL ||
	    (granule != XNUBSD_ARM64_GRANULE_4K &&
	    granule != XNUBSD_ARM64_GRANULE_16K))
		return (false);
	if (granule >= inventory->host_page_size) {
		if (granule % inventory->host_page_size != 0)
			return (false);
		*host_pages = granule / inventory->host_page_size;
	} else {
		if (inventory->host_page_size % granule != 0)
			return (false);
		*host_pages = 1;
	}
	return (true);
}

int
xnubsd_physmem_pt_page_alloc(struct xnubsd_physmem *inventory,
    uint32_t granule, uint64_t *physical_address)
{
	uint64_t host_pages, i, j, pa;
	uint32_t r;

	if (physical_address == NULL)
		return (EINVAL);
	*physical_address = 0;
	if (!physmem_granule_valid(inventory, granule, &host_pages))
		return (EINVAL);
	for (r = 0; r < inventory->range_count; r++) {
		struct xnubsd_physmem_range *range = &inventory->ranges[r];

		if (range->host_page_count < host_pages)
			continue;
		for (i = 0; i <= range->host_page_count - host_pages; i++) {
			pa = range->physical_address +
			    i * inventory->host_page_size;
			if ((pa & (granule - 1)) != 0)
				continue;
			for (j = 0; j < host_pages; j++) {
				if (physmem_bit_test(range->allocation_map, i + j))
					break;
			}
			if (j != host_pages)
				continue;
			if (inventory->page_table_pages_allocated == UINT64_MAX)
				return (EOVERFLOW);
			for (j = 0; j < host_pages; j++)
				physmem_bit_set(range->allocation_map, i + j);
			inventory->page_table_pages_allocated++;
			*physical_address = pa;
			return (0);
		}
	}
	return (ENOMEM);
}

int
xnubsd_physmem_pt_page_free(struct xnubsd_physmem *inventory,
    uint32_t granule, uint64_t physical_address)
{
	uint64_t host_pages, offset, first, j;
	uint32_t r;

	if (!physmem_granule_valid(inventory, granule, &host_pages) ||
	    (physical_address & (granule - 1)) != 0)
		return (EINVAL);
	for (r = 0; r < inventory->range_count; r++) {
		struct xnubsd_physmem_range *range = &inventory->ranges[r];

		if (physical_address < range->physical_address ||
		    physical_address - range->physical_address >= range->length_bytes)
			continue;
		offset = physical_address - range->physical_address;
		if (offset % inventory->host_page_size != 0)
			return (EINVAL);
		first = offset / inventory->host_page_size;
		if (first > range->host_page_count ||
		    host_pages > range->host_page_count - first)
			return (EINVAL);
		for (j = 0; j < host_pages; j++) {
			if (!physmem_bit_test(range->allocation_map, first + j))
				return (EINVAL);
		}
		if (inventory->page_table_pages_allocated == 0)
			return (EINVAL);
		for (j = 0; j < host_pages; j++)
			physmem_bit_clear(range->allocation_map, first + j);
		inventory->page_table_pages_allocated--;
		return (0);
	}
	return (ENOENT);
}

bool
xnubsd_physmem_contains(const struct xnubsd_physmem *inventory,
    uint64_t physical_address, uint64_t length_bytes)
{
	uint64_t end, range_end;
	uint32_t i;

	if (inventory == NULL || inventory->ranges == NULL ||
	    length_bytes == 0 || physical_address > UINT64_MAX - length_bytes)
		return (false);
	end = physical_address + length_bytes;
	for (i = 0; i < inventory->range_count; i++) {
		range_end = inventory->ranges[i].physical_address +
		    inventory->ranges[i].length_bytes;
		if (physical_address >= inventory->ranges[i].physical_address &&
		    end <= range_end)
			return (true);
	}
	return (false);
}

int
xnubsd_arm64_pmap_geometry_validate(
    const struct xnubsd_physmem *inventory,
    const struct xnubsd_arm64_pmap_geometry *geometry)
{
	uint64_t pa_limit;
	uint32_t i;

	if (inventory == NULL || inventory->ranges == NULL ||
	    geometry == NULL || geometry->host_page_size == 0 ||
	    geometry->host_page_size != inventory->host_page_size ||
	    !xnubsd_physmem_reserved_zero(geometry->reserved,
	    nitems(geometry->reserved)))
		return (EINVAL);

	if (geometry->translation_granule_size !=
	    XNUBSD_ARM64_GRANULE_4K &&
	    geometry->translation_granule_size !=
	    XNUBSD_ARM64_GRANULE_16K)
		return (EOPNOTSUPP);
	if (geometry->xnu_page_size !=
	    geometry->translation_granule_size)
		return (EOPNOTSUPP);
	if (geometry->va_bits < 32 || geometry->va_bits > 48 ||
	    geometry->pa_bits < 32 || geometry->pa_bits > 48 ||
	    (geometry->asid_bits != 8 && geometry->asid_bits != 16))
		return (EINVAL);
	if (geometry->host_page_size != XNUBSD_ARM64_GRANULE_4K &&
	    geometry->host_page_size != XNUBSD_ARM64_GRANULE_16K)
		return (EOPNOTSUPP);

	pa_limit = UINT64_C(1) << geometry->pa_bits;
	for (i = 0; i < inventory->range_count; i++) {
		uint64_t start = inventory->ranges[i].physical_address;
		uint64_t length = inventory->ranges[i].length_bytes;

		if (start % geometry->translation_granule_size != 0 ||
		    length % geometry->translation_granule_size != 0 ||
		    start >= pa_limit || length > pa_limit - start)
			return (EOPNOTSUPP);
	}
	return (0);
}

/*
 * Compute the number of translation-table levels from the selected granule
 * and VA width. 4 KiB uses 9 index bits per level; 16 KiB uses 11.
 * The top level may use fewer index bits than the lower levels.
 */
int
xnubsd_arm64_pmap_layout_compute(
    const struct xnubsd_physmem *inventory,
    const struct xnubsd_arm64_pmap_geometry *geometry,
    struct xnubsd_arm64_pmap_layout *layout)
{
	struct xnubsd_arm64_pmap_layout local;
	uint32_t address_bits, levels, top_bits;
	int error;

	if (layout == NULL)
		return (EINVAL);
	bzero(&local, sizeof(local));
	error = xnubsd_arm64_pmap_geometry_validate(inventory, geometry);
	if (error != 0)
		return (error);

	if (geometry->translation_granule_size ==
	    XNUBSD_ARM64_GRANULE_4K) {
		local.page_shift = 12;
		local.index_bits = 9;
	} else {
		local.page_shift = 14;
		local.index_bits = 11;
	}
	local.entries_per_table = 1u << local.index_bits;
	address_bits = geometry->va_bits - local.page_shift;
	levels = (address_bits + local.index_bits - 1) /
	    local.index_bits;
	if (levels < 2 || levels > 4)
		return (EOPNOTSUPP);
	top_bits = address_bits - local.index_bits * (levels - 1);
	if (top_bits == 0 || top_bits > local.index_bits)
		return (EINVAL);
	local.levels = levels;
	local.start_level = 4 - levels;
	local.top_level_index_bits = top_bits;
	*layout = local;
	return (0);
}
