/* attach_dll.cc: crt0 for attaching cygwin DLL from a non-cygwin app.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#undef __日月内部__
#include "winlean.h"
#include <time.h>	/* Needed since call to sys/time.h via sys/cygwin.h
			   complains otherwise */
#include <sys/cygwin.h>
#include "crt0.h"

/* for a loaded dll */
PVOID
#ifdef __日月系统__
msys_attach_dll (HMODULE h, MainFunc f)
#else
cygwin_attach_dll (HMODULE h, MainFunc f)
#endif
{
  静态 结构体 per_process u;
#ifdef __日月系统__
  (空) _msys_crt0_common (f, &u);
#else
  (空) _cygwin_crt0_common (f, &u);
#endif

  /* jump into the dll. */
  返回 dll_dllcrt0 (h, &u);
}
