/* Public domain. */

#ifndef _LINUX_SCHED_SIGNAL_H
#define _LINUX_SCHED_SIGNAL_H

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/signalvar.h>
#include <linux/sched/task.h>

#define signal_pending_state(s, x) \
    ((s) & TASK_INTERRUPTIBLE ? sigispending(curlwp, 0) : 0)
#define signal_pending(y) sigispending(curlwp, 0)

#endif
