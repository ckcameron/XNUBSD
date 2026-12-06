/*
 * Internal declarations shared by components of xnubsd_fki.ko.
 *
 * This header is FreeBSD-private and must never be included by XNU code.
 */
#ifndef _XNUBSD_FKI_INTERNAL_H_
#define _XNUBSD_FKI_INTERNAL_H_

#include <sys/types.h>
#include <xnubsd_fki.h>

int xnubsd_caps_component_init(void);
void xnubsd_caps_component_fini(void);
void xnubsd_caps_fill_host_caps(struct xnubsd_fki_host_caps *caps);

int xnubsd_pauth_component_init(void);
void xnubsd_pauth_component_fini(void);

int xnubsd_pauth_domain_component_init(void);
int xnubsd_pauth_domain_component_fini(void);

#endif /* _XNUBSD_FKI_INTERNAL_H_ */
