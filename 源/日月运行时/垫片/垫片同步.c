#include "垫片同步.h"
#include "垫片.h"
#include <windows.h>

// 同步对象句柄登记为 RYRT_句柄_同步；权限：
//   等待 = RYRT_权_等待（lock/wait），写入 = RYRT_权_写（unlock/post/set/reset），
//   关闭 = RYRT_权_控制。

static int64_t 登记(HANDLE h, int 权限) {
    if (!h) return RYRT_E_IO;
    int64_t 句柄 = 句柄登记(h, RYRT_句柄_同步, 权限);
    if (句柄 < 0) CloseHandle(h);
    return 句柄;
}

// 期限 → WaitForSingleObject 的毫秒数；无限等待返回 INFINITE。
static DWORD 等待毫秒(const int64_t* deadline) {
    if (!deadline) return INFINITE;
    int64_t 现在 = ryrt_tick_ms();
    if (*deadline <= 现在) return 0;
    int64_t 剩余 = *deadline - 现在;
    if (剩余 > 0x7fffffff) return 0x7fffffff;
    return (DWORD)剩余;
}

static int 等待结果(DWORD rc) {
    if (rc == WAIT_OBJECT_0) return RYRT_OK;
    if (rc == WAIT_ABANDONED) return RYRT_OK;  // 互斥体属主异常退出：按已获得处理
    if (rc == WAIT_TIMEOUT) return RYRT_E_TIMEOUT;
    return RYRT_E_IO;
}

static int 取对象(int 句柄, int 权限, HANDLE* 出) {
    void* 对象 = NULL;
    int rc = 句柄解析((int64_t)句柄, RYRT_句柄_同步, 权限, &对象);
    if (rc != RYRT_OK) return rc;
    *出 = (HANDLE)对象;
    return RYRT_OK;
}

int ryrt32_sync_mutex_create(void) {
    return (int)登记(CreateMutexW(NULL, FALSE, NULL), RYRT_权_等待 | RYRT_权_写 | RYRT_权_控制);
}

int ryrt32_sync_mutex_lock(int handle, const int64_t* deadline) {
    HANDLE h = NULL;
    int rc = 取对象(handle, RYRT_权_等待, &h);
    if (rc != RYRT_OK) return rc;
    return 等待结果(WaitForSingleObject(h, 等待毫秒(deadline)));
}

int ryrt32_sync_mutex_unlock(int handle) {
    HANDLE h = NULL;
    int rc = 取对象(handle, RYRT_权_写, &h);
    if (rc != RYRT_OK) return rc;
    return ReleaseMutex(h) ? RYRT_OK : RYRT_E_STATE;
}

int ryrt32_sync_mutex_trylock(int handle) {
    HANDLE h = NULL;
    int rc = 取对象(handle, RYRT_权_等待, &h);
    if (rc != RYRT_OK) return rc;
    rc = 等待结果(WaitForSingleObject(h, 0));
    if (rc == RYRT_OK) return 1;
    if (rc == RYRT_E_TIMEOUT) return 0;
    return rc;
}

int ryrt32_sync_sem_create(int initial, int maximum) {
    if (initial < 0 || maximum <= 0 || initial > maximum) return RYRT_E_INVALID;
    return (int)登记(CreateSemaphoreW(NULL, (LONG)initial, (LONG)maximum, NULL),
                      RYRT_权_等待 | RYRT_权_写 | RYRT_权_控制);
}

int ryrt32_sync_sem_wait(int handle, const int64_t* deadline) {
    HANDLE h = NULL;
    int rc = 取对象(handle, RYRT_权_等待, &h);
    if (rc != RYRT_OK) return rc;
    return 等待结果(WaitForSingleObject(h, 等待毫秒(deadline)));
}

int ryrt32_sync_sem_post(int handle) {
    HANDLE h = NULL;
    int rc = 取对象(handle, RYRT_权_写, &h);
    if (rc != RYRT_OK) return rc;
    return ReleaseSemaphore(h, 1, NULL) ? RYRT_OK : RYRT_E_STATE;
}

int ryrt32_sync_event_create(int manual_reset, int initial) {
    return (int)登记(CreateEventW(NULL, manual_reset ? TRUE : FALSE, initial ? TRUE : FALSE, NULL),
                      RYRT_权_等待 | RYRT_权_写 | RYRT_权_控制);
}

int ryrt32_sync_event_wait(int handle, const int64_t* deadline) {
    HANDLE h = NULL;
    int rc = 取对象(handle, RYRT_权_等待, &h);
    if (rc != RYRT_OK) return rc;
    return 等待结果(WaitForSingleObject(h, 等待毫秒(deadline)));
}

int ryrt32_sync_event_set(int handle) {
    HANDLE h = NULL;
    int rc = 取对象(handle, RYRT_权_写, &h);
    if (rc != RYRT_OK) return rc;
    return SetEvent(h) ? RYRT_OK : RYRT_E_IO;
}

int ryrt32_sync_event_reset(int handle) {
    HANDLE h = NULL;
    int rc = 取对象(handle, RYRT_权_写, &h);
    if (rc != RYRT_OK) return rc;
    return ResetEvent(h) ? RYRT_OK : RYRT_E_IO;
}

int ryrt32_sync_close(int handle) {
    void* 对象 = NULL;
    int rc = 句柄摘除((int64_t)handle, RYRT_句柄_同步, &对象);
    if (rc != RYRT_OK) return rc;
    return CloseHandle((HANDLE)对象) ? RYRT_OK : RYRT_E_IO;
}
