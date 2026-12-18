/* rysys musl 移植层：msvcrt 兼容函数实现（供 _WIN32 分支的运行时在 musl 上使用）。
 *
 * 只实现运行时真正引用的少数几个 msvcrt 私有函数：
 *   _wfopen/_wremove/_wrename/_wmkdir/_wgetenv  —— 宽字符路径 → musl POSIX
 *   _putenv_s/_getpid                            —— 直接映射
 *   _beginthread/_beginthreadex                  —— CreateThread 包装
 *   _wspawnlp/_cwait/_wspawnl                    —— CreateProcessW + 等待
 */
#include "windows.h"
#include "process.h"
#include "direct.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <stdarg.h>
#include <unistd.h>
#include <sys/stat.h>

static char *ry_w2u(const wchar_t *s)
{
    int n;
    char *b;
    if (!s) return NULL;
    n = WideCharToMultiByte(CP_UTF8, 0, s, -1, NULL, 0, NULL, NULL);
    if (n <= 0) return NULL;
    b = (char *)malloc((size_t)n);
    if (!b) return NULL;
    if (WideCharToMultiByte(CP_UTF8, 0, s, -1, b, n, NULL, NULL) <= 0) {
        free(b);
        return NULL;
    }
    return b;
}

FILE *_wfopen(const wchar_t *path, const wchar_t *mode)
{
    char *p = ry_w2u(path), *m = ry_w2u(mode);
    FILE *fp = NULL;
    if (p && m) fp = fopen(p, m);
    free(p);
    free(m);
    return fp;
}

int _wremove(const wchar_t *path)
{
    char *p = ry_w2u(path);
    int r = p ? remove(p) : -1;
    free(p);
    return r;
}

int _wrename(const wchar_t *from, const wchar_t *to)
{
    char *a = ry_w2u(from), *b = ry_w2u(to);
    int r = (a && b) ? rename(a, b) : -1;
    free(a);
    free(b);
    return r;
}

int _mkdir(const char *path)
{
    return mkdir(path, 0777);
}

int _wmkdir(const wchar_t *path)
{
    char *p = ry_w2u(path);
    int r = p ? mkdir(p, 0777) : -1;
    free(p);
    return r;
}

wchar_t *_wgetenv(const wchar_t *name)
{
    static wchar_t buf[1024];
    char *n = ry_w2u(name);
    const char *v = n ? getenv(n) : NULL;
    int i;
    free(n);
    if (!v) return NULL;
    for (i = 0; i < 1023 && v[i]; i++) buf[i] = (wchar_t)(unsigned char)v[i];
    buf[i] = 0;
    return buf;
}

int _putenv_s(const char *name, const char *value)
{
    if (!name) return -1;
    return setenv(name, value ? value : "", 1);
}

int _getpid(void)
{
    return (int)getpid();
}

/* ---- 线程 ---- */
typedef struct { void (__cdecl *func)(void *); void *arg; } ry_bt_pack;

static DWORD WINAPI ry_bt_tramp(void *p)
{
    ry_bt_pack *k = (ry_bt_pack *)p;
    void (__cdecl *f)(void *) = k->func;
    void *a = k->arg;
    free(k);
    f(a);
    return 0;
}

uintptr_t __cdecl _beginthread(void (__cdecl *start)(void *), unsigned stack, void *arg)
{
    HANDLE h;
    ry_bt_pack *k = (ry_bt_pack *)malloc(sizeof *k);
    if (!k) return (uintptr_t)-1;
    k->func = start;
    k->arg = arg;
    h = CreateThread(NULL, (SIZE_T)stack, ry_bt_tramp, k, 0, NULL);
    if (!h) {
        free(k);
        return (uintptr_t)-1;
    }
    CloseHandle(h);
    return 0;
}

uintptr_t __cdecl _beginthreadex(void *sec, unsigned stack,
                                 unsigned (__stdcall *start)(void *), void *arg,
                                 unsigned flags, unsigned *tid)
{
    DWORD id = 0;
    HANDLE h = CreateThread(sec, (SIZE_T)stack, (LPTHREAD_START_ROUTINE)start, arg,
                            (DWORD)flags, &id);
    if (!h) return 0;
    if (tid) *tid = (unsigned)id;
    return (uintptr_t)h;
}

/* ---- 进程 ---- */
static wchar_t ry_cmdline[16384];

static void ry_append_arg(const wchar_t *s)
{
    int n = (int)wcslen(ry_cmdline);
    int needq = wcschr(s, L' ') != NULL || wcschr(s, L'\t') != NULL || wcschr(s, L'"') != NULL;
    if (!s[0]) return;
    if (n && n < 16000) ry_cmdline[n++] = L' ';
    if (needq && n < 16000) ry_cmdline[n++] = L'"';
    while (*s && n < 16000) ry_cmdline[n++] = *s++;
    if (needq && n < 16000) ry_cmdline[n++] = L'"';
    ry_cmdline[n] = 0;
}

static intptr_t ry_spawn(int mode, const wchar_t *cmd, const wchar_t *arg0, va_list ap)
{
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    HANDLE oh[3], dh[3];
    DWORD code = 0;
    int k;

    ry_cmdline[0] = 0;
    if (arg0) ry_append_arg(arg0);
    for (;;) {
        const wchar_t *a = va_arg(ap, const wchar_t *);
        if (!a) break;
        ry_append_arg(a);
    }

    oh[0] = GetStdHandle(STD_INPUT_HANDLE);
    oh[1] = GetStdHandle(STD_OUTPUT_HANDLE);
    oh[2] = GetStdHandle(STD_ERROR_HANDLE);
    for (k = 0; k < 3; k++) {
        dh[k] = NULL;
        if (oh[k] && oh[k] != INVALID_HANDLE_VALUE) {
            if (!DuplicateHandle(GetCurrentProcess(), oh[k], GetCurrentProcess(),
                                 &dh[k], 0, TRUE, DUPLICATE_SAME_ACCESS))
                dh[k] = oh[k];
        }
    }

    memset(&si, 0, sizeof si);
    si.cb = (DWORD)sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = dh[0];
    si.hStdOutput = dh[1];
    si.hStdError = dh[2];

    if (!CreateProcessW(cmd, ry_cmdline, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
        for (k = 0; k < 3; k++)
            if (dh[k] && dh[k] != oh[k]) CloseHandle(dh[k]);
        return -1;
    }
    for (k = 0; k < 3; k++)
        if (dh[k] && dh[k] != oh[k]) CloseHandle(dh[k]);
    CloseHandle(pi.hThread);

    if (mode == _P_WAIT) {
        WaitForSingleObject(pi.hProcess, INFINITE);
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hProcess);
        return (intptr_t)code;
    }
    /* _P_NOWAIT/_P_DETACH：返回进程句柄，调用方用 _cwait 等待 */
    return (intptr_t)pi.hProcess;
}

intptr_t __cdecl _wspawnlp(int mode, const wchar_t *cmd, const wchar_t *arg0, ...)
{
    va_list ap;
    intptr_t r;
    va_start(ap, arg0);
    r = ry_spawn(mode, cmd, arg0, ap);
    va_end(ap);
    return r;
}

intptr_t __cdecl _wspawnl(int mode, const wchar_t *cmd, const wchar_t *arg0, ...)
{
    va_list ap;
    intptr_t r;
    va_start(ap, arg0);
    r = ry_spawn(mode, cmd, arg0, ap);
    va_end(ap);
    return r;
}

intptr_t __cdecl _cwait(int *status, intptr_t handle, int action)
{
    DWORD code = 0;
    (void)action;
    if (!handle) return -1;
    WaitForSingleObject((HANDLE)handle, INFINITE);
    if (!GetExitCodeProcess((HANDLE)handle, &code)) {
        CloseHandle((HANDLE)handle);
        return -1;
    }
    CloseHandle((HANDLE)handle);
    if (status) *status = (int)code;
    return handle;
}
