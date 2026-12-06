/*
 * Separate XNU PAC key-domain storage.
 *
 * ARMv8.3-A defines five architecturally distinct key pairs: APIA, APIB,
 * APDA, APDB, and APGA. We store the raw 128-bit values as two 64-bit words
 * per key. This module intentionally does not write APIAKey*, APDAKey*, or
 * any other privileged key register.
 *
 * Security boundary: a stored key set is inert until a separately reviewed
 * CPU transition path saves the host keys, installs these keys, handles
 * exceptions/preemption, and restores the host keys on every exit path.
 */
#include <sys/param.h>
#include <sys/kernel.h>
#include <sys/malloc.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/random.h>
#include <sys/systm.h>

#include <xnubsd_pauth_domain.h>

#ifndef __aarch64__
#error "XNUBSD supports AArch64/arm64 only"
#endif

#define XNUBSD_PAUTH_KEY_WORDS 10

struct xnubsd_pauth_domain {
	uint64_t key[XNUBSD_PAUTH_KEY_WORDS];
	TAILQ_ENTRY(xnubsd_pauth_domain) link;
};

static TAILQ_HEAD(, xnubsd_pauth_domain) domain_list =
    TAILQ_HEAD_INITIALIZER(domain_list);
static struct mtx domain_lock;
static u_int domain_count;

int
xnubsd_pauth_domain_create(struct xnubsd_pauth_domain **result)
{
	struct xnubsd_pauth_domain *domain;

	if (result == NULL)
		return (EINVAL);
	*result = NULL;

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
	if (domain == NULL)
		return;

	mtx_lock(&domain_lock);
	TAILQ_REMOVE(&domain_list, domain, link);
	domain_count--;
	mtx_unlock(&domain_lock);

	explicit_bzero(domain, sizeof(*domain));
	free(domain, M_DEVBUF);
}

static int
xnubsd_pauth_domain_modevent(module_t module, int event, void *arg)
{
	(void)module;
	(void)arg;

	switch (event) {
	case MOD_LOAD:
		mtx_init(&domain_lock, "xnubsd PAC domains", NULL, MTX_DEF);
		domain_count = 0;
		printf("xnubsd_pauth_domain: inert key storage initialized\n");
		return (0);
	case MOD_UNLOAD:
		mtx_lock(&domain_lock);
		if (domain_count != 0) {
			mtx_unlock(&domain_lock);
			return (EBUSY);
		}
		mtx_unlock(&domain_lock);
		mtx_destroy(&domain_lock);
		return (0);
	default:
		return (EOPNOTSUPP);
	}
}

static moduledata_t xnubsd_pauth_domain_mod = {
	"xnubsd_pauth_domain",
	xnubsd_pauth_domain_modevent,
	NULL
};
DECLARE_MODULE(xnubsd_pauth_domain, xnubsd_pauth_domain_mod,
    SI_SUB_DRIVERS, SI_ORDER_MIDDLE);
MODULE_VERSION(xnubsd_pauth_domain, 1);
