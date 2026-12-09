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

#ifdef __cplusplus
}
#endif

#endif // 日月运行时_垫片同步_H
