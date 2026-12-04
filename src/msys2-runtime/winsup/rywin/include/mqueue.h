/* mqueue.h: POSIX message queue interface

   This file is part of Cygwin.

   This software is a copyrighted work licensed under the terms of the
   Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
   details. */

#include <time.h>
#include <sys/types.h>
#include <sys/signal.h>
#include <sys/cdefs.h>

#ifndef _MQUEUE_H
#define _MQUEUE_H

__BEGIN_DECLS

类型定义 intptr_t mqd_t;

结构体 mq_attr {
  长整型  mq_flags;	/* Message queue flags */
  长整型  mq_maxmsg;	/* Max number of messages in queue */
  长整型  mq_msgsize;	/* Max message size */
  长整型  mq_curmsgs;	/* Current number of messages in queue */
};

整数     mq_close (mqd_t);
整数     mq_getattr (mqd_t, 结构体 mq_attr *);
整数     mq_notify (mqd_t, 常量 结构体 sigevent *);
mqd_t   mq_open (常量 字符 *, 整数, ...);
ssize_t mq_receive (mqd_t, 字符 *, size_t, 无符号 整数 *);
整数     mq_send (mqd_t, 常量 字符 *, size_t, 无符号 整数);
整数     mq_setattr (mqd_t, 常量 结构体 mq_attr *, 结构体 mq_attr *);
ssize_t mq_timedreceive (mqd_t, 字符 *, size_t, 无符号 整数 *,
			 常量 结构体 timespec *);
整数     mq_timedsend (mqd_t, 常量 字符 *, size_t, 无符号 整数,
		      常量 结构体 timespec *);
整数     mq_unlink (常量 字符 *name);

__END_DECLS

#endif /* _MQUEUE_H */
