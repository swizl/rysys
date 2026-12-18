/* rysys musl 移植层：Win32 兼容头（供 _WIN32 分支的 C 代码在 musl 上编译）。
 *
 * 原则：
 *   - 只声明日月运行时实际用到的 Win32 接口，全部 dllimport 到 kernel32；
 *   - 标准 C / POSIX 接口一律来自 musl，不在这里重复声明；
 *   - 结构体布局必须与 Windows x64 二进制一致（按值/指针传给系统 API）。
 */
#ifndef RYWIN_WINDOWS_H
#define RYWIN_WINDOWS_H

#include <stddef.h>
#include <stdint.h>

#define WINAPI __stdcall
#define CALLBACK __stdcall
#define APIENTRY __stdcall

typedef unsigned char BYTE;
typedef unsigned short WORD;
typedef unsigned int UINT;
typedef int BOOL;
typedef int INT;
/* 本目标为 LP64（long = 64 位），而 Win32 的 LONG/DWORD/ULONG 恒为 32 位；
 * 若用 long 会让 FILETIME/WIN32_FIND_DATAW/CRITICAL_SECTION/MEMORY_BASIC_INFORMATION
 * 等结构布局整体错位（系统写入 32 位字段、我们按 64 位读），必须用定宽类型。 */
typedef int LONG;
typedef unsigned int DWORD;
typedef unsigned int ULONG;
typedef unsigned long long QWORD;
typedef unsigned long long ULONG_PTR;
typedef unsigned long long DWORD_PTR;
typedef unsigned long long SIZE_T;
typedef wchar_t WCHAR;
typedef void *HANDLE;
typedef void *HMODULE;
typedef void *HINSTANCE;
typedef void *HWND;
typedef void *HLOCAL;
typedef void *LPVOID;
typedef const void *LPCVOID;
typedef char *LPSTR;
typedef const char *LPCSTR;
typedef wchar_t *LPWSTR;
typedef const wchar_t *LPCWSTR;
typedef BOOL *LPBOOL;
typedef DWORD *LPDWORD;
typedef LONG *LPLONG;

#define TRUE 1
#define FALSE 0
#define MAX_PATH 260

#define CP_ACP 0
#define CP_UTF8 65001
#define MB_ERR_INVALID_CHARS 0x8

#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#define INVALID_FILE_ATTRIBUTES 0xFFFFFFFFu

#define FILE_ATTRIBUTE_READONLY  0x00000001
#define FILE_ATTRIBUTE_HIDDEN    0x00000002
#define FILE_ATTRIBUTE_SYSTEM    0x00000004
#define FILE_ATTRIBUTE_DIRECTORY 0x00000010
#define FILE_ATTRIBUTE_ARCHIVE   0x00000020
#define FILE_ATTRIBUTE_NORMAL    0x00000080

#define GENERIC_READ    0x80000000u
#define GENERIC_WRITE   0x40000000u
#define FILE_SHARE_READ  0x1
#define FILE_SHARE_WRITE 0x2
#define FILE_SHARE_DELETE 0x4
#define FILE_SHARE_ALL   0x7

#define CREATE_NEW        1
#define CREATE_ALWAYS     2
#define OPEN_EXISTING     3
#define OPEN_ALWAYS       4
#define TRUNCATE_EXISTING 5

#define FILE_BEGIN   0
#define FILE_CURRENT 1
#define FILE_END     2

#define PAGE_READONLY  0x02
#define PAGE_READWRITE 0x04
#define PAGE_WRITECOPY 0x08

#define FILE_MAP_READ  0x0004
#define FILE_MAP_WRITE 0x0002
#define FILE_MAP_COPY  0x0001

#define MEM_COMMIT  0x1000
#define MEM_RESERVE 0x2000
#define MEM_RELEASE 0x8000
#define MEM_FREE    0x10000
#define MEM_PRIVATE 0x20000
#define MEM_MAPPED  0x40000
#define MEM_IMAGE   0x1000000

#define CREATE_SUSPENDED 0x4
#define CREATE_UNICODE_ENVIRONMENT 0x400
#define DUPLICATE_SAME_ACCESS 0x2

#define INFINITE 0xFFFFFFFFu
#define WAIT_OBJECT_0 0
#define WAIT_TIMEOUT  258

#define STD_INPUT_HANDLE  ((DWORD)-10)
#define STD_OUTPUT_HANDLE ((DWORD)-11)
#define STD_ERROR_HANDLE  ((DWORD)-12)

#define STARTF_USESTDHANDLES 0x00000100

#define MAKEWORD(a, b) ((WORD)(((BYTE)(a)) | ((WORD)((BYTE)(b))) << 8))

typedef struct { DWORD dwLowDateTime; DWORD dwHighDateTime; } FILETIME;

typedef struct {
    WORD wProcessorArchitecture;
    WORD wReserved;
    DWORD dwPageSize;
    LPVOID lpMinimumApplicationAddress;
    LPVOID lpMaximumApplicationAddress;
    DWORD_PTR dwActiveProcessorMask;
    DWORD dwNumberOfProcessors;
    DWORD dwProcessorType;
    DWORD dwAllocationGranularity;
    WORD wProcessorLevel;
    WORD wProcessorRevision;
} SYSTEM_INFO;

typedef struct {
    LPVOID BaseAddress;
    LPVOID AllocationBase;
    DWORD AllocationProtect;
    WORD PartitionId;
    SIZE_T RegionSize;
    DWORD State;
    DWORD Protect;
    DWORD Type;
} MEMORY_BASIC_INFORMATION;

typedef struct {
    DWORD dwFileAttributes;
    FILETIME ftCreationTime;
    FILETIME ftLastAccessTime;
    FILETIME ftLastWriteTime;
    DWORD nFileSizeHigh;
    DWORD nFileSizeLow;
    DWORD dwReserved0;
    DWORD dwReserved1;
    wchar_t cFileName[MAX_PATH];
    wchar_t cAlternateFileName[14];
} WIN32_FIND_DATAW;

/* x64：40 字节，必须与系统 RTL_CRITICAL_SECTION 一致 */
typedef struct {
    LPVOID DebugInfo;
    LONG LockCount;
    LONG RecursionCount;
    HANDLE OwningThread;
    HANDLE LockSemaphore;
    ULONG_PTR SpinCount;
} CRITICAL_SECTION;

typedef struct { LPVOID Ptr; } CONDITION_VARIABLE;
typedef struct { LPVOID Ptr; } SRWLOCK;

typedef struct { DWORD cb; LPVOID lpReserved; LPVOID lpDesktop; LPVOID lpTitle;
                 DWORD dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars,
                       dwFillAttribute, dwFlags;
                 WORD wShowWindow, cbReserved2; BYTE *lpReserved2;
                 HANDLE hStdInput, hStdOutput, hStdError; } STARTUPINFOW;

typedef struct { HANDLE hProcess, hThread; DWORD dwProcessId, dwThreadId; } PROCESS_INFORMATION;

typedef DWORD (WINAPI *LPTHREAD_START_ROUTINE)(LPVOID);
typedef void (WINAPI *LPFIBER_START_ROUTINE)(LPVOID);

__declspec(dllimport) HANDLE WINAPI GetStdHandle(DWORD);
__declspec(dllimport) BOOL WINAPI CloseHandle(HANDLE);
__declspec(dllimport) HANDLE WINAPI GetCurrentProcess(void);
__declspec(dllimport) DWORD WINAPI GetCurrentProcessId(void);
__declspec(dllimport) DWORD WINAPI GetCurrentThreadId(void);
__declspec(dllimport) DWORD WINAPI GetLastError(void);

__declspec(dllimport) HANDLE WINAPI CreateThread(void *, SIZE_T, LPTHREAD_START_ROUTINE, LPVOID, DWORD, LPDWORD);
__declspec(dllimport) DWORD WINAPI ResumeThread(HANDLE);
__declspec(dllimport) DWORD WINAPI SuspendThread(HANDLE);
__declspec(dllimport) BOOL WINAPI TerminateThread(HANDLE, DWORD);
__declspec(dllimport) void WINAPI Sleep(DWORD);
__declspec(dllimport) BOOL WINAPI SwitchToThread(void);
__declspec(dllimport) void WINAPI ExitThread(DWORD);
__declspec(dllimport) BOOL WINAPI TerminateProcess(HANDLE, UINT);
__declspec(dllimport) BOOL WINAPI GetExitCodeProcess(HANDLE, LPDWORD);
__declspec(dllimport) DWORD WINAPI WaitForSingleObject(HANDLE, DWORD);
__declspec(dllimport) BOOL WINAPI DuplicateHandle(HANDLE, HANDLE, HANDLE, HANDLE *, DWORD, BOOL, DWORD);

#define TLS_OUT_OF_INDEXES 0xFFFFFFFFu
__declspec(dllimport) DWORD WINAPI TlsAlloc(void);
__declspec(dllimport) BOOL WINAPI TlsFree(DWORD);
__declspec(dllimport) LPVOID WINAPI TlsGetValue(DWORD);
__declspec(dllimport) BOOL WINAPI TlsSetValue(DWORD, LPVOID);

__declspec(dllimport) void WINAPI InitializeCriticalSection(CRITICAL_SECTION *);
__declspec(dllimport) void WINAPI EnterCriticalSection(CRITICAL_SECTION *);
__declspec(dllimport) void WINAPI LeaveCriticalSection(CRITICAL_SECTION *);
__declspec(dllimport) void WINAPI DeleteCriticalSection(CRITICAL_SECTION *);
__declspec(dllimport) void WINAPI InitializeConditionVariable(CONDITION_VARIABLE *);
__declspec(dllimport) BOOL WINAPI SleepConditionVariableCS(CONDITION_VARIABLE *, CRITICAL_SECTION *, DWORD);
__declspec(dllimport) void WINAPI WakeConditionVariable(CONDITION_VARIABLE *);
__declspec(dllimport) void WINAPI WakeAllConditionVariable(CONDITION_VARIABLE *);
__declspec(dllimport) void WINAPI InitializeSRWLock(SRWLOCK *);
__declspec(dllimport) void WINAPI AcquireSRWLockShared(SRWLOCK *);
__declspec(dllimport) void WINAPI ReleaseSRWLockShared(SRWLOCK *);
__declspec(dllimport) void WINAPI AcquireSRWLockExclusive(SRWLOCK *);
__declspec(dllimport) void WINAPI ReleaseSRWLockExclusive(SRWLOCK *);
__declspec(dllimport) HANDLE WINAPI CreateSemaphoreA(void *, LONG, LONG, LPCSTR);
#define CreateSemaphore CreateSemaphoreA
__declspec(dllimport) BOOL WINAPI ReleaseSemaphore(HANDLE, LONG, LPLONG);

/* 原子操作：直接用编译器内建，避免依赖 kernel32 的 Interlocked* 导出 */
static inline LONG InterlockedIncrement(volatile LONG *p) { return __atomic_add_fetch(p, 1, __ATOMIC_SEQ_CST); }
static inline LONG InterlockedDecrement(volatile LONG *p) { return __atomic_sub_fetch(p, 1, __ATOMIC_SEQ_CST); }
static inline LONG InterlockedExchange(volatile LONG *p, LONG v) { return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST); }
static inline LONG InterlockedExchangeAdd(volatile LONG *p, LONG v) { return __atomic_fetch_add(p, v, __ATOMIC_SEQ_CST); }
static inline LONG InterlockedAnd(volatile LONG *p, LONG v) { return __atomic_fetch_and(p, v, __ATOMIC_SEQ_CST); }
static inline LONG InterlockedOr(volatile LONG *p, LONG v) { return __atomic_fetch_or(p, v, __ATOMIC_SEQ_CST); }
static inline LONG InterlockedXor(volatile LONG *p, LONG v) { return __atomic_fetch_xor(p, v, __ATOMIC_SEQ_CST); }
static inline LONG InterlockedCompareExchange(volatile LONG *p, LONG xchg, LONG cmp)
{
    LONG old = cmp;
    __atomic_compare_exchange_n(p, &old, xchg, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    return old;
}
static inline void MemoryBarrier(void) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }

__declspec(dllimport) HANDLE WINAPI CreateFileW(LPCWSTR, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
__declspec(dllimport) DWORD WINAPI GetFileAttributesW(LPCWSTR);
__declspec(dllimport) HANDLE WINAPI CreateFileMappingW(HANDLE, void *, DWORD, DWORD, DWORD, LPCWSTR);
__declspec(dllimport) LPVOID WINAPI MapViewOfFile(HANDLE, DWORD, DWORD, DWORD, SIZE_T);
__declspec(dllimport) BOOL WINAPI UnmapViewOfFile(LPCVOID);
__declspec(dllimport) HANDLE WINAPI FindFirstFileW(LPCWSTR, WIN32_FIND_DATAW *);
__declspec(dllimport) BOOL WINAPI FindNextFileW(HANDLE, WIN32_FIND_DATAW *);
__declspec(dllimport) BOOL WINAPI FindClose(HANDLE);
__declspec(dllimport) BOOL WINAPI DeleteFileW(LPCWSTR);
__declspec(dllimport) BOOL WINAPI RemoveDirectoryW(LPCWSTR);
__declspec(dllimport) DWORD WINAPI SetFileAttributesW(LPCWSTR, DWORD);
__declspec(dllimport) SIZE_T WINAPI VirtualQuery(LPCVOID, MEMORY_BASIC_INFORMATION *, SIZE_T);
__declspec(dllimport) void WINAPI GetSystemInfo(SYSTEM_INFO *);
__declspec(dllimport) UINT WINAPI GetSystemDirectoryW(LPWSTR, UINT);
__declspec(dllimport) DWORD WINAPI GetCurrentDirectoryA(DWORD, LPSTR);
__declspec(dllimport) DWORD WINAPI GetEnvironmentVariableW(LPCWSTR, LPWSTR, DWORD);
__declspec(dllimport) LPWSTR WINAPI GetCommandLineW(void);
__declspec(dllimport) int WINAPI MultiByteToWideChar(UINT, DWORD, LPCSTR, int, LPWSTR, int);
__declspec(dllimport) int WINAPI WideCharToMultiByte(UINT, DWORD, LPCWSTR, int, LPSTR, int, LPCSTR, LPBOOL);

__declspec(dllimport) HMODULE WINAPI LoadLibraryA(LPCSTR);
__declspec(dllimport) void *WINAPI GetProcAddress(HMODULE, LPCSTR);
__declspec(dllimport) BOOL WINAPI FreeLibrary(HMODULE);
__declspec(dllimport) HLOCAL WINAPI LocalFree(HLOCAL);

__declspec(dllimport) LPVOID WINAPI ConvertThreadToFiber(LPVOID);
__declspec(dllimport) LPVOID WINAPI CreateFiber(SIZE_T, LPFIBER_START_ROUTINE, LPVOID);
__declspec(dllimport) void WINAPI SwitchToFiber(LPVOID);
__declspec(dllimport) void WINAPI DeleteFiber(LPVOID);
__declspec(dllimport) BOOL WINAPI ConvertFiberToThread(void);

__declspec(dllimport) BOOL WINAPI CreateProcessW(LPCWSTR, LPWSTR, void *, void *, BOOL, DWORD,
                                                LPVOID, LPCWSTR, STARTUPINFOW *, PROCESS_INFORMATION *);

/* 运行时按 CRT 语义使用 O_BINARY（仅用于 _setmode，对 musl 无意义） */
#ifndef O_BINARY
#define O_BINARY 0x8000
#endif
#ifndef _O_BINARY
#define _O_BINARY 0x8000
#endif
#ifndef O_TEXT
#define O_TEXT 0x4000
#endif
#ifndef _O_TEXT
#define _O_TEXT 0x4000
#endif

#endif /* RYWIN_WINDOWS_H */
