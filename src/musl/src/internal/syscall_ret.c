#include <errno.h>
#include "syscall.h"

syscall_arg_t __syscall_ret(uintptr_t r)
{
	if (r > (uintptr_t)-4096) {
		errno = (int)(-r);
		return -1;
	}
	return (syscall_arg_t)r;
}
