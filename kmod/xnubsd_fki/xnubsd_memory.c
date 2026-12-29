/*
 * FreeBSD-private physical-memory arena provider.
 *
 * The provider owns unmanaged, wired vm_page runs allocated through the
 * no-object contiguous allocator.  It deliberately makes no assumptions
 * about XNU pmap construction or translation attributes.
 *
 * This component is not a user ABI.  Callers must hold an xnubsd_fki
 * provider reference for the entire lifetime of every operation and arena
 * handle they use.
 */
#include <sys/param.h>
#include <sys/errno.h>
#include <sys/kernel.h>
#include <sys/libkern.h>
#include <sys/malloc.h>
#include <sys/mutex.h>
#include <sys/systm.h>
#include <sys/queue.h>

#include <vm/vm.h>
#include <vm/vm_page.h>
#include <vm/pmap.h>

#include <xnubsd_memory_kern.h>
#include "xnubsd_fki_internal.h"

#define XNUBSD_MEMORY_DEFAULT_EXTENT (UINT64_C(256) * 1024 * 1024)

MALLOC_DEFINE(M_XNUBSD_MEMORY, "xnubsd_memory",
    "XNUBSD physical memory arenas");

struct xnubsd_memory_run {
	vm_page_t first;
	u_long npages;
};

struct xnubsd_memory_arena {
	TAILQ_ENTRY(xnubsd_memory_arena) link;
	xnubsd_memory_handle_t handle;
	uint64_t requested_bytes;
	uint64_t reserved_bytes;
	uint64_t flags;
	u_int references;
	u_int state;
	u_int extent_count;
	struct xnubsd_memory_run *runs;
};

static TAILQ_HEAD(, xnubsd_memory_arena) memory_arenas =
    TAILQ_HEAD_INITIALIZER(memory_arenas);
static struct mtx memory_lock;
static uint32_t memory_generation;
static uint32_t memory_next_id;

static bool
memory_reserved_fields_zero(const uint64_t *fields, size_t count)
{
	size_t i;

	for (i = 0; i < count; i++) {
		if (fields[i] != 0)
			return (false);
	}
	return (true);
}

static struct xnubsd_memory_arena *
memory_find_locked(xnubsd_memory_handle_t handle)
{
	struct xnubsd_memory_arena *arena;

	TAILQ_FOREACH(arena, &memory_arenas, link) {
		if (arena->handle == handle)
			return (arena);
	}
	return (NULL);
}

static void
memory_free_runs(struct xnubsd_memory_run *runs, u_int count)
{
	u_int i;
	u_long page;

	if (runs == NULL)
		return;
	for (i = 0; i < count; i++) {
		if (runs[i].first == NULL)
			continue;
		for (page = 0; page < runs[i].npages; page++) {
			/*
			 * The allocation is unmanaged and wired.  Re-zero before
			 * returning ownership to FreeBSD, then drop precisely the
			 * wire reference established by VM_ALLOC_WIRED.
			 */
			pmap_zero_page(runs[i].first + page);
			vm_page_unwire(runs[i].first + page, PQ_NONE);
		}
	}
}

/*
 * Translate the host-neutral FKI allocation request into the private arena
 * provider. This first dispatch implementation supports fragmented regions
 * only; the current 8 GiB arena minimum and 256 MiB extent ceiling cannot
 * satisfy a single contiguous allocation.
 */
int
xnubsd_memory_fki_region_alloc(
    const struct xnubsd_memory_fki_alloc_request *fki_request,
    xnubsd_memory_handle_t *handle)
{
	struct xnubsd_memory_request request;

	if (fki_request == NULL || handle == NULL)
		return (EINVAL);
	*handle = 0;
	if (fki_request->version.major != XNUBSD_MEMORY_FKI_ABI_MAJOR ||
	    fki_request->version.minor > XNUBSD_MEMORY_FKI_ABI_MINOR ||
	    fki_request->version.struct_size < sizeof(*fki_request) ||
	    fki_request->reserved0 != 0 ||
	    !memory_reserved_fields_zero(fki_request->reserved,
	    nitems(fki_request->reserved)))
		return (EINVAL);
	if (fki_request->allocation_class != XNUBSD_MEMORY_FKI_ALLOC_REGION)
		return (fki_request->allocation_class ==
		    XNUBSD_MEMORY_FKI_ALLOC_CONTIG ? EOPNOTSUPP : EINVAL);
	if ((fki_request->flags & ~(XNUBSD_MEMORY_FKI_ALLOC_F_ZERO |
	    XNUBSD_MEMORY_FKI_ALLOC_F_WIRED |
	    XNUBSD_MEMORY_FKI_ALLOC_F_NO_DUMP)) != 0 ||
	    (fki_request->flags & (XNUBSD_MEMORY_FKI_ALLOC_F_ZERO |
	    XNUBSD_MEMORY_FKI_ALLOC_F_WIRED)) !=
	    (XNUBSD_MEMORY_FKI_ALLOC_F_ZERO |
	    XNUBSD_MEMORY_FKI_ALLOC_F_WIRED))
		return (EINVAL);

	bzero(&request, sizeof(request));
	request.version.major = XNUBSD_MEMORY_ABI_MAJOR;
	request.version.minor = XNUBSD_MEMORY_ABI_MINOR;
	request.version.struct_size = sizeof(request);
	request.flags = (uint32_t)fki_request->flags;
	request.requested_bytes = fki_request->size_bytes;
	request.alignment_bytes = fki_request->alignment_bytes;
	request.max_extent_bytes = fki_request->max_extent_bytes;
	return (xnubsd_memory_reserve(&request, handle));
}

int
xnubsd_memory_get_geometry(struct xnubsd_memory_geometry *geometry)
{
	struct xnubsd_memory_geometry local;

	if (geometry == NULL ||
	    geometry->version.major != XNUBSD_MEMORY_ABI_MAJOR ||
	    geometry->version.minor > XNUBSD_MEMORY_ABI_MINOR ||
	    geometry->version.struct_size < sizeof(*geometry))
		return (EINVAL);
	bzero(&local, sizeof(local));
	local.version.major = XNUBSD_MEMORY_ABI_MAJOR;
	local.version.minor = XNUBSD_MEMORY_ABI_MINOR;
	local.version.struct_size = sizeof(local);
	local.host_page_size = PAGE_SIZE;
	local.host_page_shift = fls(PAGE_SIZE) - 1;
	/* XNU geometry remains unknown until an XNU image is registered. */
	*geometry = local;
	return (0);
}

/* Construct privately in sleepable context. Only publish in the registry
 * after every physical run is allocated; no consumer sees partial extents. */
int
xnubsd_memory_reserve(const struct xnubsd_memory_request *request,
    xnubsd_memory_handle_t *handle)
{
	struct xnubsd_memory_arena *arena;
	uint64_t alignment, extent_bytes, remaining, chunk_bytes;
	uint64_t extent_count64;
	u_long npages;
	u_int i;
	int alloc_flags;

	if (request == NULL || handle == NULL)
		return (EINVAL);
	*handle = 0;
	if (request->version.major != XNUBSD_MEMORY_ABI_MAJOR ||
	    request->version.minor > XNUBSD_MEMORY_ABI_MINOR ||
	    request->version.struct_size < sizeof(*request) ||
	    request->reserved0 != 0 ||
	    !memory_reserved_fields_zero(request->reserved,
	    nitems(request->reserved)))
		return (EINVAL);
	if ((request->flags & ~(XNUBSD_MEMORY_F_ZERO |
	    XNUBSD_MEMORY_F_WIRED | XNUBSD_MEMORY_F_NO_DUMP)) != 0 ||
	    (request->flags & (XNUBSD_MEMORY_F_ZERO |
	    XNUBSD_MEMORY_F_WIRED)) !=
	    (XNUBSD_MEMORY_F_ZERO | XNUBSD_MEMORY_F_WIRED))
		return (EINVAL);
	if (request->requested_bytes < XNUBSD_MEMORY_MIN_RESERVE ||
	    (request->requested_bytes & PAGE_MASK) != 0)
		return (EINVAL);

	alignment = request->alignment_bytes == 0 ? PAGE_SIZE :
	    request->alignment_bytes;
	if (!powerof2(alignment) || alignment < PAGE_SIZE)
		return (EINVAL);

	extent_bytes = request->max_extent_bytes == 0 ?
	    XNUBSD_MEMORY_DEFAULT_EXTENT : request->max_extent_bytes;
	if (extent_bytes > XNUBSD_MEMORY_DEFAULT_EXTENT ||
	    extent_bytes < PAGE_SIZE || (extent_bytes & PAGE_MASK) != 0)
		return (EINVAL);

	/* Subtract before dividing to avoid addition overflow. */
	extent_count64 = 1 + (request->requested_bytes - 1) / extent_bytes;
	if (extent_count64 == 0 ||
	    extent_count64 > XNUBSD_MEMORY_MAX_EXTENTS)
		return (E2BIG);

	arena = malloc(sizeof(*arena), M_XNUBSD_MEMORY, M_WAITOK | M_ZERO);
	if (arena == NULL)
		return (ENOMEM);
	arena->runs = mallocarray((size_t)extent_count64,
	    sizeof(*arena->runs), M_XNUBSD_MEMORY, M_WAITOK | M_ZERO);
	if (arena->runs == NULL) {
		free(arena, M_XNUBSD_MEMORY);
		return (ENOMEM);
	}
	arena->extent_count = (u_int)extent_count64;
	arena->requested_bytes = request->requested_bytes;
	arena->flags = request->flags;
	arena->state = XNUBSD_MEMORY_STATE_RESERVED;

	/*
	 * VM_ALLOC_NOWAIT is intentional even though the pinned allocator also
	 * supports VM_ALLOC_WAITOK. Large contiguous extents may be unavailable
	 * because of physical fragmentation; sleeping and retrying cannot
	 * guarantee that such a run will become available. Fail promptly so the
	 * caller can retry with smaller extents or after memory pressure changes.
	 */
	alloc_flags = VM_ALLOC_NORMAL | VM_ALLOC_NOWAIT |
	    VM_ALLOC_WIRED | VM_ALLOC_ZERO;
	if ((request->flags & XNUBSD_MEMORY_F_NO_DUMP) != 0)
		alloc_flags |= VM_ALLOC_NODUMP;

	remaining = request->requested_bytes;
	for (i = 0; i < arena->extent_count; i++) {
		chunk_bytes = MIN(remaining, extent_bytes);
		npages = (u_long)(chunk_bytes / PAGE_SIZE);
		arena->runs[i].first = vm_page_alloc_noobj_contig(alloc_flags,
		    npages, 0, ~(vm_paddr_t)0, (u_long)alignment, 0,
		    VM_MEMATTR_DEFAULT);
		if (arena->runs[i].first == NULL) {
			memory_free_runs(arena->runs, arena->extent_count);
			free(arena->runs, M_XNUBSD_MEMORY);
			free(arena, M_XNUBSD_MEMORY);
			return (ENOMEM);
		}
		arena->runs[i].npages = npages;
		arena->reserved_bytes += chunk_bytes;
		remaining -= chunk_bytes;
	}

	mtx_lock(&memory_lock);
	if (memory_next_id == UINT32_MAX) {
		mtx_unlock(&memory_lock);
		memory_free_runs(arena->runs, arena->extent_count);
		free(arena->runs, M_XNUBSD_MEMORY);
		free(arena, M_XNUBSD_MEMORY);
		return (ENOSPC);
	}
	memory_next_id++;
	arena->handle = ((uint64_t)memory_generation << 32) |
	    memory_next_id;
	TAILQ_INSERT_TAIL(&memory_arenas, arena, link);
	mtx_unlock(&memory_lock);

	*handle = arena->handle;
	return (0);
}

int
xnubsd_memory_query(xnubsd_memory_handle_t handle,
    struct xnubsd_memory_info *info)
{
	struct xnubsd_memory_arena *arena;
	struct xnubsd_memory_info local;

	if (info == NULL || handle == 0 ||
	    info->version.major != XNUBSD_MEMORY_ABI_MAJOR ||
	    info->version.minor > XNUBSD_MEMORY_ABI_MINOR ||
	    info->version.struct_size < sizeof(*info))
		return (EINVAL);
	mtx_lock(&memory_lock);
	arena = memory_find_locked(handle);
	if (arena == NULL) {
		mtx_unlock(&memory_lock);
		return (ENOENT);
	}
	bzero(&local, sizeof(local));
	local.version.major = XNUBSD_MEMORY_ABI_MAJOR;
	local.version.minor = XNUBSD_MEMORY_ABI_MINOR;
	local.version.struct_size = sizeof(local);
	local.state = arena->state;
	local.host_page_size = PAGE_SIZE;
	local.requested_bytes = arena->requested_bytes;
	local.reserved_bytes = arena->reserved_bytes;
	local.extent_count = arena->extent_count;
	local.flags = arena->flags;
	mtx_unlock(&memory_lock);
	*info = local;
	return (0);
}

int
xnubsd_memory_get_extent(xnubsd_memory_handle_t handle, uint64_t index,
    struct xnubsd_memory_extent *extent)
{
	struct xnubsd_memory_arena *arena;
	struct xnubsd_memory_extent local;
	struct xnubsd_memory_run *run;

	if (extent == NULL || handle == 0)
		return (EINVAL);
	mtx_lock(&memory_lock);
	arena = memory_find_locked(handle);
	if (arena == NULL) {
		mtx_unlock(&memory_lock);
		return (ENOENT);
	}
	if (index >= arena->extent_count) {
		mtx_unlock(&memory_lock);
		return (ENOENT);
	}
	run = &arena->runs[index];
	local.physical_address = VM_PAGE_TO_PHYS(run->first);
	local.length_bytes = (uint64_t)run->npages * PAGE_SIZE;
	mtx_unlock(&memory_lock);
	*extent = local;
	return (0);
}

/* Arena references are independent of the outer FKI provider reference.
 * The registry mutex serializes acquire/drop against region release. */
int
xnubsd_memory_acquire(xnubsd_memory_handle_t handle)
{
	struct xnubsd_memory_arena *arena;

	if (handle == 0)
		return (EINVAL);
	mtx_lock(&memory_lock);
	arena = memory_find_locked(handle);
	if (arena == NULL) {
		mtx_unlock(&memory_lock);
		return (ENOENT);
	}
	if (arena->references == UINT_MAX) {
		mtx_unlock(&memory_lock);
		return (EOVERFLOW);
	}
	arena->references++;
	mtx_unlock(&memory_lock);
	return (0);
}

void
xnubsd_memory_drop(xnubsd_memory_handle_t handle)
{
	struct xnubsd_memory_arena *arena;

	if (handle == 0)
		return;
	mtx_lock(&memory_lock);
	arena = memory_find_locked(handle);
	if (arena != NULL && arena->references != 0)
		arena->references--;
	mtx_unlock(&memory_lock);
}

int
xnubsd_memory_release(xnubsd_memory_handle_t handle)
{
	struct xnubsd_memory_arena *arena;

	if (handle == 0)
		return (EINVAL);
	mtx_lock(&memory_lock);
	arena = memory_find_locked(handle);
	if (arena == NULL) {
		mtx_unlock(&memory_lock);
		return (ENOENT);
	}
	if (arena->state != XNUBSD_MEMORY_STATE_RESERVED ||
	    arena->references != 0) {
		mtx_unlock(&memory_lock);
		return (EBUSY);
	}
	arena->state = XNUBSD_MEMORY_STATE_RELEASING;
	TAILQ_REMOVE(&memory_arenas, arena, link);
	/*
	 * The FKI provider reference protects the component and its lock.
	 * With the arena removed under the lock, no new operation can find it.
	 */
	mtx_unlock(&memory_lock);

	memory_free_runs(arena->runs, arena->extent_count);
	free(arena->runs, M_XNUBSD_MEMORY);
	explicit_bzero(arena, sizeof(*arena));
	free(arena, M_XNUBSD_MEMORY);
	return (0);
}

int
xnubsd_memory_component_init(void)
{
	mtx_init(&memory_lock, "xnubsd memory", NULL, MTX_DEF);
	TAILQ_INIT(&memory_arenas);
	memory_generation = arc4random();
	if (memory_generation == 0)
		memory_generation = 1;
	memory_next_id = 0;
	return (0);
}

int
xnubsd_memory_component_fini(void)
{
	mtx_lock(&memory_lock);
	if (!TAILQ_EMPTY(&memory_arenas)) {
		mtx_unlock(&memory_lock);
		return (EBUSY);
	}
	mtx_unlock(&memory_lock);
	mtx_destroy(&memory_lock);
	return (0);
}

bool
xnubsd_memory_component_busy(void)
{
	bool busy;

	mtx_lock(&memory_lock);
	busy = !TAILQ_EMPTY(&memory_arenas);
	mtx_unlock(&memory_lock);
	return (busy);
}
