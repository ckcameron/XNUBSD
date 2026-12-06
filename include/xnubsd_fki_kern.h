/*
 * FreeBSD-private FKI provider interface.
 *
 * Consumers acquire a reference before retaining the provider.  The
 * reference prevents KLD unload; it does not provide execution isolation.
 */
#ifndef _XNUBSD_FKI_KERN_H_
#define _XNUBSD_FKI_KERN_H_

#include <sys/types.h>
#include <xnubsd_fki.h>

int xnubsd_fki_acquire(void);
void xnubsd_fki_release(void);
int xnubsd_fki_query(struct xnubsd_fki_host_caps *caps);
int xnubsd_fki_monotonic_ns(uint64_t *value);
int xnubsd_fki_random(void *buffer, size_t length);
int xnubsd_fki_log(const char *message, size_t length);

#endif /* _XNUBSD_FKI_KERN_H_ */
