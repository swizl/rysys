/* sys/sysinfo.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

/* sys/sysinfo.h header file for Cygwin.  */

#ifndef _SYS_SYSINFO_H
#define _SYS_SYSINFO_H

#include <sys/cdefs.h>

__BEGIN_DECLS

结构体 sysinfo {
  长整型 uptime;                /* Seconds since boot */
  无符号 长整型 loads[3];     /* 1, 5, and 15 minute load averages */
  无符号 长整型 totalram;     /* Total usable main memory size */
  无符号 长整型 freeram;      /* Available memory size */
  无符号 长整型 sharedram;    /* Amount of shared memory */
  无符号 长整型 bufferram;    /* Memory used by buffers */
  无符号 长整型 totalswap;    /* Total swap space size */
  无符号 长整型 freeswap;     /* swap space still available */
  无符号 短整型 procs;       /* Number of current processes */
  无符号 长整型 totalhigh;    /* Total high memory size */
  无符号 长整型 freehigh;     /* Available high memory size */
  无符号 整数 mem_unit;      /* Memory unit size in bytes */
  字符 __f[10];               /* Pads structure to 64 bytes */
};

外部 整数 sysinfo (结构体 sysinfo *);
外部 整数 get_nprocs_conf (空);
外部 整数 get_nprocs (空);
外部 长整型 get_phys_pages (空);
外部 长整型 get_avphys_pages (空);

__END_DECLS

#endif /* _SYS_SYSINFO_H */
