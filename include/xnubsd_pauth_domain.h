/*
 * Opaque XNU PAC key-domain storage API.
 *
 * The API allocates key material only. It does not install keys into
 * architectural registers and must not be mistaken for key isolation.
 * Callers must hold an xnubsd_fki provider reference from before create()
 * until after destroy(); this keeps the provider's internal lock alive.
 */
#ifndef _XNUBSD_PAUTH_DOMAIN_H_
#define _XNUBSD_PAUTH_DOMAIN_H_

struct xnubsd_pauth_domain;

int xnubsd_pauth_domain_create(struct xnubsd_pauth_domain **result);
void xnubsd_pauth_domain_destroy(struct xnubsd_pauth_domain *domain);

#endif /* _XNUBSD_PAUTH_DOMAIN_H_ */
