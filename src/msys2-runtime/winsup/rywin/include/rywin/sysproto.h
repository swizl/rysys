/* cygwin/sysproto.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

/* cygwin/sysproto.h header file for Cygwin.  */

#ifndef _CYGWIN_SYSPROTO_H
#define _CYGWIN_SYSPROTO_H
#define _SYS_SYSPROTO_H_ /* Keep it, used by BSD files */

#ifdef __cplusplus
外部 "C" {
#endif

#include <sys/types.h>

结构体 msgctl_args {
  整数     msqid;
  整数     cmd;
  结构体  msqid_ds *buf;
};

结构体 msgget_args {
  key_t   key;
  整数     msgflg;
};

结构体 msgrcv_args {
  整数     msqid;
  空    *msgp;
  size_t  msgsz;
  长整型    msgtyp;
  整数     msgflg;
};

结构体 msgsnd_args {
  整数     msqid;
  常量 空 *msgp;
  size_t  msgsz;
  整数     msgflg;
};

结构体 semctl_args {
  整数     semid;
  整数     semnum;
  整数     cmd;
  联合体   semun *arg;
};

结构体 semget_args {
  key_t   key;
  整数     nsems;
  整数     semflg;
};

结构体 semop_args {
  整数     semid;
  结构体  sembuf *sops;
  size_t  nsops;
};

结构体 shmat_args {
  整数     shmid;
  常量 空 *shmaddr;
  整数     shmflg;
};

结构体 shmctl_args {
  整数     shmid;
  整数     cmd;
  结构体 shmid_ds *buf;
};

结构体 shmdt_args {
  常量 空 *shmaddr;
};

结构体 shmget_args {
  key_t   key;
  size_t  size;
  整数     shmflg;
};

#ifdef __cplusplus
}
#endif

#endif /* _CYGWIN_SYSPROTO_H */
