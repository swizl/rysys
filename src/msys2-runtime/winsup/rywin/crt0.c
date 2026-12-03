/* crt0.c

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winlean.h"
#include <sys/cygwin.h>

外部 整数 main (整数 argc, 字符 **argv);

#ifdef __日月系统__
空 msys_crt0 (整数 (*main) (整数, 字符 **));
#else
空 cygwin_crt0 (整数 (*main) (整数, 字符 **));
#endif

空
mainCRTStartup ()
{
#ifdef __日月系统__
  msys_crt0 (main);
#else
  cygwin_crt0 (main);
#endif

  /* These are never actually called.  They are just here to force the inclusion
     of things like -lbinmode.  */

  cygwin_premain0 (0, NULL, NULL);
  cygwin_premain1 (0, NULL, NULL);
  cygwin_premain2 (0, NULL, NULL);
  cygwin_premain3 (0, NULL, NULL);
}

空 WinMainCRTStartup(空) 属性 ((alias("mainCRTStartup")));
