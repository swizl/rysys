/* ucontext.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _UCONTEXT_H
#define _UCONTEXT_H

#include <sys/cdefs.h>
#include <sys/ucontext.h>

__BEGIN_DECLS

外部 整数 getcontext (ucontext_t *) 属性((__nonnull__));
外部 整数 setcontext (常量 ucontext_t *) 属性((__nonnull__));
外部 整数 swapcontext (ucontext_t *, 常量 ucontext_t *)
					属性((__nonnull__));
外部 空 makecontext (ucontext_t *, 空 (*) (空), 整数, ...)
					属性((__nonnull__ (1)));

__END_DECLS

#endif /* _UCONTEXT_H */
