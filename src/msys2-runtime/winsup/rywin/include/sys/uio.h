/* sys/uio.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _UIO_H_
#define _UIO_H_

/* For size_t */
#include <stddef.h>
/* For ssize_t */
#include <sys/types.h>

#include <sys/cdefs.h>

__BEGIN_DECLS

/*
 * Define the uio buffers used for writev, readv.
 */

结构体 iovec
{
  空 *iov_base;
  size_t iov_len;
};

外部 ssize_t readv __P ((整数 filedes, 常量 结构体 iovec *vector, 整数 count));
外部 ssize_t writev __P ((整数 filedes, 常量 结构体 iovec *vector, 整数 count));

__END_DECLS

#endif /* _UIO_H_ */
