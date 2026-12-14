/*
 * openbsd locking and sleep stuff for the drm port on netbsd
 * struct mutex that inits on first use struct rwlock that can sleep and the
 * sleep_setup sleep_finish wakeup_proc trio that the linux task
 * state emulation uses set_current_state schedule wake_up_process
 */
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/atomic.h>
#include <sys/mutex.h>
#include <sys/condvar.h>
#include <sys/lwp.h>
#include <sys/proc.h>

int nowake;

void
nbsd_mtx_lazyinit(struct mutex *m)
{
	if (atomic_cas_uint(&m->mtx_state, 0, 1) == 0) {
		mtx_init(m, m->mtx_ipl);	/* sets mtx_state to 2 */
		membar_release();
		return;
	}
	while (m->mtx_state != 2)
		__asm volatile("pause" ::: "memory");
	membar_acquire();
}

/* ---- rwlock ---- */

static void
orw_ready(struct rwlock *rwl)
{
	if (__predict_true(rwl->rwl_state == 2))
		return;
	if (atomic_cas_uint(&rwl->rwl_state, 0, 1) == 0) {
		mutex_init(&rwl->rwl_lk, MUTEX_DEFAULT, IPL_NONE);
		cv_init(&rwl->rwl_cv, rwl->rwl_name ? rwl->rwl_name : "drmrw");
		rwl->rwl_owner = NULL;
		rwl->rwl_readers = 0;
		membar_release();
		rwl->rwl_state = 2;
		return;
	}
	while (rwl->rwl_state != 2)
		__asm volatile("pause" ::: "memory");
	membar_acquire();
}

void
orw_init_flags(struct rwlock *rwl, const char *name, int flags)
{
	rwl->rwl_name = name;
	rwl->rwl_state = 0;
	orw_ready(rwl);
}

/* take the lock while holding rwl_lk */
static int
orw_take(struct rwlock *rwl, int flags)
{
	int error;

	if ((flags & RW_OPMASK) == RW_WRITE) {
		while (rwl->rwl_owner != NULL || rwl->rwl_readers > 0) {
			if (rwl->rwl_owner == curlwp)
				panic("rwlock %s: recursive write", rwl->rwl_name);
			if (flags & RW_NOSLEEP)
				return EBUSY;
			if (flags & RW_INTR) {
				error = cv_wait_sig(&rwl->rwl_cv, &rwl->rwl_lk);
				if (error)
					return error;
			} else
				cv_wait(&rwl->rwl_cv, &rwl->rwl_lk);
		}
		rwl->rwl_owner = curlwp;
	} else {
		while (rwl->rwl_owner != NULL) {
			if (flags & RW_NOSLEEP)
				return EBUSY;
			if (flags & RW_INTR) {
				error = cv_wait_sig(&rwl->rwl_cv, &rwl->rwl_lk);
				if (error)
					return error;
			} else
				cv_wait(&rwl->rwl_cv, &rwl->rwl_lk);
		}
		rwl->rwl_readers++;
	}
	return 0;
}

static void
orw_drop(struct rwlock *rwl)
{
	if (rwl->rwl_owner == curlwp)
		rwl->rwl_owner = NULL;
	else {
		KASSERTMSG(rwl->rwl_readers > 0, "rwlock %s: not held", rwl->rwl_name);
		rwl->rwl_readers--;
	}
	cv_broadcast(&rwl->rwl_cv);
}

int
orw_enter(struct rwlock *rwl, int flags)
{
	int error;

	orw_ready(rwl);
	if ((flags & RW_NOSLEEP) == 0)
		ASSERT_SLEEPABLE();
	mutex_enter(&rwl->rwl_lk);
	error = orw_take(rwl, flags);
	mutex_exit(&rwl->rwl_lk);
	return error;
}

void
orw_exit(struct rwlock *rwl)
{
	mutex_enter(&rwl->rwl_lk);
	orw_drop(rwl);
	mutex_exit(&rwl->rwl_lk);
}

int
orw_status(struct rwlock *rwl)
{
	if (rwl->rwl_state != 2)
		return 0;
	if (rwl->rwl_owner == curlwp)
		return RW_WRITE;
	if (rwl->rwl_owner != NULL)
		return RW_WRITE_OTHER;
	if (rwl->rwl_readers > 0)
		return RW_READ;
	return 0;
}

int
rwsleep_nsec(const volatile void *ident, struct rwlock *rwl, int prio,
    const char *wmesg, uint64_t nsecs)
{
	int write, error, error2;

	mutex_enter(&rwl->rwl_lk);
	write = rwl->rwl_owner == curlwp;
	orw_drop(rwl);
	/* mtsleep drops rwl_lk atomically when it goes to sleep on ident */
	error = mtsleep(ident, prio & ~PNORELOCK, wmesg,
	    nbsd_nsec2ticks(nsecs), &rwl->rwl_lk);
	if ((prio & PNORELOCK) == 0) {
		error2 = orw_take(rwl, write ? RW_WRITE : RW_READ);
		KASSERT(error2 == 0);
	}
	mutex_exit(&rwl->rwl_lk);
	return error;
}

/* ---- sleep queue for linux task states ---- */

/*
 * a thread that called sleep_setup owns a slot until sleep_finish or
 * nbsd_unsleep wakeup_proc marks the slot woken so a wakeup that
 * comes between setup and finish doesnt get lost
 */
#define NSLEEPERS	1024	/* threads sleeping in drm at the same time */

struct sleeper {
	struct lwp	*s_lwp;
	int		s_woken;
	int		s_prio;
	const char	*s_wmesg;
	kcondvar_t	s_cv;
};

static struct sleeper sleepers[NSLEEPERS];
static kmutex_t sleepers_lock;
static int sleepers_ready;

static void
sleepers_init(void)
{
	static volatile unsigned int state;
	int i;

	if (__predict_true(sleepers_ready))
		return;
	if (atomic_cas_uint(&state, 0, 1) == 0) {
		mutex_init(&sleepers_lock, MUTEX_DEFAULT, IPL_SCHED);
		for (i = 0; i < NSLEEPERS; i++)
			cv_init(&sleepers[i].s_cv, "drmslp");
		membar_release();
		sleepers_ready = 1;
		return;
	}
	while (!sleepers_ready)
		__asm volatile("pause" ::: "memory");
	membar_acquire();
}

static struct sleeper *
sleeper_find(struct lwp *l)
{
	unsigned int h = ((uintptr_t)l >> 6) % NSLEEPERS, i;

	for (i = 0; i < NSLEEPERS; i++) {
		struct sleeper *s = &sleepers[(h + i) % NSLEEPERS];
		if (s->s_lwp == l)
			return s;
	}
	return NULL;
}

static struct sleeper *
sleeper_alloc(struct lwp *l)
{
	unsigned int h = ((uintptr_t)l >> 6) % NSLEEPERS, i;

	for (i = 0; i < NSLEEPERS; i++) {
		struct sleeper *s = &sleepers[(h + i) % NSLEEPERS];
		if (s->s_lwp == NULL) {
			s->s_lwp = l;
			return s;
		}
	}
	panic("drm: more than %d sleeping threads", NSLEEPERS);
}

void
sleep_setup(const volatile void *ident, int prio, const char *wmesg)
{
	struct sleeper *s;

	sleepers_init();
	mutex_spin_enter(&sleepers_lock);
	if ((s = sleeper_find(curlwp)) == NULL)
		s = sleeper_alloc(curlwp);
	s->s_woken = 0;
	s->s_prio = prio;
	s->s_wmesg = wmesg;
	mutex_spin_exit(&sleepers_lock);
}

/*
 * sleep if do_sleep until woken or the timeout or a signal if the
 * prio given to sleep_setup has PCATCH returns 0 EWOULDBLOCK EINTR
 * or ERESTART like openbsd
 */
int
sleep_finish(uint64_t nsecs, int do_sleep)
{
	struct sleeper *s;
	int error = 0, timo = nbsd_nsec2ticks(nsecs);

	sleepers_init();
	mutex_spin_enter(&sleepers_lock);
	s = sleeper_find(curlwp);
	if (s == NULL) {		/* already runnable */
		mutex_spin_exit(&sleepers_lock);
		return 0;
	}
	if (do_sleep && !s->s_woken) {
		if (nsecs == 0)
			error = EWOULDBLOCK;
		else if (s->s_prio & PCATCH)
			error = cv_timedwait_sig(&s->s_cv, &sleepers_lock, timo);
		else
			error = cv_timedwait(&s->s_cv, &sleepers_lock, timo);
	}
	s->s_lwp = NULL;
	mutex_spin_exit(&sleepers_lock);
	return error;
}

int
nbsd_sleeping(struct lwp *l)
{
	int r;

	sleepers_init();
	mutex_spin_enter(&sleepers_lock);
	r = sleeper_find(l) != NULL;
	mutex_spin_exit(&sleepers_lock);
	return r;
}

void
nbsd_unsleep(struct lwp *l)
{
	struct sleeper *s;

	sleepers_init();
	mutex_spin_enter(&sleepers_lock);
	if ((s = sleeper_find(l)) != NULL)
		s->s_lwp = NULL;
	mutex_spin_exit(&sleepers_lock);
}

/*
 * returns 1 if l was set up to sleep and is woken now like openbsd
 * wakeup_proc it also has to wake l when it sleeps in msleep tsleep with
 * itself as the ident dma_fence_default_wait schedule_timeout_* do that
 */
int
wakeup_proc(struct lwp *l)
{
	struct sleeper *s;
	int r = 0;

	sleepers_init();
	mutex_spin_enter(&sleepers_lock);
	if ((s = sleeper_find(l)) != NULL && !s->s_woken) {
		s->s_woken = 1;
		cv_broadcast(&s->s_cv);
		r = 1;
	}
	mutex_spin_exit(&sleepers_lock);
	wakeup(l);
	return r;
}
