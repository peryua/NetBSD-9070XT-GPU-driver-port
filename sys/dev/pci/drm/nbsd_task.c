/*
 * openbsd task queues for the drm port on netbsd kthreads
 * every queue has its own worker threads a fifo of tasks and a barrier
 */
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kmem.h>
#include <sys/kthread.h>
#include <sys/mutex.h>
#include <sys/condvar.h>
#include <sys/task.h>

struct taskq {
	kmutex_t		tq_lock;
	kcondvar_t		tq_cv;		/* new work or exit */
	kcondvar_t		tq_idle;	/* a task finished */
	TAILQ_HEAD(, task)	tq_list;
	const char		*tq_name;
	unsigned int		tq_nthreads;
	unsigned int		tq_running;	/* tasks running rn */
	unsigned int		tq_alive;	/* worker threads */
	uint64_t		tq_done;	/* tasks finished for barriers */
	int			tq_dying;
	int			tq_started;
};

static struct taskq systq_store = { .tq_name = "systq", .tq_nthreads = 1 };
static struct taskq systqmp_store = { .tq_name = "systqmp", .tq_nthreads = 1 };
struct taskq *const systq = &systq_store;
struct taskq *const systqmp = &systqmp_store;

static void
taskq_thread(void *arg)
{
	struct taskq *tq = arg;
	struct task *t;
	void (*fn)(void *);
	void *fa;

	mutex_enter(&tq->tq_lock);
	for (;;) {
		while ((t = TAILQ_FIRST(&tq->tq_list)) == NULL && !tq->tq_dying)
			cv_wait(&tq->tq_cv, &tq->tq_lock);
		if (t == NULL)
			break;
		TAILQ_REMOVE(&tq->tq_list, t, t_entry);
		t->t_flags &= ~TASK_ONQUEUE;
		fn = t->t_func;
		fa = t->t_arg;
		tq->tq_running++;
		mutex_exit(&tq->tq_lock);
		(*fn)(fa);	/* fn can free t or add it again */
		mutex_enter(&tq->tq_lock);
		tq->tq_running--;
		tq->tq_done++;
		cv_broadcast(&tq->tq_idle);
	}
	tq->tq_alive--;
	cv_broadcast(&tq->tq_idle);
	mutex_exit(&tq->tq_lock);
	kthread_exit(0);
}

static void
taskq_start(struct taskq *tq)
{
	unsigned int i;
	int error;

	mutex_init(&tq->tq_lock, MUTEX_DEFAULT, IPL_HIGH);
	cv_init(&tq->tq_cv, "taskq");
	cv_init(&tq->tq_idle, "taskqidl");
	TAILQ_INIT(&tq->tq_list);
	for (i = 0; i < tq->tq_nthreads; i++) {
		error = kthread_create(PRI_NONE, KTHREAD_MPSAFE, NULL,
		    taskq_thread, tq, NULL, "%s", tq->tq_name);
		if (error)
			panic("taskq %s: kthread_create: %d", tq->tq_name, error);
		tq->tq_alive++;
	}
	tq->tq_started = 1;
}

/* called once from the driver attach before any task gets queued */
void nbsd_taskq_init(void);
void
nbsd_taskq_init(void)
{
	if (!systq_store.tq_started)
		taskq_start(&systq_store);
	if (!systqmp_store.tq_started)
		taskq_start(&systqmp_store);
}

struct taskq *
taskq_create(const char *name, unsigned int nthreads, int ipl, unsigned int flags)
{
	struct taskq *tq = kmem_zalloc(sizeof(*tq), KM_SLEEP);

	tq->tq_name = name;
	tq->tq_nthreads = nthreads ? nthreads : 1;
	taskq_start(tq);
	return tq;
}

void
taskq_destroy(struct taskq *tq)
{
	mutex_enter(&tq->tq_lock);
	tq->tq_dying = 1;
	cv_broadcast(&tq->tq_cv);
	while (tq->tq_alive > 0)
		cv_wait(&tq->tq_idle, &tq->tq_lock);
	mutex_exit(&tq->tq_lock);
	cv_destroy(&tq->tq_cv);
	cv_destroy(&tq->tq_idle);
	mutex_destroy(&tq->tq_lock);
	kmem_free(tq, sizeof(*tq));
}

/*
 * wait until every task queued or running when this got called is done
 * lazy fix waits for the queue to drain completely so a task that keeps
 * adding itself again can delay the barrier its fine for drm flush cancel
 */
void
taskq_barrier(struct taskq *tq)
{
	mutex_enter(&tq->tq_lock);
	while (!TAILQ_EMPTY(&tq->tq_list) || tq->tq_running > 0)
		cv_wait(&tq->tq_idle, &tq->tq_lock);
	mutex_exit(&tq->tq_lock);
}

void
task_set(struct task *t, void (*fn)(void *), void *arg)
{
	t->t_func = fn;
	t->t_arg = arg;
	t->t_flags = 0;
}

int
task_add(struct taskq *tq, struct task *t)
{
	int added = 0;

	if (t->t_flags & TASK_ONQUEUE)
		return 0;
	mutex_enter(&tq->tq_lock);
	if (!(t->t_flags & TASK_ONQUEUE)) {
		t->t_flags |= TASK_ONQUEUE;
		TAILQ_INSERT_TAIL(&tq->tq_list, t, t_entry);
		cv_signal(&tq->tq_cv);
		added = 1;
	}
	mutex_exit(&tq->tq_lock);
	return added;
}

int
task_del(struct taskq *tq, struct task *t)
{
	int removed = 0;

	if (!(t->t_flags & TASK_ONQUEUE))
		return 0;
	mutex_enter(&tq->tq_lock);
	if (t->t_flags & TASK_ONQUEUE) {
		TAILQ_REMOVE(&tq->tq_list, t, t_entry);
		t->t_flags &= ~TASK_ONQUEUE;
		removed = 1;
	}
	mutex_exit(&tq->tq_lock);
	return removed;
}

/*
 * openbsd loadfirmware on netbsd firmload amdgpu/x.bin gets read
 * from /libdata/firmware/amdgpu/x.bin the buffer comes from malloc
 * cuz callers free it with free buf M_DEVBUF len
 */
#include <sys/malloc.h>
#include <dev/firmload.h>

int loadfirmware(const char *, u_char **, size_t *);

int
loadfirmware(const char *name, u_char **bufp, size_t *buflen)
{
	char drv[32];
	const char *img, *slash;
	firmware_handle_t fh;
	off_t size;
	u_char *buf;
	int error;

	slash = strchr(name, '/');
	if (slash == NULL || (size_t)(slash - name) >= sizeof(drv))
		return EINVAL;
	memcpy(drv, name, slash - name);
	drv[slash - name] = '\0';
	img = slash + 1;

	if ((error = firmware_open(drv, img, &fh)) != 0)
		return error;
	size = firmware_get_size(fh);
	if (size <= 0 || size > 64 * 1024 * 1024) {	/* biggest amdgpu blob is like 5 MB */
		firmware_close(fh);
		return EFBIG;
	}
	buf = kern_malloc(size, M_WAITOK);
	error = firmware_read(fh, 0, buf, size);
	firmware_close(fh);
	if (error) {
		kern_free(buf);
		return error;
	}
	*bufp = buf;
	*buflen = size;
	return 0;
}
