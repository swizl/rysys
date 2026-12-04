#ifndef _SSP_POLL_H_
#define _SSP_POLL_H_

#include <ssp/ssp.h>

#if __SSP_FORTIFY_LEVEL > 0
__BEGIN_DECLS

__ssp_decl(整数, poll, (结构体 pollfd *__fds, nfds_t __nfds, 整数 __timeout))
{
  __ssp_check (__fds, __nfds * 大小(*__fds), __ssp_bos);
  返回 __ssp_real_poll (__fds, __nfds, __timeout);
}

#if __GNU_VISIBLE
__ssp_decl(整数, ppoll, (结构体 pollfd *__fds, nfds_t __nfds, 常量 结构体 timespec *__timeout_ts, 常量 sigset_t *__sigmask))
{
  __ssp_check (__fds, __nfds * 大小(*__fds), __ssp_bos);
  返回 __ssp_real_ppoll (__fds, __nfds, __timeout_ts, __sigmask);
}
#endif

__END_DECLS

#endif /* __SSP_FORTIFY_LEVEL > 0 */
#endif /* _SSP_POLL_H_ */
