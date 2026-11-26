/* cygwin_crt0.c: crt0 for cygwin

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#undef __日月内部__
#include "crt0.h"

extern void _dll_crt0 ()
  __declspec (dllimport) __attribute__ ((noreturn));

/* for main module */
void
#ifdef __日月系统__
msys_crt0 (MainFunc f)
#else
cygwin_crt0 (MainFunc f)
#endif
{
#ifdef __日月系统__
  _msys_crt0_common (f, NULL);
#else
  _cygwin_crt0_common (f, NULL);
#endif
  _dll_crt0 ();	/* Jump into the dll, never to return */
}
