/* gcrt0.c

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

/*
 * This file is taken from Cygwin distribution. Please keep it in sync.
 * The differences should be within __MINGW32__ guard.
 */

#include <sys/types.h>
#include <stdlib.h>

#ifdef __MINGW32__
#include <_bsd_types.h>
#endif

外部 uint8_t etext asm ("etext");
外部 uint8_t eprol asm ("__eprol");
外部 空 _mcleanup (空);
外部 空 monstartup (size_t, size_t);
空 _monstartup (空) 属性((__constructor__));

/* startup initialization for -pg support */

空
_monstartup (空)
{
  静态 整数 called;

  /* Guard against multiple calls that may happen if DLLs are linked
     with profile option set as well. Addede side benefit is that it
     makes profiling backward compatible (GCC used to emit a call to
     _monstartup when compiling main with profiling enabled).  */
  如果 (called++)
    返回;

  monstartup ((size_t) &eprol, (size_t) &etext);
  atexit (&_mcleanup);
}

asm (".text");
asm ("__eprol:");

