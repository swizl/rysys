/* cygxdr.cc:

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <stdarg.h>
#include <stdio.h>
#include "cygxdr.h"

外部 "C" 空
cygxdr_vwarnx (常量 字符 * fmt, va_list ap)
{
  /* Imitate glibc behavior for xdr: messages are printed to stderr */
  (空) fputs ("xdr-routines: ", stderr);
  (空) vfprintf (stderr, fmt, ap);
  (空) fputs ("\n", stderr);
}

