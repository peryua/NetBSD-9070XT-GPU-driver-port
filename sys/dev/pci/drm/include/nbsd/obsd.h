/*
 * openbsd kernel api that the openbsd drm amdgpu code uses but done on
 * netbsd its force included with -include into every file of the port so the
 * openbsd code can keep calling mtx_enter rw_enter_write
 * msleep_nsec malloc with M_DRM task_add and all that
 *
 * openbsd names that clash with different netbsd functions got renamed
 * in the port sources rw_enter rw_exit rw_init and so on became orw_*
 */
#ifndef _NBSD_OBSD_H_
#define _NBSD_OBSD_H_

#include <sys/param.h>
#include <sys/types.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/proc.h>
#include <sys/lwp.h>
#include <sys/sched.h>
#include <sys/mutex.h>
#include <sys/rwlock.h>
#include <sys/condvar.h>
#include <sys/atomic.h>
#include <sys/kmem.h>
#include <sys/malloc.h>
#include <sys/device.h>
#include <sys/device_impl.h>
#include <sys/endian.h>
#include <sys/bitops.h>
#include <sys/cprng.h>
#include <sys/kauth.h>
#include <sys/intr.h>
#include <sys/pmf.h>
#include <sys/file.h>
#include <sys/filedesc.h>
#include <sys/time.h>
#include <sys/timetc.h>
#include <ddb/db_active.h>
#include <uvm/uvm_extern.h>
#include <uvm/uvm_page.h>
#include <x86/cpuvar.h>
#include <x86/specialreg.h>
#include <x86/cputypes.h>
#include <x86/fpu.h>
#include <sys/reboot.h>
#include <sys/task.h>
#include <sys/timeout.h>
#include <uvm/uvm.h>
#include <uvm/uvm_fault.h>
#include <uvm/uvm_fault_i.h>
#include <sys/select.h>

/* sys/ioctl_compat.h old tty flag names clash with amdgpu enums */
#include <sys/ioctl.h>
#undef TANDEM
#undef CBREAK
#undef LCASE
#undef CRMOD
#undef RAW
#undef ODDP
#undef EVENP
#undef ANYP
#undef NLDELAY
#undef NL0
#undef NL1
#undef NL2
#undef NL3
#undef TBDELAY
#undef TAB0
#undef TAB1
#undef TAB2
#undef XTABS
#undef CRDELAY
#undef CR0
#undef CR1
#undef CR2
#undef CR3
#undef VTDELAY
#undef FF0
#undef FF1
#undef BSDELAY
#undef BS0
#undef BS1
#undef ALLDELAY
#undef CRTBS
#undef PRTERA
#undef CRTERA
#undef TILDE
#undef LITOUT
#undef NOHANG
#undef L001000
#undef CRTKIL
#undef PASS8
#undef CTLECH

/* ---- time ---- */
#define INFSLP			UINT64_MAX
#define SEC_TO_NSEC(s)		((uint64_t)(s) * 1000000000ULL)
#define MSEC_TO_NSEC(ms)	((uint64_t)(ms) * 1000000ULL)
#define USEC_TO_NSEC(us)	((uint64_t)(us) * 1000ULL)
#define TIMESPEC_TO_NSEC(ts)	timespec2ns(ts)
#define gettime()		((time_t)time_second)
#define getuptime()		((time_t)time_uptime)

static inline uint64_t
nsecuptime(void)
{
	struct timespec ts;

	nanouptime(&ts);
	return timespec2ns(&ts);
}

static inline uint64_t
getnsecuptime(void)
{
	struct timespec ts;

	getnanouptime(&ts);
	return timespec2ns(&ts);
}

/* nanoseconds to ticks for tsleep mtsleep 0 means forever there */
static inline int
nbsd_nsec2ticks(uint64_t ns)
{
	uint64_t t;

	if (ns == INFSLP)
		return 0;
	t = (ns / 1000) * hz / 1000000 + 1;
	return t > INT_MAX ? INT_MAX : (int)t;
}

/* ---- mutex openbsd struct mutex is a spin kmutex ---- */
struct mutex {
	kmutex_t		mtx_lock;
	int			mtx_ipl;
	volatile unsigned int	mtx_state;	/* 0 none 1 busy 2 ready */
};

/* openbsd static initializer the kmutex gets set up on first use */
#define MUTEX_INITIALIZER(ipl)	{ .mtx_ipl = (ipl), .mtx_state = 0 }

void	nbsd_mtx_lazyinit(struct mutex *);

static inline void
mtx_init(struct mutex *m, int ipl)
{
	/* spin mutexes like openbsd IPL_NONE ones too since nobody sleeps holding them */
	mutex_init(&m->mtx_lock, MUTEX_DEFAULT,
	    ipl >= IPL_HIGH ? IPL_HIGH : IPL_VM);
	m->mtx_ipl = ipl;
	m->mtx_state = 2;
}
#define mtx_init_flags(m, ipl, name, flags)	mtx_init(m, ipl)

static inline kmutex_t *
nbsd_mtx(struct mutex *m)
{
	if (__predict_false(m->mtx_state != 2))
		nbsd_mtx_lazyinit(m);
	return &m->mtx_lock;
}

#define mtx_enter(m)		mutex_enter(nbsd_mtx(m))
#define mtx_enter_try(m)	mutex_tryenter(nbsd_mtx(m))
#define mtx_leave(m)		mutex_exit(&(m)->mtx_lock)
#define mtx_owned(m)		((m)->mtx_state == 2 && mutex_owned(&(m)->mtx_lock))
#define MUTEX_ASSERT_LOCKED(m)	KASSERT(mtx_owned(m))
#define MUTEX_ASSERT_UNLOCKED(m) KASSERT(!mtx_owned(m))

#define msleep(ident, m, prio, wmesg, timo) \
	mtsleep((ident), (prio), (wmesg), (timo), nbsd_mtx(m))
#define msleep_nsec(ident, m, prio, wmesg, ns) \
	mtsleep((ident), (prio), (wmesg), nbsd_nsec2ticks(ns), nbsd_mtx(m))
#define tsleep_nsec(ident, prio, wmesg, ns) \
	tsleep((ident), (prio), (wmesg), nbsd_nsec2ticks(ns))
/* lazy fix wakes every sleeper on ident openbsd callers loop on their condition anyway */
#define wakeup_one(ident)	wakeup(ident)
extern int nowake;

/* ---- rwlock openbsd struct rwlock aka linux mutex can sleep ---- */
struct rwlock {
	kmutex_t		rwl_lk;
	kcondvar_t		rwl_cv;
	struct lwp		*rwl_owner;	/* writer */
	unsigned int		rwl_readers;
	const char		*rwl_name;
	volatile unsigned int	rwl_state;	/* 0 none 1 busy 2 ready */
};

#define RWLOCK_INITIALIZER(name)	{ .rwl_name = (name), .rwl_state = 0 }

#define RW_WRITE		0x0001UL
#define RW_READ			0x0002UL
#define RW_DOWNGRADE		0x0004UL
#define RW_OPMASK		0x0007UL
#define RW_INTR			0x0010UL
#define RW_SLEEPFAIL		0x0020UL
#define RW_NOSLEEP		0x0040UL
#define RW_RECURSEFAIL		0x0080UL
#define RW_DUPOK		0x0100UL
#define RW_WRITE_OTHER		0x0100UL	/* orw_status another lwp is writing */

void	orw_init_flags(struct rwlock *, const char *, int);
#define orw_init(rwl, name)	orw_init_flags((rwl), (name), 0)
int	orw_enter(struct rwlock *, int);
void	orw_exit(struct rwlock *);
int	orw_status(struct rwlock *);
#define orw_enter_write(rwl)	((void)orw_enter((rwl), RW_WRITE))
#define orw_enter_read(rwl)	((void)orw_enter((rwl), RW_READ))
#define orw_exit_write(rwl)	orw_exit(rwl)
#define orw_exit_read(rwl)	orw_exit(rwl)
#define rw_assert_wrlock(rwl)	KASSERT(orw_status(rwl) == RW_WRITE)
#define rw_assert_unlocked(rwl)	KASSERT(orw_status(rwl) == 0)
int	rwsleep_nsec(const volatile void *, struct rwlock *, int, const char *,
	    uint64_t);

/* ---- openbsd sleep queue for linux task states see nbsd_sched.c ---- */
void	sleep_setup(const volatile void *, int, const char *);
int	sleep_finish(uint64_t, int);
int	nbsd_sleeping(struct lwp *);
void	nbsd_unsleep(struct lwp *);
int	wakeup_proc(struct lwp *);

/* ---- malloc with the openbsd free that takes addr type size ---- */
#define M_DRM			0
#ifndef M_DEVBUF
#define M_DEVBUF		0
#endif
#ifndef M_TEMP
#define M_TEMP			0
#endif
#define M_CANFAIL		0
#undef malloc
#undef free
/* functions not macros cuz drm has free and malloc members */
static inline void *
malloc(size_t size, int type, int flags)
{
	return kern_malloc(size, flags);
}

static inline void
free(void *addr, int type, size_t size)
{
	if (addr != NULL)
		kern_free(addr);
}

static inline void *
mallocarray(size_t n, size_t size, int type, int flags)
{
	if (size != 0 && n > SIZE_MAX / size)
		return NULL;
	return kern_malloc(n * size, flags);
}

/* ---- byte order bits ---- */
#define lemtoh16(p)	le16toh(*(const volatile uint16_t *)(p))
#define lemtoh32(p)	le32toh(*(const volatile uint32_t *)(p))
#define lemtoh64(p)	le64toh(*(const volatile uint64_t *)(p))
#define htolem16(p, v)	(*(volatile uint16_t *)(p) = htole16(v))
#define htolem32(p, v)	(*(volatile uint32_t *)(p) = htole32(v))
#define htolem64(p, v)	(*(volatile uint64_t *)(p) = htole64(v))
#define bemtoh16(p)	be16toh(*(const volatile uint16_t *)(p))
#define bemtoh32(p)	be32toh(*(const volatile uint32_t *)(p))
#define bemtoh64(p)	be64toh(*(const volatile uint64_t *)(p))
#define betoh16(x)	be16toh(x)
#define betoh32(x)	be32toh(x)
#define betoh64(x)	be64toh(x)
#define letoh16(x)	le16toh(x)
#define letoh32(x)	le32toh(x)
#define letoh64(x)	le64toh(x)
#define flsl(x)		fls64((uint64_t)(x))

/* ---- atomics with openbsd names ---- */
#define atomic_setbits_int(p, b)	atomic_or_uint((volatile unsigned int *)(p), (b))
#define atomic_clearbits_int(p, b)	atomic_and_uint((volatile unsigned int *)(p), ~(unsigned int)(b))
#define atomic_inc_int(p)		atomic_inc_uint((volatile unsigned int *)(p))
#define atomic_dec_int(p)		atomic_dec_uint((volatile unsigned int *)(p))
#define atomic_inc_int_nv(p)		atomic_inc_uint_nv((volatile unsigned int *)(p))
#define atomic_dec_int_nv(p)		atomic_dec_uint_nv((volatile unsigned int *)(p))
#define atomic_sub_int(p, v)		atomic_add_int((volatile unsigned int *)(p), -(int)(v))
#define atomic_add_int_nv(p, v)		atomic_add_int_nv((volatile unsigned int *)(p), (v))
#define atomic_sub_int_nv(p, v)		atomic_add_int_nv((volatile unsigned int *)(p), -(int)(v))
#define atomic_inc_long(p)		atomic_inc_ulong((volatile unsigned long *)(p))
#define atomic_dec_long(p)		atomic_dec_ulong((volatile unsigned long *)(p))
#define atomic_inc_long_nv(p)		atomic_inc_ulong_nv((volatile unsigned long *)(p))
#define atomic_dec_long_nv(p)		atomic_dec_ulong_nv((volatile unsigned long *)(p))
#define atomic_sub_long(p, v)		atomic_add_long((volatile unsigned long *)(p), -(long)(v))
#define atomic_sub_long_nv(p, v)	atomic_add_long_nv((volatile unsigned long *)(p), -(long)(v))
#define atomic_inc_sint_nv(p)		((int)atomic_inc_uint_nv((volatile unsigned int *)(p)))
#define atomic_dec_sint_nv(p)		((int)atomic_dec_uint_nv((volatile unsigned int *)(p)))
#define __membar(x)			__asm volatile(x ::: "memory")

/* ---- random ---- */
#define arc4random()		cprng_fast32()
#define arc4random_buf(b, n)	cprng_fast((b), (n))
/* lazy fix modulo bias doesnt matter for what drm uses it for jitter ids */
#define arc4random_uniform(n)	(cprng_fast32() % (n))

/* ---- scheduler misc ---- */
#define CPU_BUSY_CYCLE()	__asm volatile("pause" ::: "memory")
#define sched_pause(f)		preempt_point()
#define assertwaitok()		ASSERT_SLEEPABLE()
#define suser(l)		(kauth_cred_geteuid((l)->l_cred) == 0 ? 0 : EPERM)

/* ---- uvm ---- */
typedef struct vm_page *vm_page_t;
/* pgprot_t holds netbsd pmap_enter pmap_kenter_pa cache flags */
#define PMAP_WC		PMAP_WRITE_COMBINE
#define PMAP_DEVICE	0
#define PROT_READ	VM_PROT_READ
#define PROT_WRITE	VM_PROT_WRITE
#define PROT_EXEC	VM_PROT_EXECUTE
#define PROT_NONE	VM_PROT_NONE
typedef char *caddr_t;

/* openbsd ipls that netbsd doesnt have */
#ifndef IPL_TTY
#define IPL_TTY		IPL_VM
#endif
#ifndef IPL_BIO
#define IPL_BIO		IPL_VM
#endif
#ifndef IPL_NET
#define IPL_NET		IPL_VM
#endif
#ifndef IPL_MPFLOOR
#define IPL_MPFLOOR	IPL_VM
#endif

/* openbsd pcireg.h ppbreg.h names its hardware constants */
#define PCI_PCIE_XCAP		0x00
#define PCI_PCIE_XCAP_VER(x)	(((x) >> 16) & 0x0f)
#define PCI_PCIE_LCAP		0x0c
#define PCI_PCIE_LCSR		0x10
#define PCI_PCIE_LCSR_ASPM_L0S	0x00000001
#define PCI_PCIE_LCSR_ASPM_L1	0x00000002
#define PCI_PCIE_LCAP2		0x2c
#define PCI_PCIE_ECAP		0x100
#define PCI_PCIE_ECAP_ID(x)	((x) & 0xffff)
#define PCI_PCIE_ECAP_NEXT(x)	(((x) >> 20) & 0xffc)
#define PPB_REG_BRIDGECONTROL	0x3c
#define PPB_BC_VGA_ENABLE	(1U << (3 + 16))
#define PCI_VENDOR_RCC		0x1166	/* serverworks */

#define READ_ONCE(x) ({							\
	typeof(x) __tmp = *(volatile typeof(x) *)&(x);			\
	membar_datadep_consumer();					\
	__tmp;								\
})
#define WRITE_ONCE(x, val) ({						\
	typeof(x) __tmp = (val);					\
	*(volatile typeof(x) *)&(x) = __tmp;				\
	__tmp;								\
})

static inline void
NSEC_TO_TIMESPEC(uint64_t ns, struct timespec *ts)
{
	ts->tv_sec = ns / 1000000000L;
	ts->tv_nsec = ns % 1000000000L;
}

/* kernel virtual address to its vm_page */
static inline struct vm_page *
uvm_atopg(vaddr_t va)
{
	paddr_t pa;

	if (!pmap_extract(pmap_kernel(), va, &pa))
		return NULL;
	return PHYS_TO_VM_PAGE(pa);
}

/* netbsd x86 picks 64 bit dma by the tag pa_dmat64 not by a map flag */
#define BUS_DMA_64BIT	0
#define nitems(a)	__arraycount(a)

typedef int vm_fault_t;		/* openbsd uvm fault type or linux VM_FAULT_* code */
#define RWL_NOWITNESS	0
#define RWL_DUPOK	0
/* netbsd has no EVFILT_DEVICE hotplug notes userland just rescans connectors */
#define NOTE_CHANGE	0
#define knote_locked(kl, hint)	((void)0)
#define fls(x)		fls32((uint32_t)(x))
#define reboot(howto)	cpu_reboot((howto), NULL)
#define fpu_kernel_enter()	fpu_kern_enter()
#define fpu_kernel_exit()	fpu_kern_leave()

static inline char *
strnstr(const char *s, const char *find, size_t slen)
{
	size_t len = strlen(find);

	if (len == 0)
		return __UNCONST(s);
	for (; slen >= len && *s != '\0'; s++, slen--)
		if (*s == *find && strncmp(s, find, len) == 0)
			return __UNCONST(s);
	return NULL;
}

#define swap16(x)	bswap16(x)
#define swap32(x)	bswap32(x)
#define swap64(x)	bswap64(x)
#define BUS_DMA_ZERO	0	/* netbsd bus_dmamem_alloc doesnt zero so callers memset */
#define USEC_TO_TIMEVAL(us, tv) do {				\
	(tv)->tv_sec = (us) / 1000000;				\
	(tv)->tv_usec = (us) % 1000000;				\
} while (0)
#define wbinvd_on_all_cpus()	wbinvd()
#define CPUID_LEAF(leaf, sub, a, b, c, d)	do {		\
	u_int __r[4];						\
	x86_cpuid2((leaf), (sub), __r);				\
	(a) = __r[0]; (b) = __r[1]; (c) = __r[2]; (d) = __r[3];	\
} while (0)
#define PCI_PRIBUS_1		0x18	/* bridge bus number register */
#define PCI_CLASS_ACCELERATOR	PCI_CLASS_ACCEL
#define PCI_ROM_REG		PCI_MAPREG_ROM
#define PCI_ROM_ENABLE		PCI_MAPREG_ROM_ENABLE
#define PCI_ROM_ADDR(r)		PCI_MAPREG_ROM_ADDR(r)
#define PCI_ROM_SIZE(r)		(PCI_ROM_ADDR(r) & -PCI_ROM_ADDR(r))

#define uvm_obj_wire(uobj, s, e, pl)	uvm_obj_wirepages((uobj), (s), (e), (pl))
#define uvm_obj_unwire(uobj, s, e)	uvm_obj_unwirepages((uobj), (s), (e))

/* openbsd kprintf format attribute */
#define __kprintf__	__printf__

#endif /* _NBSD_OBSD_H_ */
