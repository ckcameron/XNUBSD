/*
 * FreeBSD-private FKI provider interface.
 *
 * Consumers acquire a reference before retaining the provider. The
 * reference prevents KLD unload; it does not provide execution isolation.
 */
#ifndef _XNUBSD_FKI_KERN_H_
#define _XNUBSD_FKI_KERN_H_

#include <sys/types.h>
#include <xnubsd_fki.h>
#include <xnubsd_memory.h>
#include <xnubsd_memory_fki.h>

/*
 * Trusted in-kernel memory dispatch. A consumer MUST successfully call
 * xnubsd_fki_acquire() before obtaining or invoking this table, and must
 * retain that reference until all arena handles have been released and all
 * table calls have completed. Separately acquire an arena reference before
 * retaining a handle across calls; drop it before region_free. The table is static for the provider lifetime.
 *
 * Physical extent enumeration is bootstrap-only. Never expose it through
 * userspace, sysctl, or an untrusted FKI call path.
 */
struct xnubsd_fki_memory_ops {
	int (*get_geometry)(struct xnubsd_memory_geometry *);
	int (*region_alloc)(const struct xnubsd_memory_fki_alloc_request *,
	    xnubsd_memory_handle_t *);
	int (*query)(xnubsd_memory_handle_t, struct xnubsd_memory_info *);
	int (*get_extent)(xnubsd_memory_handle_t, uint64_t,
	    struct xnubsd_memory_extent *);
	int (*acquire)(xnubsd_memory_handle_t);
	void (*drop)(xnubsd_memory_handle_t);
	int (*region_free)(xnubsd_memory_handle_t);
};

/* Returns NULL unless the provider is loaded. Requires a held provider ref. */
const struct xnubsd_fki_memory_ops *xnubsd_fki_memory_ops(void);

int xnubsd_fki_acquire(void);
void xnubsd_fki_release(void);
int xnubsd_fki_query(struct xnubsd_fki_host_caps *caps);
int xnubsd_fki_monotonic_ns(uint64_t *value);
int xnubsd_fki_random(void *buffer, size_t length);
int xnubsd_fki_log(const char *message, size_t length);

#endif /* _XNUBSD_FKI_KERN_H_ */
