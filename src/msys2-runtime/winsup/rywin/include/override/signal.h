/* signal.h -- musl 后端下的 Cygwin signal ABI。

   newlib 的 <signal.h> 实际由 <sys/signal.h> 的 __日月__ 分支转交给
   <rywin/signal.h>（Cygwin 的 sigset_t/siginfo_t/sigaction/SI_ 与 SIG 常量）。
   musl 的 signal.h 定义同名但不同布局的类型，因此这里完全取代它，
   只补充 newlib 在 <signal.h> 外围提供的那部分声明。 */

#ifndef __RYWIN_OVERRIDE_SIGNAL_H__
#define __RYWIN_OVERRIDE_SIGNAL_H__

#include <sys/cdefs.h>
#include <sys/types.h>

/* newlib <sys/_stdint.h> 的 __ 前缀整数类型（rywin/signal.h 的
   siginfo_t/mcontext 布局使用；libc/*.c 直接包含 <signal.h> 时也要有）。 */
#ifndef __日月___int32_t_defined
#define __日月___int32_t_defined
typedef __INT8_TYPE__ __int8_t;
typedef __UINT8_TYPE__ __uint8_t;
typedef __INT16_TYPE__ __int16_t;
typedef __UINT16_TYPE__ __uint16_t;
typedef __INT32_TYPE__ __int32_t;
typedef __UINT32_TYPE__ __uint32_t;
typedef __INT64_TYPE__ __int64_t;
typedef __UINT64_TYPE__ __uint64_t;
#endif

#include "../rywin/signal.h"

/* newlib <sys/signal.h> 在 __日月__ 分支之外提供的部分。 */
#ifndef NSIG
#define NSIG	32	/* signal 0 implied */
#endif
#ifndef SS_ONSTACK
#define SS_ONSTACK	0x1
#define SS_DISABLE	0x2
#endif

#ifndef SIG_SETMASK
#define SIG_SETMASK	0	/* set mask with sigprocmask() */
#define SIG_BLOCK	1	/* set of signals to block */
#define SIG_UNBLOCK	2	/* set of signals to, well, unblock */
#endif

typedef struct sigaltstack {
  void     *ss_sp;		/* Stack base or pointer.  */
  int       ss_flags;		/* Flags.  */
  size_t    ss_size;		/* Stack size.  */
} stack_t;

typedef int sig_atomic_t;

#ifndef SIG_DFL
#define SIG_DFL ((_sig_func_ptr)0)	/* Default action */
#define SIG_IGN ((_sig_func_ptr)1)	/* Ignore action */
#define SIG_ERR ((_sig_func_ptr)-1)	/* Error return */
#endif

typedef _sig_func_ptr sig_t;		/* BSD naming */
typedef _sig_func_ptr sighandler_t;	/* glibc naming */

#ifdef __cplusplus
extern "C" {
#endif

_sig_func_ptr signal (int, _sig_func_ptr);
int raise (int);
void psignal (int, const char *);

int kill (pid_t, int);
int killpg (pid_t, int);
int sigprocmask (int, const sigset_t *, sigset_t *);
int pthread_sigmask (int, const sigset_t *, sigset_t *);
int sigaction (int, const struct sigaction *, struct sigaction *);
int sigaddset (sigset_t *, const int);
int sigdelset (sigset_t *, const int);
int sigismember (const sigset_t *, int);
int sigfillset (sigset_t *);
int sigemptyset (sigset_t *);
int sigpending (sigset_t *);
int sigsuspend (const sigset_t *);
int sigaltstack (const stack_t *__restrict, stack_t *__restrict);
int pthread_kill (pthread_t, int);
int sigtimedwait (const sigset_t *, siginfo_t *, const struct timespec *);
int sig2str (int, char *);
int str2sig (const char *__restrict, int *__restrict);

#ifdef __cplusplus
}
#endif

#endif /* __RYWIN_OVERRIDE_SIGNAL_H__ */
