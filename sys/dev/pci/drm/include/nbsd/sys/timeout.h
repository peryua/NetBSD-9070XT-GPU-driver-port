/* openbsd timeout on top of netbsd callout */
#ifndef _NBSD_SYS_TIMEOUT_H_
#define _NBSD_SYS_TIMEOUT_H_

#include <sys/callout.h>
#include <sys/kernel.h>

struct timeout {
	callout_t	to_ch;
	void		(*to_func)(void *);
	void		*to_arg;
	int		to_init;
	int		to_time;	/* tick it fires at like openbsd */
};

static inline void
timeout_set(struct timeout *to, void (*fn)(void *), void *arg)
{
	if (to->to_init)
		callout_destroy(&to->to_ch);
	callout_init(&to->to_ch, CALLOUT_MPSAFE);
	callout_setfunc(&to->to_ch, fn, arg);
	to->to_func = fn;
	to->to_arg = arg;
	to->to_init = 1;
}

#define timeout_initialized(to)	((to)->to_init)
#define timeout_pending(to)	((to)->to_init && callout_pending(&(to)->to_ch))

/* returns 1 if the timeout wasnt pending already like openbsd */
static inline int
timeout_add(struct timeout *to, int t)
{
	int was = callout_pending(&to->to_ch);

	if (t <= 0)
		t = 1;
	to->to_time = getticks() + t;
	callout_schedule(&to->to_ch, t);
	return !was;
}

static inline int
timeout_add_nsec(struct timeout *to, uint64_t ns)
{
	uint64_t t = (ns * hz + 999999999ULL) / 1000000000ULL;

	return timeout_add(to, t > INT_MAX ? INT_MAX : (int)t);
}
#define timeout_add_usec(to, us)	timeout_add_nsec(to, (uint64_t)(us) * 1000)
#define timeout_add_msec(to, ms)	timeout_add_nsec(to, (uint64_t)(ms) * 1000000)
#define timeout_add_sec(to, s)		timeout_add_nsec(to, (uint64_t)(s) * 1000000000)

static inline int
timeout_del(struct timeout *to)
{
	int was;

	if (!to->to_init)
		return 0;
	was = callout_pending(&to->to_ch);
	callout_stop(&to->to_ch);
	return was;
}

/* like timeout_del but also waits for a running handler to finish */
static inline int
timeout_del_barrier(struct timeout *to)
{
	int was;

	if (!to->to_init)
		return 0;
	was = callout_pending(&to->to_ch);
	callout_halt(&to->to_ch, NULL);
	return was;
}

#endif
