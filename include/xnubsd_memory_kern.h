/*
 * FreeBSD-private XNUBSD memory-provider interface.
 *
 * This header is for cooperating FreeBSD kernel components only. XNU must
 * consume a separately defined FKI transport and must never include it.
 */
#ifndef _XNUBSD_MEMORY_KERN_H_
#define _XNUBSD_MEMORY_KERN_H_

#include <sys/types.h>
#include <xnubsd_memory.h>

/*
 * Report the actual FreeBSD host page geometry and, when known, the XNU page
 * and translation-granule geometry selected for this hosted kernel image.
 * The caller supplies the expected ABI major/minor and struct_size in the
 * version member. Unknown XNU fields are zero and known flags are clear.
 */
int xnubsd_memory_get_geometry(struct xnubsd_memory_geometry *geometry);

/*
 * Reserve a page-aligned arena from FreeBSD-managed physical memory.
 * alignment_bytes must be a power of two and a multiple of host_page_size.
 * This operation may sleep and must be called from sleepable thread context.
 * The implementation must either return a complete reservation or leave
 * host memory ownership unchanged. A successful reservation is pinned
 * against reclamation until release succeeds.
 */
int xnubsd_memory_reserve(const struct xnubsd_memory_request *request,
    xnubsd_memory_handle_t *handle);

/* Return immutable metadata; info->version is the caller's ABI size/version. */
int xnubsd_memory_query(xnubsd_memory_handle_t handle,
    struct xnubsd_memory_info *info);

/*
 * Enumerate physical extents by index. ENOENT means index >= extent_count.
 * Physical addresses are disclosed only to the trusted XNU bootstrap path.
 * Extent boundaries and lengths are multiples of the host base-page size.
 */
int xnubsd_memory_get_extent(xnubsd_memory_handle_t handle, uint64_t index,
    struct xnubsd_memory_extent *extent);

/*
 * Callers must acquire a handle before retaining it across operations and
 * drop that reference after their final use. Release is permitted only before
 * any extent is mapped into an active XNU
 * address space and while no consumer holds a reference. It must zero pages
 * before returning them to FreeBSD's allocator.
 */
int xnubsd_memory_release(xnubsd_memory_handle_t handle);

int xnubsd_memory_acquire(xnubsd_memory_handle_t handle);
void xnubsd_memory_drop(xnubsd_memory_handle_t handle);

#endif /* _XNUBSD_MEMORY_KERN_H_ */
