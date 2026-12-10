#include "垫片网络.h"
#include "垫片32.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

// 网络与进程的 32 位 FFI 垫片。
// 套接字句柄走统一句柄表（类型=套接字，权限=读/写/控制），不把 SOCKET 泄漏给日月层。

static volatile LONG wsa_state = 0;

static void ensure_wsa(void) {
    if (wsa_state == 2) return;
    if (InterlockedCompareExchange(&wsa_state, 1, 0) == 0) {
        WSADATA data;
        if (WSAStartup(MAKEWORD(2, 2), &data) == 0) wsa_state = 2;
        else wsa_state = 0;
    } else {
        while (wsa_state == 1) Sleep(1);
    }
}

static wchar_t* utf8_to_wide(const char* utf8) {
    if (!utf8) return NULL;
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, NULL, 0);
    if (n <= 0) return NULL;
    wchar_t* w = (wchar_t*)malloc((size_t)n * sizeof(wchar_t));
    if (!w) return NULL;
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, w, n)) {
        free(w);
        return NULL;
    }
    return w;
}

// Winsock 错误码 → 日月标准错误码
static int 网络码错误(int 码) {
    switch (码) {
        case WSAECONNREFUSED:      return RYRT_E_CONNREFUSED;
        case WSAECONNRESET:
        case WSAECONNABORTED:      return RYRT_E_CONNRESET;
        case WSAENOTCONN:
        case WSAESHUTDOWN:         return RYRT_E_DISCONNECTED;
        case WSAEADDRINUSE:
        case WSAEADDRNOTAVAIL:     return RYRT_E_ADDRNOTAVAIL;
        case WSAEWOULDBLOCK:       return RYRT_E_WOULDBLOCK;
        case WSAETIMEDOUT:         return RYRT_E_TIMEOUT;
        case WSAHOST_NOT_FOUND:
        case WSATRY_AGAIN:
        case WSANO_RECOVERY:       return RYRT_E_RESOLVE;
        case WSAEINVAL:            return RYRT_E_INVALID;
        case WSAENOTSOCK:          return RYRT_E_BADHANDLE;
        default:                   return RYRT_E_IO;
    }
}

// Winsock 错误 → 日月标准错误码
static int 网络错误(void) {
    return 网络码错误(WSAGetLastError());
}

// ---- P2：限时 / 半关闭 / 地址 ----

// 解析套接字句柄（类型 + 权限）；成功返回 0 并写出 SOCKET。
static int 取套接字(int 句柄, int 权限, SOCKET* out) {
    void* os对象 = NULL;
    int rc = 句柄解析((int64_t)句柄, RYRT_句柄_套接字, 权限, &os对象);
    if (rc != RYRT_OK) return rc;
    *out = (SOCKET)(intptr_t)os对象;
    return RYRT_OK;
}

// 距绝对期限的剩余毫秒；deadline 为 NULL 返回 -1（无限），已到期返回 0。
static int 剩余毫秒(const int64_t* deadline) {
    if (!deadline) return -1;
    int64_t 剩 = *deadline - ryrt_tick_ms();
    if (剩 <= 0) return 0;
    if (剩 > 0x7fffffff) return 0x7fffffff;
    return (int)剩;
}

// 等套接字可读/可写；ms < 0 表示无限等待。返回 0、-12 超时或负错误码。
static int 等待套接字(SOCKET s, int 可写, int ms) {
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(s, &fds);
    struct timeval tv;
    struct timeval* ptv = NULL;
    if (ms >= 0) {
        tv.tv_sec = ms / 1000;
        tv.tv_usec = (ms % 1000) * 1000;
        ptv = &tv;
    }
    int rc = select(0, 可写 ? NULL : &fds, 可写 ? &fds : NULL, NULL, ptv);
    if (rc == 0) return RYRT_E_TIMEOUT;
    if (rc == SOCKET_ERROR) return 网络错误();
    return RYRT_OK;
}

int ryrt32_net_accept_deadline(int listener, const int64_t* deadline) {
    SOCKET ls = INVALID_SOCKET;
    int rc = 取套接字(listener, RYRT_权_控制, &ls);
    if (rc != RYRT_OK) return rc;
    int ms = 剩余毫秒(deadline);
    if (ms == 0) return RYRT_E_TIMEOUT;
    rc = 等待套接字(ls, 0, ms);
    if (rc != RYRT_OK) return rc;
    SOCKET s = accept(ls, NULL, NULL);
    if (s == INVALID_SOCKET) return 网络错误();
    int64_t 句柄 = 句柄登记((void*)(intptr_t)s, RYRT_句柄_套接字, RYRT_权_读 | RYRT_权_写);
    if (句柄 < 0) { closesocket(s); return (int)句柄; }
    return (int)句柄;
}

int ryrt32_net_connect_deadline(const char* host, int port, const int64_t* deadline) {
    ensure_wsa();
    if (剩余毫秒(deadline) == 0) return RYRT_E_TIMEOUT;
    char port_text[16];
    snprintf(port_text, sizeof(port_text), "%d", port);
    struct addrinfo hints;
    struct addrinfo* result = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;  // 同时支持 IPv4 / IPv6
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    if (getaddrinfo(host, port_text, &hints, &result) != 0) return RYRT_E_RESOLVE;
    SOCKET s = INVALID_SOCKET;
    int last = RYRT_E_IO;
    for (struct addrinfo* p = result; p; p = p->ai_next) {
        s = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (s == INVALID_SOCKET) { last = 网络错误(); continue; }
        u_long 非阻塞 = 1;
        ioctlsocket(s, FIONBIO, &非阻塞);
        if (connect(s, p->ai_addr, (int)p->ai_addrlen) == 0) {
            非阻塞 = 0;
            ioctlsocket(s, FIONBIO, &非阻塞);
            break;
        }
        last = 网络错误();
        if (last != RYRT_E_WOULDBLOCK) { closesocket(s); s = INVALID_SOCKET; continue; }
        int ms = 剩余毫秒(deadline);
        if (ms == 0) { closesocket(s); freeaddrinfo(result); return RYRT_E_TIMEOUT; }
        int rc = 等待套接字(s, 1, ms);
        if (rc == RYRT_E_TIMEOUT) { closesocket(s); freeaddrinfo(result); return RYRT_E_TIMEOUT; }
        if (rc != RYRT_OK) { last = rc; closesocket(s); s = INVALID_SOCKET; continue; }
        int 错误 = 0;
        int 长度 = (int)sizeof(错误);
        if (getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&错误, &长度) != 0 || 错误 != 0) {
            last = 错误 ? 网络码错误(错误) : 网络错误();
            closesocket(s);
            s = INVALID_SOCKET;
            continue;
        }
        非阻塞 = 0;
        ioctlsocket(s, FIONBIO, &非阻塞);
        break;
    }
    freeaddrinfo(result);
    if (s == INVALID_SOCKET) return last;
    int64_t 句柄 = 句柄登记((void*)(intptr_t)s, RYRT_句柄_套接字, RYRT_权_读 | RYRT_权_写);
    if (句柄 < 0) { closesocket(s); return (int)句柄; }
    return (int)句柄;
}

int ryrt32_net_shutdown_write(int sock) {
    SOCKET s = INVALID_SOCKET;
    int rc = 取套接字(sock, RYRT_权_写, &s);
    if (rc != RYRT_OK) return rc;
    return shutdown(s, SD_SEND) == 0 ? RYRT_OK : 网络错误();
}

int ryrt32_net_local_port(int sock) {
    SOCKET s = INVALID_SOCKET;
    int rc = 取套接字(sock, RYRT_权_读, &s);
    if (rc != RYRT_OK) return rc;
    struct sockaddr_in addr;
    int 长度 = (int)sizeof(addr);
    if (getsockname(s, (struct sockaddr*)&addr, &长度) != 0) return 网络错误();
    return (int)ntohs(addr.sin_port);
}

int ryrt32_net_resolve(const char* host, char* out, int capacity) {
    ensure_wsa();
    if (!out || capacity <= 0) return RYRT_E_INVALID;
    struct addrinfo hints;
    struct addrinfo* result = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    if (getaddrinfo(host, NULL, &hints, &result) != 0) return RYRT_E_RESOLVE;
    int 结果 = RYRT_E_RESOLVE;
    for (struct addrinfo* p = result; p; p = p->ai_next) {
        if (p->ai_family != AF_INET) continue;
        struct sockaddr_in* addr = (struct sockaddr_in*)p->ai_addr;
        if (!inet_ntop(AF_INET, &addr->sin_addr, out, (size_t)capacity)) { 结果 = RYRT_E_CAPACITY; break; }
        结果 = (int)strlen(out);
        break;
    }
    freeaddrinfo(result);
    return 结果;
}

int ryrt32_net_set_timeout(int sock, int recv_ms, int send_ms) {
    SOCKET s = INVALID_SOCKET;
    int rc = 取套接字(sock, RYRT_权_读 | RYRT_权_写, &s);
    if (rc != RYRT_OK) return rc;
    if (recv_ms >= 0) {
        DWORD v = (DWORD)recv_ms;
        if (setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&v, sizeof(v)) != 0) return 网络错误();
    }
    if (send_ms >= 0) {
        DWORD v = (DWORD)send_ms;
        if (setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&v, sizeof(v)) != 0) return 网络错误();
    }
    return RYRT_OK;
}

int ryrt32_net_listen(int port) {
    ensure_wsa();
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return 网络错误();
    int yes = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char*)&yes, sizeof(yes));
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons((u_short)port);
    if (bind(s, (struct sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
        int rc = 网络错误();
        closesocket(s);
        return rc;
    }
    if (listen(s, 16) == SOCKET_ERROR) {
        int rc = 网络错误();
        closesocket(s);
        return rc;
    }
    int64_t 句柄 = 句柄登记((void*)(intptr_t)s, RYRT_句柄_套接字,
                            RYRT_权_读 | RYRT_权_写 | RYRT_权_控制);
    if (句柄 < 0) { closesocket(s); return (int)句柄; }
    return (int)句柄;
}

int ryrt32_net_accept(int listener) {
    void* os对象 = NULL;
    int rc = 句柄解析((int64_t)listener, RYRT_句柄_套接字, RYRT_权_控制, &os对象);
    if (rc != RYRT_OK) return rc;
    SOCKET s = accept((SOCKET)(intptr_t)os对象, NULL, NULL);
    if (s == INVALID_SOCKET) return 网络错误();
    int64_t 句柄 = 句柄登记((void*)(intptr_t)s, RYRT_句柄_套接字, RYRT_权_读 | RYRT_权_写);
    if (句柄 < 0) { closesocket(s); return (int)句柄; }
    return (int)句柄;
}

int ryrt32_net_connect(const char* host, int port) {
    ensure_wsa();
    char port_text[16];
    snprintf(port_text, sizeof(port_text), "%d", port);
    struct addrinfo hints;
    struct addrinfo* result = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;  // 同时支持 IPv4 / IPv6
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    if (getaddrinfo(host, port_text, &hints, &result) != 0) return RYRT_E_RESOLVE;
    SOCKET s = INVALID_SOCKET;
    int last = RYRT_E_IO;
    for (struct addrinfo* p = result; p; p = p->ai_next) {
        s = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (s == INVALID_SOCKET) { last = 网络错误(); continue; }
        if (connect(s, p->ai_addr, (int)p->ai_addrlen) == 0) break;
        last = 网络错误();
        closesocket(s);
        s = INVALID_SOCKET;
    }
    freeaddrinfo(result);
    if (s == INVALID_SOCKET) return last;
    int64_t 句柄 = 句柄登记((void*)(intptr_t)s, RYRT_句柄_套接字, RYRT_权_读 | RYRT_权_写);
    if (句柄 < 0) { closesocket(s); return (int)句柄; }
    return (int)句柄;
}

int ryrt32_net_send(int sock, const void* buf, int len) {
    if (len < 0 || (!buf && len > 0)) return RYRT_E_INVALID;
    void* os对象 = NULL;
    int rc = 句柄解析((int64_t)sock, RYRT_句柄_套接字, RYRT_权_写, &os对象);
    if (rc != RYRT_OK) return rc;
    int n = send((SOCKET)(intptr_t)os对象, (const char*)buf, len, 0);
    return n == SOCKET_ERROR ? 网络错误() : n;
}

int ryrt32_net_recv(int sock, void* buf, int len) {
    if (len < 0 || (!buf && len > 0)) return RYRT_E_INVALID;
    void* os对象 = NULL;
    int rc = 句柄解析((int64_t)sock, RYRT_句柄_套接字, RYRT_权_读, &os对象);
    if (rc != RYRT_OK) return rc;
    int n = recv((SOCKET)(intptr_t)os对象, (char*)buf, len, 0);
    return n == SOCKET_ERROR ? 网络错误() : n;
}

int ryrt32_net_close(int sock) {
    void* os对象 = NULL;
    int rc = 句柄摘除((int64_t)sock, RYRT_句柄_套接字, &os对象);
    if (rc != RYRT_OK) return rc;
    return closesocket((SOCKET)(intptr_t)os对象) == 0 ? RYRT_OK : 网络错误();
}

int ryrt32_process_run(const char* cmdline_utf8, int wait, int* out_exit) {
    if (out_exit) *out_exit = -1;
    wchar_t* w = utf8_to_wide(cmdline_utf8);
    if (!w) return RYRT_E_UTF8;
    size_t len = wcslen(w);
    wchar_t* cmd = (wchar_t*)malloc((len + 1) * sizeof(wchar_t));
    if (!cmd) { free(w); return RYRT_E_NOMEM; }
    wcscpy(cmd, w);
    free(w);
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    memset(&pi, 0, sizeof(pi));
    BOOL ok = CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
    free(cmd);
    if (!ok) return RYRT_E_IO;
    if (wait) {
        WaitForSingleObject(pi.hProcess, INFINITE);
        DWORD code = 0;
        if (GetExitCodeProcess(pi.hProcess, &code) && out_exit) *out_exit = (int)code;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return RYRT_OK;
}

// ------------------------------------------------------------------
// P1：进程参数（程序 + 每行一个参数，不经 shell）
// ------------------------------------------------------------------

static void 引用写入(wchar_t* 输出, size_t* 位置, const wchar_t* s) {
    size_t n = wcslen(s);
    int 需要引号 = (n == 0);
    for (size_t i = 0; i < n; i++) {
        if (s[i] == L' ' || s[i] == L'\t' || s[i] == L'"') { 需要引号 = 1; break; }
    }
    if (!需要引号) {
        for (size_t i = 0; i < n; i++) 输出[(*位置)++] = s[i];
        return;
    }
    输出[(*位置)++] = L'"';
    size_t 反斜杠 = 0;
    for (size_t i = 0; i < n; i++) {
        wchar_t c = s[i];
        if (c == L'\\') { 反斜杠++; continue; }
        if (c == L'"') {
            for (size_t k = 0; k < 反斜杠 * 2 + 1; k++) 输出[(*位置)++] = L'\\';
            输出[(*位置)++] = L'"';
            反斜杠 = 0;
            continue;
        }
        for (size_t k = 0; k < 反斜杠; k++) 输出[(*位置)++] = L'\\';
        反斜杠 = 0;
        输出[(*位置)++] = c;
    }
    for (size_t k = 0; k < 反斜杠 * 2; k++) 输出[(*位置)++] = L'\\';
    输出[(*位置)++] = L'"';
}

static int 进程错误(DWORD e) {
    switch (e) {
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
            return RYRT_E_NOTFOUND;
        case ERROR_ACCESS_DENIED:
            return RYRT_E_ACCESS;
        case ERROR_NOT_ENOUGH_MEMORY:
        case ERROR_OUTOFMEMORY:
            return RYRT_E_NOMEM;
        default:
            return RYRT_E_IO;
    }
}

// 环境行 → UTF-16 环境块（KEY=VALUE 以 NUL 分隔、双 NUL 结尾）；返回 NULL 表示继承。
static wchar_t* 构造环境块(const char* 环境行) {
    if (!环境行) return NULL;
    size_t 字数 = 2;
    const char* p = 环境行;
    while (*p) {
        const char* q = p;
        while (*q && *q != '\n') q++;
        if (q > p) 字数 += (size_t)(q - p) + 1;
        p = (*q == '\n') ? q + 1 : q;
    }
    wchar_t* 块 = (wchar_t*)calloc(字数, sizeof(wchar_t));
    if (!块) return NULL;
    size_t 位置 = 0;
    p = 环境行;
    while (*p) {
        const char* q = p;
        while (*q && *q != '\n') q++;
        size_t 原始长 = (size_t)(q - p);
        while (原始长 > 0 && p[原始长 - 1] == '\r') 原始长--;
        if (原始长 > 0) {
            int 宽长 = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, p, (int)原始长, 块 + 位置, (int)原始长);
            if (宽长 <= 0) { free(块); return NULL; }
            位置 += (size_t)宽长;
            块[位置++] = 0;
        }
        p = (*q == '\n') ? q + 1 : q;
    }
    块[位置] = 0;  // 双 NUL 结尾
    return 块;
}

// 下一次创建使用的显式环境（线程局部、一次性）。
static _Thread_local wchar_t* 待用环境 = NULL;
static _Thread_local int 待用环境有效 = 0;

int ryrt32_process_set_env(const char* env_lines_utf8) {
    if (!env_lines_utf8) return RYRT_E_INVALID;
    wchar_t* 块 = 构造环境块(env_lines_utf8);
    if (!块) return RYRT_E_NOMEM;
    if (待用环境) free(待用环境);
    待用环境 = 块;
    待用环境有效 = 1;
    return RYRT_OK;
}

// 程序 + 参数行 → 宽字符命令行（程序带引号）；失败返回 NULL 并写 出码。
static wchar_t* 构造命令行(const wchar_t* 程序, const char* 参数行, int* 出码) {
    *出码 = RYRT_OK;
    size_t 容量 = (wcslen(程序) + strlen(参数行) + 8) * 6 + 256;
    wchar_t* 命令行 = (wchar_t*)malloc(容量 * sizeof(wchar_t));
    if (!命令行) { *出码 = RYRT_E_NOMEM; return NULL; }
    size_t 位置 = 0;
    引用写入(命令行, &位置, 程序);

    const char* p = 参数行;
    while (*p) {
        const char* q = p;
        while (*q && *q != '\n') q++;
        size_t 原始长 = (size_t)(q - p);
        while (原始长 > 0 && p[原始长 - 1] == '\r') 原始长--;
        wchar_t* 参数 = (wchar_t*)malloc((原始长 + 1) * sizeof(wchar_t));
        if (!参数) { free(命令行); *出码 = RYRT_E_NOMEM; return NULL; }
        if (原始长 > 0) {
            int 宽长 = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, p, (int)原始长, 参数, (int)原始长);
            if (宽长 <= 0) { free(参数); free(命令行); *出码 = RYRT_E_UTF8; return NULL; }
            参数[宽长] = 0;
        } else {
            参数[0] = 0;
        }
        命令行[位置++] = L' ';
        引用写入(命令行, &位置, 参数);
        free(参数);
        p = (*q == '\n') ? q + 1 : q;
    }
    命令行[位置] = 0;
    return 命令行;
}

static int 进程执行(const char* program_utf8, const char* args_lines_utf8,
                    const char* env_lines_utf8, int wait, int* out_exit) {
    (void)env_lines_utf8;
    if (out_exit) *out_exit = -1;
    wchar_t* 程序 = utf8_to_wide(program_utf8);
    if (!程序) return RYRT_E_UTF8;
    int 构造码 = RYRT_OK;
    wchar_t* 命令行 = 构造命令行(程序, args_lines_utf8 ? args_lines_utf8 : "", &构造码);
    if (!命令行) { free(程序); return 构造码; }

    wchar_t* 环境块 = NULL;
    if (待用环境有效) {
        环境块 = 待用环境;
        待用环境 = NULL;
        待用环境有效 = 0;
    }

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    memset(&pi, 0, sizeof(pi));
    DWORD 标志 = CREATE_NO_WINDOW;
    if (环境块) 标志 |= CREATE_UNICODE_ENVIRONMENT;
    BOOL ok = CreateProcessW(程序, 命令行, NULL, NULL, FALSE, 标志, 环境块, NULL, &si, &pi);
    DWORD e = GetLastError();
    free(环境块);
    free(命令行);
    free(程序);
    if (!ok) { SetLastError(e); return 进程错误(e); }
    if (wait) {
        WaitForSingleObject(pi.hProcess, INFINITE);
        DWORD 码 = 0;
        if (GetExitCodeProcess(pi.hProcess, &码) && out_exit) *out_exit = (int)码;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return RYRT_OK;
}

int ryrt32_process_exec(const char* program_utf8, const char* args_lines_utf8,
                        int wait, int* out_exit) {
    return 进程执行(program_utf8, args_lines_utf8, NULL, wait, out_exit);
}

// ------------------------------------------------------------------
// P3 扩展：环境快照 / 多地址解析 / 进程句柄
// ------------------------------------------------------------------

int ryrt32_environ_snapshot(char* out, int capacity) {
    if (!out || capacity <= 0) return RYRT_E_INVALID;
    LPWCH 块 = GetEnvironmentStringsW();
    if (!块) return RYRT_E_IO;
    int 位置 = 0;
    for (LPWCH p = 块; *p; p += wcslen(p) + 1) {
        if (*p == L'=') continue;  // 跳过盘符当前目录变量
        int 宽长 = (int)wcslen(p);
        int 字节 = WideCharToMultiByte(CP_UTF8, 0, p, 宽长, NULL, 0, NULL, NULL);
        if (字节 <= 0) continue;
        if (位置 + 字节 + 2 > capacity) { FreeEnvironmentStringsW(块); return RYRT_E_CAPACITY; }
        WideCharToMultiByte(CP_UTF8, 0, p, 宽长, out + 位置, 字节, NULL, NULL);
        位置 += 字节;
        out[位置++] = '\n';
    }
    FreeEnvironmentStringsW(块);
    if (位置 > 0) 位置--;
    out[位置] = 0;
    return 位置;
}

int ryrt32_net_resolve_all(const char* host, char* out, int capacity) {
    ensure_wsa();
    if (!out || capacity <= 0) return RYRT_E_INVALID;
    struct addrinfo hints;
    struct addrinfo* result = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    if (getaddrinfo(host, NULL, &hints, &result) != 0) return RYRT_E_RESOLVE;
    int 位置 = 0;
    for (struct addrinfo* p = result; p; p = p->ai_next) {
        char 文本[64];
        const void* 地址 = NULL;
        if (p->ai_family == AF_INET) 地址 = &((struct sockaddr_in*)p->ai_addr)->sin_addr;
        else if (p->ai_family == AF_INET6) 地址 = &((struct sockaddr_in6*)p->ai_addr)->sin6_addr;
        else continue;
        if (!inet_ntop(p->ai_family, 地址, 文本, sizeof(文本))) continue;
        int 字节 = (int)strlen(文本);
        if (位置 + 字节 + 2 > capacity) { freeaddrinfo(result); return RYRT_E_CAPACITY; }
        memcpy(out + 位置, 文本, (size_t)字节);
        位置 += 字节;
        out[位置++] = '\n';
    }
    freeaddrinfo(result);
    if (位置 > 0) 位置--;
    out[位置] = 0;
    return 位置;
}

typedef struct {
    HANDLE 进程;
} 进程对象;

int ryrt32_process_create(const char* program_utf8, const char* args_lines_utf8) {
    wchar_t* 程序 = utf8_to_wide(program_utf8);
    if (!程序) return RYRT_E_UTF8;
    int 构造码 = RYRT_OK;
    wchar_t* 命令行 = 构造命令行(程序, args_lines_utf8 ? args_lines_utf8 : "", &构造码);
    if (!命令行) { free(程序); return 构造码; }
    wchar_t* 环境块 = NULL;
    if (待用环境有效) {
        环境块 = 待用环境;
        待用环境 = NULL;
        待用环境有效 = 0;
    }
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    memset(&pi, 0, sizeof(pi));
    DWORD 标志 = CREATE_NO_WINDOW;
    if (环境块) 标志 |= CREATE_UNICODE_ENVIRONMENT;
    BOOL ok = CreateProcessW(程序, 命令行, NULL, NULL, FALSE, 标志, 环境块, NULL, &si, &pi);
    DWORD e = GetLastError();
    free(环境块);
    free(命令行);
    free(程序);
    if (!ok) { SetLastError(e); return 进程错误(e); }
    CloseHandle(pi.hThread);
    进程对象* 对象 = (进程对象*)malloc(sizeof(进程对象));
    if (!对象) {
        TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hProcess);
        return RYRT_E_NOMEM;
    }
    对象->进程 = pi.hProcess;
    int64_t 句柄 = 句柄登记(对象, RYRT_句柄_进程, RYRT_权_等待 | RYRT_权_控制);
    if (句柄 < 0) {
        CloseHandle(pi.hProcess);
        free(对象);
        return (int)句柄;
    }
    return (int)句柄;
}

int ryrt32_process_create_inherit(const char* program_utf8, const char* args_lines_utf8,
                                  int inherit_handle) {
    void* 继承对象 = NULL;
    int rc = 句柄解析((int64_t)inherit_handle, RYRT_句柄_同步, RYRT_权_等待, &继承对象);
    if (rc != RYRT_OK) return rc;
    HANDLE 继承 = (HANDLE)继承对象;

    wchar_t* 程序 = utf8_to_wide(program_utf8);
    if (!程序) return RYRT_E_UTF8;
    int 构造码 = RYRT_OK;
    wchar_t* 命令行 = 构造命令行(程序, args_lines_utf8 ? args_lines_utf8 : "", &构造码);
    if (!命令行) { free(程序); return 构造码; }
    wchar_t* 环境块 = NULL;
    if (待用环境有效) {
        环境块 = 待用环境;
        待用环境 = NULL;
        待用环境有效 = 0;
    }
    // 只给白名单里的句柄开可继承位；创建后立即恢复原标志。
    DWORD 旧标志 = 0;
    int 置位 = GetHandleInformation(继承, &旧标志) &&
               SetHandleInformation(继承, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
    if (!置位) {
        free(环境块);
        free(命令行);
        free(程序);
        return RYRT_E_IO;
    }
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    memset(&pi, 0, sizeof(pi));
    DWORD 标志 = CREATE_NO_WINDOW;
    if (环境块) 标志 |= CREATE_UNICODE_ENVIRONMENT;
    BOOL ok = CreateProcessW(程序, 命令行, NULL, NULL, TRUE, 标志, 环境块, NULL, &si, &pi);
    DWORD e = GetLastError();
    SetHandleInformation(继承, HANDLE_FLAG_INHERIT, 旧标志 & HANDLE_FLAG_INHERIT);
    free(环境块);
    free(命令行);
    free(程序);
    if (!ok) { SetLastError(e); return 进程错误(e); }
    CloseHandle(pi.hThread);
    进程对象* 对象 = (进程对象*)malloc(sizeof(进程对象));
    if (!对象) {
        TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hProcess);
        return RYRT_E_NOMEM;
    }
    对象->进程 = pi.hProcess;
    int64_t 句柄 = 句柄登记(对象, RYRT_句柄_进程, RYRT_权_等待 | RYRT_权_控制);
    if (句柄 < 0) {
        CloseHandle(pi.hProcess);
        free(对象);
        return (int)句柄;
    }
    return (int)句柄;
}

int ryrt32_process_wait(int handle, int timeout_ms, int* out_exit) {
    if (out_exit) *out_exit = -1;
    void* 对象 = NULL;
    int rc = 句柄解析((int64_t)handle, RYRT_句柄_进程, RYRT_权_等待, &对象);
    if (rc != RYRT_OK) return rc;
    进程对象* 进程 = (进程对象*)对象;
    DWORD 等 = timeout_ms < 0 ? INFINITE : (DWORD)timeout_ms;
    DWORD r = WaitForSingleObject(进程->进程, 等);
    if (r == WAIT_TIMEOUT) return RYRT_E_TIMEOUT;
    if (r != WAIT_OBJECT_0) return RYRT_E_IO;
    DWORD 码 = 0;
    if (!GetExitCodeProcess(进程->进程, &码)) return RYRT_E_IO;
    if (out_exit) *out_exit = (int)码;
    return RYRT_OK;
}

int ryrt32_process_terminate(int handle) {
    void* 对象 = NULL;
    int rc = 句柄解析((int64_t)handle, RYRT_句柄_进程, RYRT_权_控制, &对象);
    if (rc != RYRT_OK) return rc;
    进程对象* 进程 = (进程对象*)对象;
    return TerminateProcess(进程->进程, 1) ? RYRT_OK : RYRT_E_IO;
}

int ryrt32_process_close(int handle) {
    void* 对象 = NULL;
    int rc = 句柄摘除((int64_t)handle, RYRT_句柄_进程, &对象);
    if (rc != RYRT_OK) return rc;
    进程对象* 进程 = (进程对象*)对象;
    int 结果 = CloseHandle(进程->进程) ? RYRT_OK : RYRT_E_IO;
    free(进程);
    return 结果;
}

// ------------------------------------------------------------------
// P3 扩展：完整地址 / UDP
// ------------------------------------------------------------------

// sockaddr → "ip:port"（IPv6 加方括号）；返回字节数。
static int 地址文本(const struct sockaddr* 地址, char* out, int capacity) {
    if (!out || capacity <= 0) return RYRT_E_INVALID;
    char 主机[64];
    int 端口 = 0;
    int 族 = 地址->sa_family;
    if (族 == AF_INET) {
        const struct sockaddr_in* a = (const struct sockaddr_in*)地址;
        if (!inet_ntop(AF_INET, (void*)&a->sin_addr, 主机, sizeof(主机))) return 网络错误();
        端口 = (int)ntohs(a->sin_port);
    } else if (族 == AF_INET6) {
        const struct sockaddr_in6* a = (const struct sockaddr_in6*)地址;
        if (!inet_ntop(AF_INET6, (void*)&a->sin6_addr, 主机, sizeof(主机))) return 网络错误();
        端口 = (int)ntohs(a->sin6_port);
    } else {
        return RYRT_E_UNSUPPORTED;
    }
    char 文本[96];
    if (族 == AF_INET6) snprintf(文本, sizeof(文本), "[%s]:%d", 主机, 端口);
    else snprintf(文本, sizeof(文本), "%s:%d", 主机, 端口);
    int 长 = (int)strlen(文本);
    if (长 + 1 > capacity) return RYRT_E_CAPACITY;
    memcpy(out, 文本, (size_t)长 + 1);
    return 长;
}

int ryrt32_net_local_addr(int sock, char* out, int capacity) {
    SOCKET s = INVALID_SOCKET;
    int rc = 取套接字(sock, 0, &s);
    if (rc != RYRT_OK) return rc;
    struct sockaddr_storage 地址;
    int 长 = (int)sizeof(地址);
    if (getsockname(s, (struct sockaddr*)&地址, &长) != 0) return 网络错误();
    return 地址文本((struct sockaddr*)&地址, out, capacity);
}

int ryrt32_net_peer_addr(int sock, char* out, int capacity) {
    SOCKET s = INVALID_SOCKET;
    int rc = 取套接字(sock, 0, &s);
    if (rc != RYRT_OK) return rc;
    struct sockaddr_storage 地址;
    int 长 = (int)sizeof(地址);
    if (getpeername(s, (struct sockaddr*)&地址, &长) != 0) return 网络错误();
    return 地址文本((struct sockaddr*)&地址, out, capacity);
}

int ryrt32_udp_open(void) {
    ensure_wsa();
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) return 网络错误();
    int64_t 句柄 = 句柄登记((void*)(intptr_t)s, RYRT_句柄_套接字,
                            RYRT_权_读 | RYRT_权_写 | RYRT_权_控制);
    if (句柄 < 0) { closesocket(s); return (int)句柄; }
    return (int)句柄;
}

int ryrt32_udp_bind(int sock, int port) {
    if (port < 0 || port > 65535) return RYRT_E_INVALID;
    SOCKET s = INVALID_SOCKET;
    int rc = 取套接字(sock, RYRT_权_控制, &s);
    if (rc != RYRT_OK) return rc;
    struct sockaddr_in 地址;
    memset(&地址, 0, sizeof(地址));
    地址.sin_family = AF_INET;
    地址.sin_addr.s_addr = INADDR_ANY;
    地址.sin_port = htons((u_short)port);
    if (bind(s, (struct sockaddr*)&地址, sizeof(地址)) != 0) return 网络错误();
    return RYRT_OK;
}

int ryrt32_udp_send_to(int sock, const char* host, int port, const char* text) {
    if (!host || !text || port <= 0 || port > 65535) return RYRT_E_INVALID;
    SOCKET s = INVALID_SOCKET;
    int rc = 取套接字(sock, RYRT_权_写, &s);
    if (rc != RYRT_OK) return rc;
    ensure_wsa();
    char 端口文本[16];
    snprintf(端口文本, sizeof(端口文本), "%d", port);
    struct addrinfo hints;
    struct addrinfo* result = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_protocol = IPPROTO_UDP;
    if (getaddrinfo(host, 端口文本, &hints, &result) != 0) return RYRT_E_RESOLVE;
    int 长度 = (int)strlen(text);
    int 结果 = RYRT_E_RESOLVE;
    for (struct addrinfo* p = result; p; p = p->ai_next) {
        int n = sendto(s, text, 长度, 0, p->ai_addr, (int)p->ai_addrlen);
        if (n != SOCKET_ERROR) { 结果 = n; break; }
        结果 = 网络错误();
    }
    freeaddrinfo(result);
    return 结果;
}

int ryrt32_udp_recv_from(int sock, void* buf, int len, char* out_addr) {
    if (len < 0 || (!buf && len > 0)) return RYRT_E_INVALID;
    SOCKET s = INVALID_SOCKET;
    int rc = 取套接字(sock, RYRT_权_读, &s);
    if (rc != RYRT_OK) return rc;
    struct sockaddr_storage 来自;
    int 来自长 = (int)sizeof(来自);
    int n = recvfrom(s, (char*)buf, len, 0, (struct sockaddr*)&来自, &来自长);
    if (n == SOCKET_ERROR) return 网络错误();
    if (out_addr) 地址文本((struct sockaddr*)&来自, out_addr, 64);
    return n;
}
