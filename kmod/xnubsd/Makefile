KMOD=	xnubsd
SRCS=	xnubsd.c \
	xnubsd_physmem.c \
	xnubsd_arm64_pmap.c \
	xnubsd_arm64_tlbi.c \
	xnubsd_arm64_pt.c
CFLAGS+=	-I${.CURDIR}/../../include

.include <bsd.kmod.mk>
