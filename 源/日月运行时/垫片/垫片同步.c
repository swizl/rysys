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

// 句柄继承：取 OS 值交给子进程（父），或接入继承到的值（子）。
int ryrt32_sync_system_value(int handle) {
    HANDLE h = NULL;
    int rc = 取对象(handle, RYRT_权_等待, &h);
    if (rc != RYRT_OK) return rc;
    return (int)(intptr_t)h;
}

int ryrt32_sync_attach(int os_value) {
    if (os_value <= 0) return RYRT_E_BADHANDLE;
    return (int)登记((HANDLE)(intptr_t)os_value,
                     RYRT_权_等待 | RYRT_权_写 | RYRT_权_控制);
}

// ------------------------------------------------------------------
// 读写锁（SRWLOCK）与条件变量（CONDITION_VARIABLE）
// ------------------------------------------------------------------
// 读写锁加锁无系统级超时接口：用 TryAcquire + 1ms 重试，按期限判定。
typedef struct {
    SRWLOCK 锁;
} 读写锁对象;

typedef struct {
    CONDITION_VARIABLE 条件;
} 条件对象;

static int64_t 登记对象(void* 对象, int 类型) {
    if (!对象) return RYRT_E_NOMEM;
    int64_t 句柄 = 句柄登记(对象, 类型, RYRT_权_等待 | RYRT_权_写 | RYRT_权_控制);
    if (句柄 < 0) free(对象);
    return 句柄;
}

static int 取读写锁(int 句柄, int 权限, 读写锁对象** 出) {
    void* 对象 = NULL;
    int rc = 句柄解析((int64_t)句柄, RYRT_句柄_读写锁, 权限, &对象);
    if (rc != RYRT_OK) return rc;
    *出 = (读写锁对象*)对象;
    return RYRT_OK;
}

static int 限时拿锁(SRWLOCK* 锁, int 独占, const int64_t* deadline) {
    for (;;) {
        BOOLEAN 得到 = 独占 ? TryAcquireSRWLockExclusive(锁) : TryAcquireSRWLockShared(锁);
        if (得到) return RYRT_OK;
        if (deadline) {
            int64_t 现在 = ryrt_tick_ms();
            if (现在 >= *deadline) return RYRT_E_TIMEOUT;
        }
        Sleep(1);
    }
}

int ryrt32_sync_rw_create(void) {
    读写锁对象* 对象 = (读写锁对象*)malloc(sizeof(读写锁对象));
    if (!对象) return RYRT_E_NOMEM;
    InitializeSRWLock(&对象->锁);
    return (int)登记对象(对象, RYRT_句柄_读写锁);
}

int ryrt32_sync_rw_readlock(int handle, const int64_t* deadline) {
    读写锁对象* 对象 = NULL;
    int rc = 取读写锁(handle, RYRT_权_等待, &对象);
    if (rc != RYRT_OK) return rc;
    return 限时拿锁(&对象->锁, 0, deadline);
}

int ryrt32_sync_rw_writelock(int handle, const int64_t* deadline) {
    读写锁对象* 对象 = NULL;
    int rc = 取读写锁(handle, RYRT_权_等待, &对象);
    if (rc != RYRT_OK) return rc;
    return 限时拿锁(&对象->锁, 1, deadline);
}

int ryrt32_sync_rw_unlock_read(int handle) {
    读写锁对象* 对象 = NULL;
    int rc = 取读写锁(handle, RYRT_权_写, &对象);
    if (rc != RYRT_OK) return rc;
    ReleaseSRWLockShared(&对象->锁);
    return RYRT_OK;
}

int ryrt32_sync_rw_unlock_write(int handle) {
    读写锁对象* 对象 = NULL;
    int rc = 取读写锁(handle, RYRT_权_写, &对象);
    if (rc != RYRT_OK) return rc;
    ReleaseSRWLockExclusive(&对象->锁);
    return RYRT_OK;
}

int ryrt32_sync_rw_close(int handle) {
    void* 对象 = NULL;
    int rc = 句柄摘除((int64_t)handle, RYRT_句柄_读写锁, &对象);
    if (rc != RYRT_OK) return rc;
    free(对象);
    return RYRT_OK;
}

static int 取条件(int 句柄, int 权限, 条件对象** 出) {
    void* 对象 = NULL;
    int rc = 句柄解析((int64_t)句柄, RYRT_句柄_条件, 权限, &对象);
    if (rc != RYRT_OK) return rc;
    *出 = (条件对象*)对象;
    return RYRT_OK;
}

int ryrt32_sync_cond_create(void) {
    条件对象* 对象 = (条件对象*)malloc(sizeof(条件对象));
    if (!对象) return RYRT_E_NOMEM;
    InitializeConditionVariable(&对象->条件);
    return (int)登记对象(对象, RYRT_句柄_条件);
}

int ryrt32_sync_cond_wait(int cond, int rw, const int64_t* deadline) {
    条件对象* 条件 = NULL;
    int rc = 取条件(cond, RYRT_权_等待, &条件);
    if (rc != RYRT_OK) return rc;
    读写锁对象* 锁 = NULL;
    rc = 取读写锁(rw, RYRT_权_写, &锁);
    if (rc != RYRT_OK) return rc;
    DWORD 毫秒 = 等待毫秒(deadline);
    if (!SleepConditionVariableSRW(&条件->条件, &锁->锁, 毫秒, 0)) {
        DWORD e = GetLastError();
        return e == ERROR_TIMEOUT ? RYRT_E_TIMEOUT : RYRT_E_IO;
    }
    return RYRT_OK;
}

int ryrt32_sync_cond_wake_one(int cond) {
    条件对象* 条件 = NULL;
    int rc = 取条件(cond, RYRT_权_写, &条件);
    if (rc != RYRT_OK) return rc;
    WakeConditionVariable(&条件->条件);
    return RYRT_OK;
}

int ryrt32_sync_cond_wake_all(int cond) {
    条件对象* 条件 = NULL;
    int rc = 取条件(cond, RYRT_权_写, &条件);
    if (rc != RYRT_OK) return rc;
    WakeAllConditionVariable(&条件->条件);
    return RYRT_OK;
}

int ryrt32_sync_cond_close(int cond) {
    void* 对象 = NULL;
    int rc = 句柄摘除((int64_t)cond, RYRT_句柄_条件, &对象);
    if (rc != RYRT_OK) return rc;
    free(对象);
    return RYRT_OK;
}

// ------------------------------------------------------------------
// 线程：入口 = 不捕获的日月函数值（int (*)(void*)）
// ------------------------------------------------------------------

typedef int (*线程入口)(void*);

typedef struct {
    线程入口 入口;
    void* 参数;
} 线程启动;

static DWORD WINAPI 线程蹦床(LPVOID 参数) {
    线程启动* 启动 = (线程启动*)参数;
    int 结果 = 启动->入口(启动->参数);
    free(启动);
    return (DWORD)结果;
}

int ryrt32_thread_create(void* arg, int* out_handle, void* entry) {
    if (!entry || !out_handle) return RYRT_E_INVALID;
    *out_handle = 0;
    线程启动* 启动 = (线程启动*)malloc(sizeof(线程启动));
    if (!启动) return RYRT_E_NOMEM;
    启动->入口 = (线程入口)entry;
    启动->参数 = arg;
    HANDLE 线程 = CreateThread(NULL, 0, 线程蹦床, 启动, 0, NULL);
    if (!线程) {
        free(启动);
        return RYRT_E_IO;
    }
    int64_t 句柄 = 句柄登记(线程, RYRT_句柄_线程, RYRT_权_等待 | RYRT_权_控制);
    if (句柄 < 0) {
        CloseHandle(线程);
        return (int)句柄;
    }
    *out_handle = (int)句柄;
    return RYRT_OK;
}

int ryrt32_thread_join(int handle, int timeout_ms, int* out_code) {
    if (out_code) *out_code = -1;
    void* 对象 = NULL;
    int rc = 句柄解析((int64_t)handle, RYRT_句柄_线程, RYRT_权_等待, &对象);
    if (rc != RYRT_OK) return rc;
    DWORD 等 = timeout_ms < 0 ? INFINITE : (DWORD)timeout_ms;
    DWORD r = WaitForSingleObject((HANDLE)对象, 等);
    if (r == WAIT_TIMEOUT) return RYRT_E_TIMEOUT;
    if (r != WAIT_OBJECT_0) return RYRT_E_IO;
    DWORD 码 = 0;
    if (!GetExitCodeThread((HANDLE)对象, &码)) return RYRT_E_IO;
    if (out_code) *out_code = (int)码;
    return RYRT_OK;
}

int ryrt32_thread_close(int handle) {
    void* 对象 = NULL;
    int rc = 句柄摘除((int64_t)handle, RYRT_句柄_线程, &对象);
    if (rc != RYRT_OK) return rc;
    return CloseHandle((HANDLE)对象) ? RYRT_OK : RYRT_E_IO;
}

int ryrt32_thread_current(int* out_tid) {
    if (!out_tid) return RYRT_E_INVALID;
    *out_tid = (int)GetCurrentThreadId();
    return RYRT_OK;
}
