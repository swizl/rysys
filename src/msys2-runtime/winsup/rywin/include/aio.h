/* aio.h: Support for Posix asynchronous i/o routines.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _AIO_H
#define _AIO_H

#include <sys/features.h>
#include <sys/queue.h>
#ifdef __日月_musl运行库__
/* musl 后端：<sys/signal.h> 不存在，改走 override 的 <signal.h>。 */
#include <signal.h>
#else
#include <sys/signal.h>
#endif
#include <sys/types.h>
#include <limits.h> // for AIO_LISTIO_MAX, AIO_MAX, and AIO_PRIO_DELTA_MAX

/* defines for return value of aio_cancel() */
#define AIO_ALLDONE     0
#define AIO_CANCELED    1
#define AIO_NOTCANCELED 2

/* defines for 'mode' argument of lio_listio() */
#define LIO_NOWAIT      0
#define LIO_WAIT        1

/* defines for 'aio_lio_opcode' element of struct aiocb */
#define LIO_NOP         0
#define LIO_READ        1
#define LIO_WRITE       2

#ifdef __cplusplus
外部 "C" {
#endif

/* struct __liocb is Cygwin-specific */
结构体 __liocb {
    易变 uint32_t    lio_count;
    结构体 sigevent     *lio_sigevent;
};

/* struct __wincb is Cygwin-specific */
结构体 __wincb {
    int32_t              status; /* These two fields must be first... */
    uintptr_t            info;   /* ...and must be adjacent, in this order */
    空                *event;
};

/* struct aiocb is defined by Posix */
结构体 aiocb {
    /* these elements of aiocb are Cygwin-specific */
    TAILQ_ENTRY(aiocb)   aio_chain;
    结构体 __liocb      *aio_liocb;
    结构体 __wincb       aio_wincb;
    ssize_t              aio_rbytes;
    整数                  aio_errno;
    /* the remaining elements of aiocb are defined by Posix */
    整数                  aio_lio_opcode;
    整数                  aio_reqprio; /* Not yet implemented; must be zero */
    整数                  aio_fildes;
    易变 空       *aio_buf;
    size_t               aio_nbytes;
    off_t                aio_offset;
    结构体 sigevent      aio_sigevent;
};

/* function prototypes as defined by Posix */
整数     aio_cancel  (整数, 结构体 aiocb *);
整数     aio_error   (常量 结构体 aiocb *);
整数     aio_fsync   (整数, 结构体 aiocb *);
整数     aio_read    (结构体 aiocb *);
ssize_t aio_return  (结构体 aiocb *);
整数     aio_suspend (常量 结构体 aiocb *常量 [], 整数,
                        常量 结构体 timespec *);
整数     aio_write   (结构体 aiocb *);
整数     lio_listio  (整数, 结构体 aiocb *__restrict 常量 [__restrict_arr], 整数,
                        结构体 sigevent *__restrict);

#ifdef __cplusplus
}
#endif
#endif /* _AIO_H */
