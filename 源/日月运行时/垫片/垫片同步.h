#ifndef 日月运行时_垫片同步_H
#define 日月运行时_垫片同步_H

// 同步垫片：互斥锁 / 信号量 / 事件（句柄表类型 = RYRT_句柄_同步）。
// 等待接口的 deadline 为 8 字节绝对单调毫秒令牌（NULL = 无限等待）；
// 到期返回 RYRT_E_TIMEOUT，关闭后的句柄返回 RYRT_E_BADHANDLE。

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

int ryrt32_sync_mutex_create(void);
// 0 已加锁 / -12 超时 / 负 其他错误；同一线程重入由 OS 互斥体语义决定。
int ryrt32_sync_mutex_lock(int handle, const int64_t* deadline);
int ryrt32_sync_mutex_unlock(int handle);
// 1 已加锁 / 0 被占用 / 负 错误（不阻塞）。
int ryrt32_sync_mutex_trylock(int handle);

int ryrt32_sync_sem_create(int initial, int maximum);
int ryrt32_sync_sem_wait(int handle, const int64_t* deadline);
int ryrt32_sync_sem_post(int handle);

int ryrt32_sync_event_create(int manual_reset, int initial);
int ryrt32_sync_event_wait(int handle, const int64_t* deadline);
int ryrt32_sync_event_set(int handle);
int ryrt32_sync_event_reset(int handle);

// 关闭任意同步句柄；重复关闭返回 -14。
int ryrt32_sync_close(int handle);

// ---- 句柄继承：父进程取 OS 值交子进程；子进程接入继承到的值 ----
// 返回同步句柄对应的 OS 句柄数值（>0）；句柄无效 -14。
int ryrt32_sync_system_value(int handle);
// 把继承得到的 OS 句柄登记为本进程的同步句柄；值 <= 0 返回 -14。
int ryrt32_sync_attach(int os_value);

// ---- 读写锁（SRWLOCK）：读共享 / 写独占，加锁可限时 ----
int ryrt32_sync_rw_create(void);
int ryrt32_sync_rw_readlock(int handle, const int64_t* deadline);
int ryrt32_sync_rw_writelock(int handle, const int64_t* deadline);
int ryrt32_sync_rw_unlock_read(int handle);
int ryrt32_sync_rw_unlock_write(int handle);
int ryrt32_sync_rw_close(int handle);

// ---- 条件变量：等待时调用方必须持有同一读写锁的写锁 ----
int ryrt32_sync_cond_create(void);
// 0 被唤醒 / -12 到期（两种情况都会重新持有写锁）。
int ryrt32_sync_cond_wait(int cond, int rw, const int64_t* deadline);
int ryrt32_sync_cond_wake_one(int cond);
int ryrt32_sync_cond_wake_all(int cond);
int ryrt32_sync_cond_close(int cond);

// ---- 线程：入口为不捕获的函数值（C 侧视作 int (*)(void*)），参数原样传入 ----
// 句柄表类型 = RYRT_句柄_线程；创建成功返回 0 并把句柄写入 out_handle。
int ryrt32_thread_create(void* arg, int* out_handle, void* entry);
// timeout_ms < 0 无限；成功写出退出码（可为 NULL）；到期 -12。
int ryrt32_thread_join(int handle, int timeout_ms, int* out_code);
// 关闭线程句柄；重复关闭 -14。线程结束后仍需关闭。
int ryrt32_thread_close(int handle);
// 当前线程 id（非句柄，仅日志/比较用）；成功 0。
int ryrt32_thread_current(int* out_tid);

#ifdef __cplusplus
}
#endif

#endif // 日月运行时_垫片同步_H
