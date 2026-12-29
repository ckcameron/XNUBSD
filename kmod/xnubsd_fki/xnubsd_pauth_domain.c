/*
 * Inert XNU PAC key-domain storage, linked into xnubsd_fki.ko.
 *
 * Five architectural key pairs are stored: APIA, APIB, APDA, APDB, APGA.
 * This component does not install keys into CPU registers. A later reviewed
 * world switch must save host keys, install XNU keys, cover exceptions and
 * preemption, and restore host keys on every exit.
 */
#include <sys/param.h>
#include <sys/kernel.h>
#include <sys/malloc.h>
#include <sys/mutex.h>
#include <sys/random.h>
#include <sys/systm.h>

#include <xnubsd_pauth_domain.h>
#include "xnubsd_fki_internal.h"

#define XNUBSD_PAUTH_KEY_WORDS 10

struct xnubsd_pauth_domain {
	uint64_t key[XNUBSD_PAUTH_KEY_WORDS];
	TAILQ_ENTRY(xnubsd_pauth_domain) link;
};

static TAILQ_HEAD(, xnubsd_pauth_domain) domain_list =
    TAILQ_HEAD_INITIALIZER(domain_list);
/* Protects list/count; the caller holds the provider reference and
 * owns the domain pointer. There is no concurrent-use refcount here. */
static struct mtx domain_lock;
static u_int domain_count;
static bool domain_initialized;

int
xnubsd_pauth_domain_create(struct xnubsd_pauth_domain **result)
{
	struct xnubsd_pauth_domain *domain;

	if (result == NULL)
		return (EINVAL);
	*result = NULL;
	if (!domain_initialized)
		return (ENXIO);

	domain = malloc(sizeof(*domain), M_DEVBUF, M_WAITOK | M_ZERO);
	arc4random_buf(domain->key, sizeof(domain->key));

	mtx_lock(&domain_lock);
	TAILQ_INSERT_TAIL(&domain_list, domain, link);
	domain_count++;
	mtx_unlock(&domain_lock);

	*result = domain;
	return (0);
}

void
xnubsd_pauth_domain_destroy(struct xnubsd_pauth_domain *domain)
{
	if (domain == NULL || !domain_initialized)
		return;

	mtx_lock(&domain_lock);
	TAILQ_REMOVE(&domain_list, domain, link);
	domain_count--;
	mtx_unlock(&domain_lock);

	explicit_bzero(domain, sizeof(*domain));
	free(domain, M_DEVBUF);
}

int
xnubsd_pauth_domain_component_init(void)
{
	mtx_init(&domain_lock, "xnubsd PAC domains", NULL, MTX_DEF);
	domain_count = 0;
	domain_initialized = true;
	printf("xnubsd_fki: inert PAC key-domain storage initialized\n");
	return (0);
}

int
xnubsd_pauth_domain_component_fini(void)
{
	mtx_lock(&domain_lock);
	if (domain_count != 0) {
		mtx_unlock(&domain_lock);
		return (EBUSY);
	}
	domain_initialized = false;
	mtx_unlock(&domain_lock);
	mtx_destroy(&domain_lock);
	return (0);
}
