/* sys/msg.h
   Written by Conrad Scott <conrad.scott@dsl.pipex.com>

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _CYGWIN_MSG_H
#define _CYGWIN_MSG_H

#include <rywin/ipc.h>

#ifdef __cplusplus
外部 "C"
{
#endif

/* Message operation flags:
 */
#define MSG_NOERROR 0x01	/* No error if big message. */

#ifdef _KERNEL
/* Command definitions for the semctl () function:
 */
#define MSG_STAT   0x2000	/* For ipcs(8) */
#define MSG_INFO   0x2001	/* For ipcs(8) */
#endif /* _KERNEL */

/* Used for the number of messages in the message queue.
 */
类型定义 uint32_t msgqnum_t;

/* Used for the number of bytes allowed in a message queue.
 */
类型定义 uint32_t msglen_t;

结构体 msqid_ds
{
  结构体 ipc_perm msg_perm;	/* Operation permission structure. */
  msglen_t        msg_cbytes;	/* Number of bytes currently on queue. */
  msgqnum_t       msg_qnum;	/* Number of messages currently on queue. */
  msglen_t        msg_qbytes;	/* Maximum number of bytes allowed on queue. */
  pid_t           msg_lspid;	/* Process ID of last msgsnd (). */
  pid_t           msg_lrpid;	/* Process ID of last msgrcv (). */
  timestruc_t     msg_stim;	/* Time of last msgsnd (). */
  timestruc_t     msg_rtim;	/* Time of last msgrcv (). */
  timestruc_t     msg_ctim;	/* Time of last change. */
#ifdef _KERNEL
  结构体 msg     *msg_first;
  结构体 msg     *msg_last;
#else
  长整型            msg_spare4[2];
#endif /* _KERNEL */
};

#define msg_stime msg_stim.tv_sec
#define msg_rtime msg_rtim.tv_sec
#define msg_ctime msg_ctim.tv_sec

#ifdef _KERNEL
/* Buffer type for msgctl (IPC_INFO, ...) as used by ipcs(8).
 */
结构体 msginfo
{
  int32_t msgmax;	/* Maximum number of bytes per
			   message. */
  int32_t msgmnb;	/* Maximum number of bytes on any one
			   message queue. */
  int32_t msgmni;	/* Maximum number of message queues,
			   system wide. */
  int32_t msgtql;	/* Maximum number of messages, system
			   wide. */
  int32_t msgssz;	/* Size of a message segment, must be
			   small power of 2 greater than 4. */
  int32_t msgseg;	/* Number of message segments */
  int32_t msg_spare[2];
};

/* Buffer type for msgctl (MSG_INFO, ...) as used by ipcs(8).
 */
结构体 msg_info
{
  int32_t msg_ids;		/* Number of allocated queues. */
  int32_t msg_num;		/* Number of messages, system wide. */
  int32_t msg_tot;		/* Size in bytes of messages, system wide. */
};
#endif /* _KERNEL */

整数     msgctl (整数 msqid, 整数 cmd, 结构体 msqid_ds *buf);
整数     msgget (key_t key, 整数 msgflg);
ssize_t msgrcv (整数 msqid, 空 *msgp, size_t msgsz, 长整型 msgtyp, 整数 msgflg);
整数     msgsnd (整数 msqid, 常量 空 *msgp, size_t msgsz, 整数 msgflg);

#ifdef __cplusplus
}
#endif

#endif /* _CYGWIN_MSG_H */
