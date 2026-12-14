/* openbsd task and taskq on netbsd one kthread pool per queue see nbsd_task.c */
#ifndef _NBSD_SYS_TASK_H_
#define _NBSD_SYS_TASK_H_

#include <sys/queue.h>

struct taskq;

struct task {
	TAILQ_ENTRY(task) t_entry;
	void		(*t_func)(void *);
	void		*t_arg;
	unsigned int	t_flags;
};
#define TASK_ONQUEUE	1

#define TASKQ_MPSAFE	(1 << 0)

#define TASK_INITIALIZER(_f, _a) { { NULL, NULL }, (_f), (_a), 0 }

extern struct taskq *const systq;
extern struct taskq *const systqmp;

struct taskq	*taskq_create(const char *, unsigned int, int, unsigned int);
void		 taskq_destroy(struct taskq *);
void		 taskq_barrier(struct taskq *);

void		 task_set(struct task *, void (*)(void *), void *);
int		 task_add(struct taskq *, struct task *);
int		 task_del(struct taskq *, struct task *);
#define task_pending(t)	((t)->t_flags & TASK_ONQUEUE)

#endif
