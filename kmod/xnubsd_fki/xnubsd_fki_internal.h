/*
 * Internal declarations shared by components of xnubsd_fki.ko.
 * FreeBSD-private; never include this from XNU code.
 */
#ifndef _XNUBSD_FKI_INTERNAL_H_
#define _XNUBSD_FKI_INTERNAL_H_

#include <sys/types.h>
#include <xnubsd_fki.h>
#include <xnubsd_memory_kern.h>

int xnubsd_caps_component_init(void);
void xnubsd_caps_component_fini(void);
void xnubsd_caps_fill_host_caps(struct xnubsd_fki_host_caps *caps);

int xnubsd_pauth_component_init(void);
void xnubsd_pauth_component_fini(void);

int xnubsd_pauth_domain_component_init(void);
int xnubsd_pauth_domain_component_fini(void);

int xnubsd_memory_fki_region_alloc(
    const struct xnubsd_memory_fki_alloc_request *request,
    xnubsd_memory_handle_t *handle);
int xnubsd_memory_component_init(void);
bool xnubsd_memory_component_busy(void);
int xnubsd_memory_component_fini(void);

#endif /* _XNUBSD_FKI_INTERNAL_H_ */
