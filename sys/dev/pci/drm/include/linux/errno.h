/* Public domain. */

#ifndef _LINUX_ERRNO_H
#define _LINUX_ERRNO_H

#include <sys/errno.h>

#define ERESTARTSYS	EINTR
#ifndef ETIME
#define ETIME		ETIMEDOUT
#endif
#ifndef EREMOTEIO
#define EREMOTEIO	EIO
#endif
#ifndef ENOTSUPP
#define ENOTSUPP	ENOTSUP
#endif
#ifndef ENODATA
#define ENODATA		ENOTSUP
#endif
#define ECHRNG		EINVAL
#define EHWPOISON	EIO
#define ENOPKG		ENOENT
#ifndef EMULTIHOP
#define EMULTIHOP	EIPSEC
#endif
#define EBADSLT		EINVAL
#define ENOKEY		ENOENT
#define EPROBE_DEFER	EAGAIN
#ifndef ENOLINK
#define ENOLINK		EIO
#endif
#define EREMCHG		EPROTO
#define EBADRQC		EINVAL

#endif
