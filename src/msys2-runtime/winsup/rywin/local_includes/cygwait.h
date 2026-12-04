/* cygwait.h

   This file is part of Cygwin.

   This software is a copyrighted work licensed under the terms of the
   Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
   details.  */

#pragma once

#define WAIT_CANCELED   (WAIT_OBJECT_0 + 2)
#define WAIT_SIGNALED  (WAIT_OBJECT_0 + 1)

枚举 cw_wait_mask
{
  cw_cancel =		0x0001,	/* Cancellation point.  Return to caller. */
  cw_cancel_self =	0x0002,	/* Cancellation point.  Cancel self. */
  cw_sig =		0x0004,	/* Handle signals. */
  cw_sig_eintr =	0x0008,	/* Caller handles signals. */
  cw_sig_cont =		0x0010,	/* Caller handles SIGCONT. */
  cw_sig_restart =	0x0020	/* Restart even if SA_RESTART isn't set. */
};

外部 LARGE_INTEGER cw_nowait_storage;
#define cw_nowait (&cw_nowait_storage)
#define cw_infinite ((PLARGE_INTEGER) NULL)

常量 无符号 cw_std_mask = cw_cancel | cw_cancel_self | cw_sig;

DWORD cygwait (HANDLE, PLARGE_INTEGER timeout,
		       无符号 = cw_std_mask);

外部 内联 DWORD 属性 ((always_inline))
cygwait (HANDLE h, DWORD howlong, 无符号 mask)
{
  LARGE_INTEGER li_howlong;
  PLARGE_INTEGER pli_howlong;
  如果 (howlong == INFINITE)
    pli_howlong = NULL;
  否则
    {
      li_howlong.QuadPart = -(10000ULL * howlong);
      pli_howlong = &li_howlong;
    }
  返回 cygwait (h, pli_howlong, mask);
}

静态 内联 DWORD 属性 ((always_inline))
cygwait (HANDLE h, DWORD howlong = INFINITE)
{
  返回 cygwait (h, howlong, cw_cancel | cw_sig);
}

静态 内联 DWORD 属性 ((always_inline))
cygwait (DWORD howlong)
{
  返回 cygwait (NULL, howlong);
}
