/* threads.h -- musl 后端下的 C11 threads 头（Cygwin ABI）。

   musl 的 <threads.h> 用 musl 的 pthread 类型（struct __pthread *），
   与 winsup/newlib 的 pthread_t/thrd_t 布局不一致（winsup 的 libc/*.c
   以 newlib 类型实现 C11 threads）。这里按 newlib 的 <threads.h> 重写，
   但去掉 __requires_* 线程注解（winsup 的 sys/cdefs.h 不提供）。 */

#ifndef __RYWIN_OVERRIDE_THREADS_H__
#define __RYWIN_OVERRIDE_THREADS_H__

#include <sys/cdefs.h>
#include <machine/_threads.h>
#include <time.h>

typedef void (*tss_dtor_t)(void *);
typedef int (*thrd_start_t)(void *);

enum {
	mtx_plain = 0x1,
	mtx_recursive = 0x2,
	mtx_timed = 0x4
};

enum {
	thrd_busy = 1,
	thrd_error = 2,
	thrd_nomem = 3,
	thrd_success = 4,
	thrd_timedout = 5
};

#if !defined(__cplusplus) || __cplusplus < 201103L
#define	thread_local		_Thread_local
#endif

#if defined(__cplusplus)
#define __RY_THRD_NORETURN [[noreturn]]
#else
#define __RY_THRD_NORETURN _Noreturn
#endif

__BEGIN_DECLS
void	call_once(once_flag *, void (*)(void));
int	cnd_broadcast(cnd_t *);
void	cnd_destroy(cnd_t *);
int	cnd_init(cnd_t *);
int	cnd_signal(cnd_t *);
int	cnd_timedwait(cnd_t *__restrict, mtx_t *__restrict,
    const struct timespec *__restrict);
int	cnd_wait(cnd_t *, mtx_t *);
void	mtx_destroy(mtx_t *);
int	mtx_init(mtx_t *, int);
int	mtx_lock(mtx_t *);
int	mtx_timedlock(mtx_t *__restrict, const struct timespec *__restrict);
int	mtx_trylock(mtx_t *);
int	mtx_unlock(mtx_t *);
int	thrd_create(thrd_t *, thrd_start_t, void *);
thrd_t	thrd_current(void);
int	thrd_detach(thrd_t);
int	thrd_equal(thrd_t, thrd_t);
__RY_THRD_NORETURN void	thrd_exit(int);
int	thrd_join(thrd_t, int *);
int	thrd_sleep(const struct timespec *, struct timespec *);
void	thrd_yield(void);
int	tss_create(tss_t *, tss_dtor_t);
void	tss_delete(tss_t);
void *	tss_get(tss_t);
int	tss_set(tss_t, void *);
__END_DECLS

#endif /* __RYWIN_OVERRIDE_THREADS_H__ */
