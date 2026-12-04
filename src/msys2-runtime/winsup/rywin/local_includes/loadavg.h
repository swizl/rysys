/* loadavg.h: load average support.

  This file is part of Cygwin.

  This software is a copyrighted work licensed under the terms of the
  Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
  details. */

#ifndef LOADAVG_H
#define LOADAVG_H

类 loadavginfo
{
  双精度 loadavg[3];
  time_t last_time;

 公开:
  空 initialize ();
  整数 fetch (双精度 _loadavg[], 整数 nelem);
  空 update_loadavg ();
  空 calc_load (整数 index, 整数 delta_time, 整数 decay_time, 双精度 n);
};

#endif /* LOADAVG_H */
