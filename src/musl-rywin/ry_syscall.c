/* rysys musl 移植层：Linux syscall 号 → Win32。
 *
 * 关键约束：Windows x64 是 LLP64（long 32 位），musl 假定 LP64。
 * 因此所有 syscall 参数/返回值统一用 intptr_t（见 include/syscall_arch.h），
 * 并且移植版 bits/alltypes.h 把 _Addr/_Int64 定义成 long long。
 *
 * 当前实现范围：标准输入输出、文件打开/读写/定位/状态、内存映射、
 * 时间、随机数、退出、同步占位等。未实现的返回 -ENOSYS。
 */
#include <stdint.h>
#include <sys/syscall.h>
#include <errno.h>

#define WINAPI __stdcall

typedef void *HANDLE;

__declspec(dllimport) HANDLE WINAPI GetStdHandle(unsigned long);
__declspec(dllimport) int WINAPI WriteFile(HANDLE, const void *, unsigned long, unsigned long *, void *);
__declspec(dllimport) int WINAPI ReadFile(HANDLE, void *, unsigned long, unsigned long *, void *);
__declspec(dllimport) int WINAPI CloseHandle(HANDLE);
__declspec(dllimport) HANDLE WINAPI CreateFileW(const unsigned short *, unsigned long, unsigned long,
                                                void *, unsigned long, unsigned long, HANDLE);
__declspec(dllimport) int WINAPI DeleteFileW(const unsigned short *);
__declspec(dllimport) int WINAPI SetFilePointerEx(HANDLE, long long, long long *, unsigned long);
__declspec(dllimport) int WINAPI GetFileSizeEx(HANDLE, long long *);
__declspec(dllimport) int WINAPI FlushFileBuffers(HANDLE);
__declspec(dllimport) int WINAPI GetFileType(HANDLE);
__declspec(dllimport) unsigned long WINAPI GetCurrentDirectoryW(unsigned long, unsigned short *);
__declspec(dllimport) int WINAPI MultiByteToWideChar(unsigned, unsigned long, const char *, int, unsigned short *, int);
__declspec(dllimport) int WINAPI WideCharToMultiByte(unsigned, unsigned long, const unsigned short *, int, char *, int, const char *, int *);
__declspec(dllimport) void WINAPI ExitProcess(unsigned);
__declspec(dllimport) void *WINAPI VirtualAlloc(void *, unsigned long long, unsigned long, unsigned long);
__declspec(dllimport) int WINAPI VirtualFree(void *, unsigned long long, unsigned long);
__declspec(dllimport) unsigned long long WINAPI GetTickCount64(void);
__declspec(dllimport) void WINAPI GetSystemTimeAsFileTime(void *);
__declspec(dllimport) unsigned long WINAPI GetLastError(void);
__declspec(dllimport) void WINAPI Sleep(unsigned long);
__declspec(dllimport) int WINAPI SwitchToThread(void);
__declspec(dllimport) unsigned char WINAPI SystemFunction036(void *, unsigned long);
__declspec(dllimport) int WINAPI CreateDirectoryW(const unsigned short *, void *);
__declspec(dllimport) int WINAPI RemoveDirectoryW(const unsigned short *);
__declspec(dllimport) int WINAPI MoveFileExW(const unsigned short *, const unsigned short *, unsigned long);
__declspec(dllimport) unsigned long WINAPI GetFileAttributesW(const unsigned short *);
__declspec(dllimport) int WINAPI SetCurrentDirectoryW(const unsigned short *);
__declspec(dllimport) int WINAPI CreatePipe(HANDLE *, HANDLE *, void *, unsigned long);
__declspec(dllimport) int WINAPI DuplicateHandle(HANDLE, HANDLE, HANDLE, HANDLE *, unsigned long, int, unsigned long);
__declspec(dllimport) HANDLE WINAPI GetCurrentProcess(void);
__declspec(dllimport) unsigned long WINAPI GetCurrentProcessId(void);
__declspec(dllimport) unsigned long WINAPI GetCurrentThreadId(void);
__declspec(dllimport) void *WINAPI LoadLibraryA(const char *);
__declspec(dllimport) void *WINAPI GetProcAddress(void *, const char *);
__declspec(dllimport) unsigned long WINAPI WaitForSingleObject(HANDLE, unsigned long);
__declspec(dllimport) HANDLE WINAPI CreateThread(void *, unsigned long long,
	unsigned long (WINAPI *)(void *), void *, unsigned long, unsigned long *);
__declspec(dllimport) unsigned long WINAPI ResumeThread(HANDLE);
__declspec(dllimport) void WINAPI ExitThread(unsigned long);
__declspec(dllimport) unsigned long WINAPI TlsAlloc(void);
__declspec(dllimport) void *WINAPI TlsGetValue(unsigned long);
__declspec(dllimport) int WINAPI TlsSetValue(unsigned long, void *);
__declspec(dllimport) HANDLE WINAPI GetProcessHeap(void);
__declspec(dllimport) void *WINAPI HeapAlloc(HANDLE, unsigned long, unsigned long long);
__declspec(dllimport) int WINAPI HeapFree(HANDLE, unsigned long, void *);
__declspec(dllimport) int WINAPI CreateProcessW(const unsigned short *, unsigned short *, void *, void *,
                                                int, unsigned long, void *, const unsigned short *,
                                                void *, void *);
__declspec(dllimport) int WINAPI GetExitCodeProcess(HANDLE, unsigned long *);
__declspec(dllimport) unsigned short *WINAPI GetEnvironmentStringsW(void);
__declspec(dllimport) int WINAPI FreeEnvironmentStringsW(unsigned short *);
__declspec(dllimport) unsigned long WINAPI GetEnvironmentVariableW(const unsigned short *, unsigned short *, unsigned long);

#define STD_OUTPUT_HANDLE ((unsigned long)-11)
#define STD_ERROR_HANDLE  ((unsigned long)-12)
#define STD_INPUT_HANDLE  ((unsigned long)-10)

#define MEM_COMMIT  0x1000
#define MEM_RESERVE 0x2000
#define MEM_RELEASE 0x8000
#define PAGE_READWRITE 0x04

#define GENERIC_READ    0x80000000u
#define GENERIC_WRITE   0x40000000u
#define FILE_SHARE_ALL  0x00000007u
#define OPEN_EXISTING       3
#define OPEN_ALWAYS         4
#define CREATE_ALWAYS       2
#define CREATE_NEW          1
#define TRUNCATE_EXISTING   5
#define FILE_ATTRIBUTE_NORMAL 0x80
#define FILE_BEGIN 0
#define FILE_END   2

#define AT_FDCWD (-100)
#define AT_REMOVEDIR 0x200
#define MOVEFILE_REPLACE_EXISTING 1
#define DUPLICATE_SAME_ACCESS 2
#define INVALID_FILE_ATTRIBUTES 0xFFFFFFFFu

/* musl 的 fcntl 命令号（Linux） */
#define RY_F_DUPFD 0
#define RY_F_GETFD 1
#define RY_F_SETFD 2
#define RY_F_GETFL 3
#define RY_F_SETFL 4
#define RY_F_DUPFD_CLOEXEC 1030

/* musl O_* 值（Linux x86_64） */
#define RY_O_WRONLY  1
#define RY_O_RDWR    2
#define RY_O_CREAT   64
#define RY_O_EXCL    128
#define RY_O_TRUNC   512
#define RY_O_APPEND  1024

struct ry_timespec { long long tv_sec; long tv_nsec; };
struct ry_timeval  { long long tv_sec; long tv_usec; };
struct ry_filetime { unsigned long low; unsigned long high; };
/* musl 的 kstat 布局（arch/x86_64/kstat.h），供 stat/lstat/fstat/fstatat 填充 */
struct ry_kstat {
	unsigned long long st_dev, st_ino, st_nlink;
	unsigned st_mode, st_uid, st_gid, __pad0;
	unsigned long long st_rdev;
	long long st_size;
	long st_blksize;
	long long st_blocks;
	long st_atime_sec, st_atime_nsec;
	long st_mtime_sec, st_mtime_nsec;
	long st_ctime_sec, st_ctime_nsec;
	long __unused[3];
};

/* 文件描述符表：0/1/2 是标准流（可被 dup2 覆盖），>=3 对应句柄 */
#define RY_MAX_FD 64
static HANDLE ry_fd[RY_MAX_FD];
static unsigned char ry_fd_sock[RY_MAX_FD];
static HANDLE ry_std[3];

/* 线程 TLS 槽（在 __set_thread_area 中分配） */
static unsigned long ry_tls_index;
static unsigned long ry_ctid_index;
static int ry_tls_ok;
static unsigned char *ry_main_tp;
/* 主线程 id：execve 会以子进程退出码结束当前进程，只允许在主线程上做 */
static unsigned long ry_main_tid;
static int ry_main_tid_valid;

/* 调试追踪：输出到 stderr，每个 syscall 一个字母（临时，-DRY_TRACE 启用） */
#ifdef RY_TRACE
static void ry_trace(char c)
{
	unsigned long d;
	static char b[1];
	b[0] = c;
	WriteFile(GetStdHandle(STD_ERROR_HANDLE), b, 1, &d, 0);
}
static void ry_tracehex(intptr_t v)
{
	char b[20];
	unsigned long d;
	int i;
	b[0] = '[';
	for (i = 0; i < 16; i++) {
		unsigned x = (unsigned)(((unsigned long long)v >> ((15 - i) * 4)) & 0xf);
		b[1 + i] = (char)(x < 10 ? '0' + x : 'a' + x - 10);
	}
	b[17] = ']';
	WriteFile(GetStdHandle(STD_ERROR_HANDLE), b, 18, &d, 0);
}
#else
#define ry_trace(c) ((void)0)
#define ry_tracehex(v) ((void)0)
#endif

static HANDLE ry_get_handle(intptr_t fd){
	if (fd >= 0 && fd < 3) {
		if (ry_std[fd]) return ry_std[fd];
		return GetStdHandle(fd == 0 ? STD_INPUT_HANDLE
		                          : (fd == 1 ? STD_OUTPUT_HANDLE : STD_ERROR_HANDLE));
	}
	if (fd >= 3 && fd < 3 + RY_MAX_FD) return ry_fd[fd - 3];
	return 0;
}

static intptr_t ry_new_fd(HANDLE h)
{
	intptr_t i;
	for (i = 0; i < RY_MAX_FD; i++) {
		if (!ry_fd[i]) { ry_fd[i] = h; return i + 3; }
	}
	return -EMFILE;
}

static int ry_errno_from_win(unsigned long e)
{
	switch (e) {
	case 2: case 3: return ENOENT;
	case 5: return EACCES;
	case 80: case 183: return EEXIST;
	case 112: return ENOSPC;
	case 193: case 216: return ENOEXEC;   /* ERROR_BAD_EXE_FORMAT / MACHINE_TYPE_MISMATCH */
	default: return EIO;
	}
}

static int ry_utf8_to_wide(const char *s, unsigned short *out, int cap)
{
	return MultiByteToWideChar(65001 /*CP_UTF8*/, 0, s, -1, out, cap);
}

/* POSIX 路径转 Win32 路径：/d/a/b -> D:\a\b；相对路径只统一分隔符。
 * 单独一个字母段（/d）按盘符处理；其余以 / 开头的按当前盘根目录处理。 */
static int ry_path_to_wide(const char *s, unsigned short *out, int cap)
{
	char tmp[2048];
	int i = 0, j = 0;
	if (!s) return 0;
	if (s[0] == '/') {
		if (s[1] && (s[2] == '/' || s[2] == 0) &&
		    ((s[1] >= 'a' && s[1] <= 'z') || (s[1] >= 'A' && s[1] <= 'Z'))) {
			tmp[j++] = (char)((s[1] >= 'a' && s[1] <= 'z') ? s[1] - 'a' + 'A' : s[1]);
			tmp[j++] = ':';
			tmp[j++] = '\\';
			i = (s[2] == '/') ? 3 : 2;
		} else {
			tmp[j++] = '\\';
			i = 1;
		}
	}
	for (; s[i] && j < (int)sizeof tmp - 1; i++)
		tmp[j++] = (s[i] == '/') ? '\\' : s[i];
	tmp[j] = 0;
	return ry_utf8_to_wide(tmp, out, cap);
}

static long long ry_filetime_to_unix_100ns(void)
{
	struct ry_filetime ft;
	unsigned long long t;
	GetSystemTimeAsFileTime(&ft);
	t = ((unsigned long long)ft.high << 32) | ft.low; /* 1601 起的 100ns */
	return (long long)(t - 116444736000000000ULL);
}

/* openat(dirfd, path, flags, mode) */
static intptr_t ry_openat(intptr_t path, intptr_t flags)
{
	static unsigned short wpath[1024];
	unsigned long access, creation;
	HANDLE h;

	if (!ry_path_to_wide((const char *)path, wpath, 1024)) return -ENOENT;

	if ((flags & 3) == RY_O_WRONLY) access = GENERIC_WRITE;
	else if ((flags & 3) == RY_O_RDWR) access = GENERIC_READ | GENERIC_WRITE;
	else access = GENERIC_READ;

	if ((flags & RY_O_CREAT) && (flags & RY_O_TRUNC)) creation = CREATE_ALWAYS;
	else if (flags & RY_O_CREAT) creation = (flags & RY_O_EXCL) ? CREATE_NEW : OPEN_ALWAYS;
	else if (flags & RY_O_TRUNC) creation = TRUNCATE_EXISTING;
	else creation = OPEN_EXISTING;

	h = CreateFileW(wpath, access, FILE_SHARE_ALL, 0, creation, FILE_ATTRIBUTE_NORMAL, 0);
	if (h == (HANDLE)-1) return -ry_errno_from_win(GetLastError());

	if (flags & RY_O_APPEND) {
		long long end = 0;
		SetFilePointerEx(h, end, 0, FILE_END);
	}
	return ry_new_fd(h);
}

/* dup：复制 oldfd 到 >= minfd 的空槽 */
static intptr_t ry_dup_min(intptr_t oldfd, intptr_t minfd)
{
	HANDLE h = ry_get_handle(oldfd), nh = 0;
	intptr_t i;
	if (!h) return -EBADF;
	if (!DuplicateHandle(GetCurrentProcess(), h, GetCurrentProcess(), &nh, 0, 0,
	                     DUPLICATE_SAME_ACCESS))
		return -EIO;
	if (minfd < 3) minfd = 3;
	for (i = minfd - 3; i < RY_MAX_FD; i++) {
		if (!ry_fd[i]) { ry_fd[i] = nh; return i + 3; }
	}
	CloseHandle(nh);
	return -EMFILE;
}

/* dup2/dup3：把 oldfd 复制到指定 newfd（可覆盖 0/1/2） */
static intptr_t ry_dup_to(intptr_t oldfd, intptr_t newfd)
{
	HANDLE h, nh = 0;
	if (oldfd == newfd) return ry_get_handle(oldfd) ? newfd : -EBADF;
	h = ry_get_handle(oldfd);
	if (!h) return -EBADF;
	if (newfd < 0 || newfd >= 3 + RY_MAX_FD) return -EBADF;
	if (!DuplicateHandle(GetCurrentProcess(), h, GetCurrentProcess(), &nh, 0, 0,
	                     DUPLICATE_SAME_ACCESS))
		return -EIO;
	if (newfd < 3) {
		if (ry_std[newfd]) CloseHandle(ry_std[newfd]);
		ry_std[newfd] = nh;
	} else {
		if (ry_fd[newfd - 3]) CloseHandle(ry_fd[newfd - 3]);
		ry_fd[newfd - 3] = nh;
	}
	return newfd;
}

static intptr_t ry_pipe(intptr_t fds)
{
	HANDLE r = 0, w = 0;
	int *out = (int *)fds;
	intptr_t fr, fw;
	if (!CreatePipe(&r, &w, 0, 0)) return -EIO;
	fr = ry_new_fd(r);
	if (fr < 0) { CloseHandle(r); CloseHandle(w); return fr; }
	fw = ry_new_fd(w);
	if (fw < 0) {
		ry_fd[fr - 3] = 0;
		CloseHandle(r);
		CloseHandle(w);
		return fw;
	}
	out[0] = (int)fr;
	out[1] = (int)fw;
	return 0;
}

static intptr_t ry_mkdirat(intptr_t path)
{
	static unsigned short wpath[1024];
	if (!ry_path_to_wide((const char *)path, wpath, 1024)) return -ENOENT;
	if (!CreateDirectoryW(wpath, 0)) return -ry_errno_from_win(GetLastError());
	return 0;
}

static intptr_t ry_renameat(intptr_t oldpath, intptr_t newpath)
{
	static unsigned short wold[1024], wnew[1024];
	if (!ry_path_to_wide((const char *)oldpath, wold, 1024)) return -ENOENT;
	if (!ry_path_to_wide((const char *)newpath, wnew, 1024)) return -ENOENT;
	if (!MoveFileExW(wold, wnew, MOVEFILE_REPLACE_EXISTING))
		return -ry_errno_from_win(GetLastError());
	return 0;
}

static intptr_t ry_chdir(intptr_t path)
{
	static unsigned short wpath[1024];
	if (!ry_path_to_wide((const char *)path, wpath, 1024)) return -ENOENT;
	if (!SetCurrentDirectoryW(wpath)) return -ry_errno_from_win(GetLastError());
	return 0;
}

static intptr_t ry_faccessat(intptr_t path)
{
	static unsigned short wpath[1024];
	if (!ry_path_to_wide((const char *)path, wpath, 1024)) return -ENOENT;
	if (GetFileAttributesW(wpath) == INVALID_FILE_ATTRIBUTES)
		return -ry_errno_from_win(GetLastError());
	return 0;
}

/* ---------------- 套接字（ws2_32 动态加载，避免额外导入库） ---------------- */

#define RY_FIONBIO 0x8004667eL

/* Linux 与 WinSock 的 poll 事件位不同，需双向翻译 */
#define RY_POLLIN   0x001
#define RY_POLLPRI  0x002
#define RY_POLLOUT  0x004
#define RY_POLLERR  0x008
#define RY_POLLHUP  0x010
#define RY_POLLNVAL 0x020

#define WIN_POLLRDNORM 0x0100
#define WIN_POLLRDBAND 0x0200
#define WIN_POLLWRNORM 0x0010
#define WIN_POLLWRBAND 0x0020
#define WIN_POLLERR    0x0001
#define WIN_POLLHUP    0x0002
#define WIN_POLLNVAL   0x0004

struct ry_pollfd { int fd; short events; short revents; };
struct ry_wsapollfd { uintptr_t fd; short events; short revents; };
struct ry_thread_start { int (*func)(void *); void *arg; void *tls; int *ctid; };

struct ry_wsadata {
	unsigned short wVersion, wHighVersion;
	char szDescription[257], szSystemStatus[129];
	unsigned short iMaxSockets, iMaxUdpDg;
	char *lpVendorInfo;
};

static int ry_ws_ready;
static int (WINAPI *p_WSAStartup)(unsigned short, struct ry_wsadata *);
static int (WINAPI *p_WSAGetLastError)(void);
static uintptr_t (WINAPI *p_socket)(int, int, int);
static int (WINAPI *p_bind)(uintptr_t, const void *, int);
static int (WINAPI *p_listen)(uintptr_t, int);
static uintptr_t (WINAPI *p_accept)(uintptr_t, void *, int *);
static int (WINAPI *p_connect)(uintptr_t, const void *, int);
static int (WINAPI *p_sendto)(uintptr_t, const char *, int, int, const void *, int);
static int (WINAPI *p_recvfrom)(uintptr_t, char *, int, int, void *, int *);
static int (WINAPI *p_setsockopt)(uintptr_t, int, int, const char *, int);
static int (WINAPI *p_getsockopt)(uintptr_t, int, int, char *, int *);
static int (WINAPI *p_shutdown)(uintptr_t, int);
static int (WINAPI *p_closesocket)(uintptr_t);
static int (WINAPI *p_getsockname)(uintptr_t, void *, int *);
static int (WINAPI *p_getpeername)(uintptr_t, void *, int *);
static int (WINAPI *p_ioctlsocket)(uintptr_t, long, unsigned long *);
static int (WINAPI *p_WSAPoll)(void *, unsigned long, int);

static int ry_ws_init(void)
{
	void *lib;
	struct ry_wsadata d;
	if (ry_ws_ready) return 0;
	lib = LoadLibraryA("ws2_32.dll");
	if (!lib) return -EIO;
	p_WSAStartup = (int (WINAPI *)(unsigned short, struct ry_wsadata *))
		GetProcAddress(lib, "WSAStartup");
	p_WSAGetLastError = (int (WINAPI *)(void))GetProcAddress(lib, "WSAGetLastError");
	p_socket = (uintptr_t (WINAPI *)(int, int, int))GetProcAddress(lib, "socket");
	p_bind = (int (WINAPI *)(uintptr_t, const void *, int))GetProcAddress(lib, "bind");
	p_listen = (int (WINAPI *)(uintptr_t, int))GetProcAddress(lib, "listen");
	p_accept = (uintptr_t (WINAPI *)(uintptr_t, void *, int *))GetProcAddress(lib, "accept");
	p_connect = (int (WINAPI *)(uintptr_t, const void *, int))GetProcAddress(lib, "connect");
	p_sendto = (int (WINAPI *)(uintptr_t, const char *, int, int, const void *, int))
		GetProcAddress(lib, "sendto");
	p_recvfrom = (int (WINAPI *)(uintptr_t, char *, int, int, void *, int *))
		GetProcAddress(lib, "recvfrom");
	p_setsockopt = (int (WINAPI *)(uintptr_t, int, int, const char *, int))
		GetProcAddress(lib, "setsockopt");
	p_getsockopt = (int (WINAPI *)(uintptr_t, int, int, char *, int *))
		GetProcAddress(lib, "getsockopt");
	p_shutdown = (int (WINAPI *)(uintptr_t, int))GetProcAddress(lib, "shutdown");
	p_closesocket = (int (WINAPI *)(uintptr_t))GetProcAddress(lib, "closesocket");
	p_getsockname = (int (WINAPI *)(uintptr_t, void *, int *))GetProcAddress(lib, "getsockname");
	p_getpeername = (int (WINAPI *)(uintptr_t, void *, int *))GetProcAddress(lib, "getpeername");
	p_ioctlsocket = (int (WINAPI *)(uintptr_t, long, unsigned long *))
		GetProcAddress(lib, "ioctlsocket");
	p_WSAPoll = (int (WINAPI *)(void *, unsigned long, int))GetProcAddress(lib, "WSAPoll");
	if (!p_WSAStartup || !p_WSAGetLastError || !p_socket || !p_bind || !p_listen ||
	    !p_accept || !p_connect || !p_sendto || !p_recvfrom || !p_setsockopt ||
	    !p_getsockopt || !p_shutdown || !p_closesocket || !p_getsockname ||
	    !p_getpeername || !p_ioctlsocket || !p_WSAPoll)
		return -EIO;
	if (p_WSAStartup(0x0202, &d)) return -EIO;
	ry_ws_ready = 1;
	return 0;
}

static int ry_fd_is_sock(intptr_t fd)
{
	return fd >= 3 && fd < 3 + RY_MAX_FD && ry_fd_sock[fd - 3];
}

static uintptr_t ry_sock_handle(intptr_t fd)
{
	return (uintptr_t)ry_fd[fd - 3];
}

static int ry_errno_from_wsa(void)
{
	unsigned long e = (unsigned long)p_WSAGetLastError();
	switch (e) {
	case 10013: return EACCES;
	case 10047: return EAFNOSUPPORT;
	case 10048: return EADDRINUSE;
	case 10049: return EADDRNOTAVAIL;
	case 10035: return EAGAIN;
	case 10036: return EINPROGRESS;
	case 10037: return EALREADY;
	case 10038: return EBADF;
	case 10039: return EDESTADDRREQ;
	case 10040: return EMSGSIZE;
	case 10042: return ENOPROTOOPT;
	case 10043: return EPROTONOSUPPORT;
	case 10045: return EOPNOTSUPP;
	case 10050: return ENETDOWN;
	case 10051: return ENETUNREACH;
	case 10052: return ENETRESET;
	case 10053: return ECONNABORTED;
	case 10054: return ECONNRESET;
	case 10055: return ENOBUFS;
	case 10056: return EISCONN;
	case 10057: return ENOTCONN;
	case 10058: return ESHUTDOWN;
	case 10060: return ETIMEDOUT;
	case 10061: return ECONNREFUSED;
	case 10062: return ELOOP;
	case 10063: return ENAMETOOLONG;
	case 10064: return EHOSTDOWN;
	case 10065: return EHOSTUNREACH;
	default: return EIO;
	}
}

static int ry_sock_level(int level)
{
	return level == 1 ? 0xffff : level;   /* SOL_SOCKET */
}

static int ry_sock_opt(int level, int opt)
{
	if (level != 1) {
		if (level == 0 && opt == 2) return 4;   /* IP_TTL */
		return opt;
	}
	switch (opt) {
	case 2:  return 4;        /* SO_REUSEADDR */
	case 3:  return 0x1008;   /* SO_TYPE */
	case 4:  return 0x1007;   /* SO_ERROR */
	case 6:  return 0x0020;   /* SO_BROADCAST */
	case 7:  return 0x1001;   /* SO_SNDBUF */
	case 8:  return 0x1002;   /* SO_RCVBUF */
	case 9:  return 8;        /* SO_KEEPALIVE */
	case 10: return 0x1009;   /* SO_OOBINLINE */
	case 13: return 0x0080;   /* SO_LINGER */
	case 15: return 4;        /* SO_REUSEPORT -> SO_REUSEADDR */
	case 20: return 0x1006;   /* SO_RCVTIMEO */
	case 21: return 0x1005;   /* SO_SNDTIMEO */
	default: return opt;
	}
}

/* poll 实现：socket 用 WSAPoll，管道/控制台用 WaitForSingleObject，磁盘文件恒就绪。
 * 混合集合按 5ms 粒度轮询；timeout<0 表示无限等待。 */
static int ry_poll_impl(struct ry_pollfd *pf, unsigned long nfds, int timeout)
{
	static struct ry_wsapollfd wsf[256];
	static int wmap[256];
	int i, ready, nws, r;
	if (nfds > 256) return -EINVAL;
	if (ry_ws_init()) return -EIO;
	for (;;) {
		ready = 0;
		nws = 0;
		for (i = 0; i < (int)nfds; i++) {
			pf[i].revents = 0;
			if (pf[i].fd < 0) continue;
			if (ry_fd_is_sock(pf[i].fd)) {
				short we = 0;
				if (pf[i].events & RY_POLLIN) we |= WIN_POLLRDNORM | WIN_POLLRDBAND;
				if (pf[i].events & RY_POLLOUT) we |= WIN_POLLWRNORM | WIN_POLLWRBAND;
				if (pf[i].events & RY_POLLPRI) we |= 0x0400;
				wsf[nws].fd = ry_sock_handle(pf[i].fd);
				wsf[nws].events = we;
				wsf[nws].revents = 0;
				wmap[nws] = i;
				nws++;
			}
		}
		if (nws) {
			r = p_WSAPoll((void *)wsf, (unsigned long)nws, 0);
			if (r < 0) return -ry_errno_from_wsa();
			for (i = 0; i < nws; i++) {
				short we = wsf[i].revents, re = 0;
				int j = wmap[i];
				if (we & (WIN_POLLRDNORM | WIN_POLLRDBAND)) re |= RY_POLLIN;
				if (we & (WIN_POLLWRNORM | WIN_POLLWRBAND)) re |= RY_POLLOUT;
				if (we & WIN_POLLERR) re |= RY_POLLERR;
				if (we & WIN_POLLHUP) re |= RY_POLLHUP;
				if (we & WIN_POLLNVAL) re |= RY_POLLNVAL;
				pf[j].revents = re;
				if (re) ready++;
			}
		}
		for (i = 0; i < (int)nfds; i++) {
			HANDLE h;
			unsigned long type;
			if (pf[i].fd < 0 || ry_fd_is_sock(pf[i].fd)) continue;
			h = ry_get_handle(pf[i].fd);
			if (!h) { pf[i].revents = RY_POLLNVAL; ready++; continue; }
			type = GetFileType(h);
			if (type == 1) { /* FILE_TYPE_DISK：总是就绪 */
				pf[i].revents = (short)(pf[i].events & (RY_POLLIN | RY_POLLOUT));
				if (pf[i].revents) ready++;
				continue;
			}
			if (pf[i].events & RY_POLLOUT) { pf[i].revents |= RY_POLLOUT; ready++; }
			if ((pf[i].events & RY_POLLIN) && WaitForSingleObject(h, 0) == 0) {
				pf[i].revents |= RY_POLLIN;
				ready++;
			}
		}
		if (ready) return ready;
		if (timeout == 0) return 0;
		Sleep(5);
		if (timeout > 0) {
			timeout -= 5;
			if (timeout <= 0) return 0;
		}
	}
}

/* ---------------- 进程创建：CreateProcessW ---------------- */

#define RY_INFINITE 0xFFFFFFFFu
#define STARTF_USESTDHANDLES 0x100

struct ry_startupinfo {
	unsigned long cb;
	unsigned short *lpReserved, *lpDesktop, *lpTitle;
	unsigned long dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars,
	              dwFillAttribute, dwFlags;
	unsigned short wShowWindow, cbReserved2;
	unsigned char *lpReserved2;
	HANDLE hStdInput, hStdOutput, hStdError;
};

struct ry_process_info {
	HANDLE hProcess, hThread;
	unsigned long dwProcessId, dwThreadId;
};

static unsigned short ry_cmdline[8192];
static unsigned short ry_envbuf[16384];

/* 复制当前环境块并追加 RY_PPID=<本进程号>，供子进程的 getppid 使用。 */
static int ry_build_env(void)
{
	unsigned short *src = GetEnvironmentStringsW();
	int n = 0, cap = (int)(sizeof ry_envbuf / sizeof ry_envbuf[0]) - 32;
	unsigned long pid = GetCurrentProcessId();
	char num[16];
	int j = 0, k = 0, t;

	if (!src) return 0;
	while (src[j]) {
		if (src[j] == '=') {   /* "=C:=C:\..." 这类隐藏项不能出现在自定义环境块里 */
			while (src[j]) j++;
			j++;
			continue;
		}
		if (n + 2 >= cap) { FreeEnvironmentStringsW(src); return 0; }
		while (src[j]) ry_envbuf[n++] = src[j++];
		ry_envbuf[n++] = 0;
		j++;   /* 跳过这一项的结尾 NUL */
	}
	FreeEnvironmentStringsW(src);

	ry_envbuf[n++] = 'R'; ry_envbuf[n++] = 'Y'; ry_envbuf[n++] = '_';
	ry_envbuf[n++] = 'P'; ry_envbuf[n++] = 'P'; ry_envbuf[n++] = 'I';
	ry_envbuf[n++] = 'D'; ry_envbuf[n++] = '=';
	do { num[k++] = (char)('0' + pid % 10); pid /= 10; } while (pid);
	for (t = k - 1; t >= 0; t--) ry_envbuf[n++] = (unsigned short)num[t];
	ry_envbuf[n++] = 0;
	ry_envbuf[n++] = 0;
	return 1;
}

/* argv[] -> Windows 命令行：含空格/制表符/引号的参数用双引号包起来。
 * 内嵌引号不做转义（够用于常规命令行；需要时再补）。 */
static int ry_build_cmdline(char **argv)
{
	static unsigned short warg[2048];
	int cap = (int)(sizeof ry_cmdline / sizeof ry_cmdline[0]) - 2;
	int n = 0, i, j, len, needq;

	if (!argv || !argv[0]) return 0;
	for (i = 0; argv[i]; i++) {
		len = ry_utf8_to_wide(argv[i], warg, 2048);
		if (len <= 0) return 0;
		needq = 0;
		for (j = 0; warg[j]; j++)
			if (warg[j] == ' ' || warg[j] == '\t' || warg[j] == '"') needq = 1;
		if (i && n < cap) ry_cmdline[n++] = ' ';
		if (needq && n < cap) ry_cmdline[n++] = '"';
		for (j = 0; j < len - 1 && n < cap; j++) ry_cmdline[n++] = warg[j];
		if (needq && n < cap) ry_cmdline[n++] = '"';
	}
	ry_cmdline[n] = 0;
	return n > 0;
}

static long ry_getppid(void)
{
	static const unsigned short name[] = {'R','Y','_','P','P','I','D',0};
	unsigned short buf[16];
	unsigned long n = GetEnvironmentVariableW(name, buf, 16), i;
	long v = 0;
	if (!n || n >= 16) return 1;
	for (i = 0; i < n; i++) {
		if (buf[i] < '0' || buf[i] > '9') return 1;
		v = v * 10 + (long)(buf[i] - '0');
	}
	return v > 0 ? v : 1;
}

/* execve：Windows 无法替换当前映像，退化为「起子进程 → 等它结束 → 以它的退出码
 * 结束本进程」。因此在非主线程（例如 posix_spawn 的 vfork 子线程）上直接拒绝，
 * 否则会把父进程一起 ExitProcess 掉。 */
static intptr_t ry_execve(const char *path, char **argv)
{
	static unsigned short wpath[1024];
	struct ry_startupinfo si;
	struct ry_process_info pi;
	HANDLE oh[3], dh[3];
	unsigned long code = 0, werr;
	unsigned char *p = (unsigned char *)&si;
	unsigned int i;
	int k;

	if (ry_main_tid_valid && GetCurrentThreadId() != ry_main_tid) return -ENOSYS;
	if (!path || !ry_path_to_wide(path, wpath, 1024)) return -ENOENT;
	if (!ry_build_cmdline(argv)) return -EINVAL;
	if (!ry_build_env()) return -ENOMEM;

	/* STARTF_USESTDHANDLES 要求句柄可继承；当前标准流可能是不可继承的管道句柄，
	 * 先复制一份可继承的副本。 */
	oh[0] = ry_get_handle(0);
	oh[1] = ry_get_handle(1);
	oh[2] = ry_get_handle(2);
	for (k = 0; k < 3; k++) {
		dh[k] = 0;
		if (oh[k] && !DuplicateHandle(GetCurrentProcess(), oh[k], GetCurrentProcess(),
		                              &dh[k], 0, 1, DUPLICATE_SAME_ACCESS))
			dh[k] = oh[k];
	}

	for (i = 0; i < sizeof si; i++) p[i] = 0;
	si.cb = (unsigned long)sizeof si;
	si.dwFlags = STARTF_USESTDHANDLES;
	si.hStdInput = dh[0];
	si.hStdOutput = dh[1];
	si.hStdError = dh[2];
	/* 环境块是 UTF-16，必须带 CREATE_UNICODE_ENVIRONMENT，否则按 ANSI 解析报 87 */
	if (!CreateProcessW(wpath, ry_cmdline, 0, 0, 1, 0x400, ry_envbuf, 0, &si, &pi)) {
		werr = GetLastError();
		for (k = 0; k < 3; k++)
			if (dh[k] && dh[k] != oh[k]) CloseHandle(dh[k]);
		return -ry_errno_from_win(werr);
	}
	for (k = 0; k < 3; k++)
		if (dh[k] && dh[k] != oh[k]) CloseHandle(dh[k]);
	CloseHandle(pi.hThread);
	WaitForSingleObject(pi.hProcess, RY_INFINITE);
	GetExitCodeProcess(pi.hProcess, &code);
	CloseHandle(pi.hProcess);
	ExitProcess((unsigned)code);
	return 0;
}

/* 信号处置表：0 = SIG_DFL，1 = SIG_IGN，其它 = 处理函数指针。
 * Windows 没有内核信号投递路径，raise()/kill() 走 SYS_tgkill，这里同步执行处置：
 * 忽略→直接返回；自定义处理→同步调用；默认动作→按 POSIX 惯例以 128+信号 退出。 */
static unsigned long long ry_sig_动作[65];

static int ry_signal_raise(int sig)
{
	unsigned long long h;
	if (sig <= 0 || sig >= 65) return -EINVAL;
	h = ry_sig_动作[sig];
	if (h == 1) return 0;                                  /* SIG_IGN */
	if (h != 0) { ((void (*)(int))h)(sig); return 0; }      /* 用户处理函数 */
	switch (sig) {
	case 1: case 2: case 3: case 4: case 6: case 8: case 9:
	case 10: case 11: case 12: case 13: case 14: case 15:
		ExitProcess((unsigned)(128 + sig));                 /* 默认动作：终止 */
	default:
		return 0;                                          /* 其余默认忽略 */
	}
}

/* 可注入的文件 IO 后端：DLL 模式由 dll/ry_syscall_backend.c 提供强定义，
 * 纯静态 exe 不注册，始终走下面的 Win32 直连。
 * 注意：musl 的 features.h 会把 weak 定义成宏，这里必须写 __weak__。 */
__attribute__((__weak__))
int ry_syscall_backend(intptr_t n, intptr_t a1, intptr_t a2, intptr_t a3,
                       intptr_t a4, intptr_t a5, intptr_t a6, intptr_t *out)
{
	(void)n; (void)a1; (void)a2; (void)a3; (void)a4; (void)a5; (void)a6;
	(void)out;
	return 0;
}

intptr_t __ry_syscall6(intptr_t n, intptr_t a1, intptr_t a2, intptr_t a3,
                       intptr_t a4, intptr_t a5, intptr_t a6)
{
	intptr_t r;
	(void)a4; (void)a5; (void)a6;
	if (ry_syscall_backend(n, a1, a2, a3, a4, a5, a6, &r)) return r;
#ifdef RY_TRACE
	switch (n) {
	case SYS_mmap: ry_trace('M'); break;
	case SYS_munmap: ry_trace('U'); break;
	case SYS_mprotect: ry_trace('P'); break;
	case SYS_madvise: ry_trace('A'); break;
	case SYS_brk: ry_trace('B'); break;
	case SYS_set_tid_address: ry_trace('T'); break;
	case SYS_getrandom: ry_trace('R'); break;
	case SYS_futex: ry_trace('F'); break;
	}
#endif
	switch (n) {
	case SYS_read: {
		HANDLE h = ry_get_handle(a1);
		unsigned long done = 0;
		if (!h) return -EBADF;
		if (ry_fd_is_sock(a1)) {
			int r = p_recvfrom((uintptr_t)h, (char *)a2, (int)a3, 0, 0, 0);
			if (r < 0) return -ry_errno_from_wsa();
			return r;
		}
		if (!ReadFile(h, (void *)a2, (unsigned long)a3, &done, 0)) return -EIO;
		return (intptr_t)done;
	}
	case SYS_readv: {
		const uintptr_t *iov = (const uintptr_t *)a2;
		unsigned long cnt = (unsigned long)a3, i;
		intptr_t total = 0;
		HANDLE h = ry_get_handle(a1);
		if (!h) return -EBADF;
		if (ry_fd_is_sock(a1)) {
			for (i = 0; i < cnt; i++, iov += 2) {
				int done;
				if (!iov[1]) continue;
				done = p_recvfrom((uintptr_t)h, (char *)iov[0], (int)iov[1], 0, 0, 0);
				if (done < 0) {
					if (total) return total;
					return -ry_errno_from_wsa();
				}
				total += done;
				if ((unsigned long)done < iov[1]) break;
			}
			return total;
		}
		for (i = 0; i < cnt; i++, iov += 2) {
			unsigned long done = 0;
			if (!iov[1]) continue;
			if (!ReadFile(h, (void *)iov[0], (unsigned long)iov[1], &done, 0)) {
				if (total) return total;
				return -EIO;
			}
			total += (intptr_t)done;
			if (done < iov[1]) break;
		}
		return total;
	}
	case SYS_write: {
		HANDLE h = ry_get_handle(a1);
		unsigned long done = 0;
		if (!h) return -EBADF;
		if (ry_fd_is_sock(a1)) {
			int r = p_sendto((uintptr_t)h, (const char *)a2, (int)a3, 0, 0, 0);
			if (r < 0) return -ry_errno_from_wsa();
			return r;
		}
		if (!WriteFile(h, (const void *)a2, (unsigned long)a3, &done, 0)) return -EIO;
		return (intptr_t)done;
	}
	case SYS_writev: {
		/* struct iovec { void *base; size_t len; } —— size_t 已是 64 位 */
		const uintptr_t *iov = (const uintptr_t *)a2;
		unsigned long cnt = (unsigned long)a3, i;
		intptr_t total = 0;
		HANDLE h = ry_get_handle(a1);
		if (!h) return -EBADF;
		if (ry_fd_is_sock(a1)) {
			for (i = 0; i < cnt; i++, iov += 2) {
				int done;
				if (!iov[1]) continue;
				done = p_sendto((uintptr_t)h, (const char *)iov[0], (int)iov[1], 0, 0, 0);
				if (done < 0) {
					if (total) return total;
					return -ry_errno_from_wsa();
				}
				total += done;
			}
			return total;
		}
		for (i = 0; i < cnt; i++, iov += 2) {
			unsigned long done = 0;
			if (!iov[1]) continue;
			if (!WriteFile(h, (const void *)iov[0], (unsigned long)iov[1], &done, 0)) {
				if (total) return total;
				return -EIO;
			}
			total += (intptr_t)done;
		}
		return total;
	}
	case SYS_openat:
		return ry_openat(a2, a3);
	case SYS_open:
		return ry_openat(a1, a2);
	case SYS_dup:
		return ry_dup_min(a1, 3);
	case SYS_dup2:
		return ry_dup_to(a1, a2);
	case SYS_dup3:
		if (a1 == a2) return -EINVAL;
		return ry_dup_to(a1, a2);
	case SYS_pipe:
	case SYS_pipe2:
		return ry_pipe(a1);
	case SYS_fcntl:
		switch (a2) {
		case RY_F_DUPFD:
		case RY_F_DUPFD_CLOEXEC:
			return ry_dup_min(a1, a3);
		case RY_F_GETFD:
		case RY_F_SETFD:
		case RY_F_GETFL:
		case RY_F_SETFL:
			return 0;
		default:
			return -EINVAL;
		}
	case SYS_mkdirat:
	case SYS_mkdir:
		return ry_mkdirat(n == SYS_mkdir ? a1 : a2);
	case SYS_rmdir: {
		static unsigned short wpath[1024];
		if (!ry_path_to_wide((const char *)a1, wpath, 1024)) return -ENOENT;
		if (!RemoveDirectoryW(wpath)) return -ry_errno_from_win(GetLastError());
		return 0;
	}
	case SYS_renameat:
	case SYS_renameat2:
		return ry_renameat(a2, a4);
	case SYS_rename:
		return ry_renameat(a1, a2);
	case SYS_unlink: {
		static unsigned short wpath[1024];
		if (!ry_path_to_wide((const char *)a1, wpath, 1024)) return -ENOENT;
		if (!DeleteFileW(wpath)) return -ry_errno_from_win(GetLastError());
		return 0;
	}
	case SYS_chdir:
		return ry_chdir(a1);
	case SYS_access:
		return ry_faccessat(a1);
	case SYS_faccessat:
	case SYS_faccessat2:
		return ry_faccessat(a2);
	case SYS_getpid:
		return (intptr_t)GetCurrentProcessId();
	case SYS_getppid:
		return (intptr_t)ry_getppid();
	case SYS_execve:
		return ry_execve((const char *)a1, (char **)a2);
	case SYS_fork:
	case SYS_vfork:
		return -ENOSYS;   /* Windows 没有同地址空间 fork；execve 已由起子进程实现 */
	case SYS_getuid:
	case SYS_geteuid:
	case SYS_getgid:
	case SYS_getegid:
		return 0;
	case SYS_socket: {
		int fd, dom = (int)a1, type = (int)a2;
		int nb = type & 0x800;           /* SOCK_NONBLOCK */
		uintptr_t s;
		if (ry_ws_init()) return -EIO;
		if (dom == 10) dom = 23;         /* AF_INET6 */
		type &= 0xf;
		s = p_socket(dom, type, (int)a3);
		if (s == (uintptr_t)-1) return -ry_errno_from_wsa();
		fd = ry_new_fd((HANDLE)s);
		if (fd < 0) { p_closesocket(s); return fd; }
		ry_fd_sock[fd - 3] = 1;
		if (nb) {
			unsigned long on = 1;
			p_ioctlsocket(s, RY_FIONBIO, &on);
		}
		return fd;
	}
	case SYS_bind:
		if (!ry_fd_is_sock(a1)) return -EBADF;
		if (p_bind(ry_sock_handle(a1), (const void *)a2, (int)a3) == -1)
			return -ry_errno_from_wsa();
		return 0;
	case SYS_listen:
		if (!ry_fd_is_sock(a1)) return -EBADF;
		if (p_listen(ry_sock_handle(a1), (int)a2) == -1) return -ry_errno_from_wsa();
		return 0;
	case SYS_accept:
	case SYS_accept4: {
		uintptr_t s;
		int fd, nb = (n == SYS_accept4 && (a4 & 0x800)) ? 1 : 0;
		if (!ry_fd_is_sock(a1)) return -EBADF;
		s = p_accept(ry_sock_handle(a1), (void *)a2, (int *)a3);
		if (s == (uintptr_t)-1) return -ry_errno_from_wsa();
		fd = ry_new_fd((HANDLE)s);
		if (fd < 0) { p_closesocket(s); return fd; }
		ry_fd_sock[fd - 3] = 1;
		if (nb) {
			unsigned long on = 1;
			p_ioctlsocket(s, RY_FIONBIO, &on);
		}
		return fd;
	}
	case SYS_connect:
		if (!ry_fd_is_sock(a1)) return -EBADF;
		if (p_connect(ry_sock_handle(a1), (const void *)a2, (int)a3) == -1)
			return -ry_errno_from_wsa();
		return 0;
	case SYS_sendto: {
		int r;
		if (!ry_fd_is_sock(a1)) return -EBADF;
		r = p_sendto(ry_sock_handle(a1), (const char *)a2, (int)a3, (int)a4,
		             (const void *)a5, (int)a6);
		if (r < 0) return -ry_errno_from_wsa();
		return r;
	}
	case SYS_recvfrom: {
		int r;
		if (!ry_fd_is_sock(a1)) return -EBADF;
		r = p_recvfrom(ry_sock_handle(a1), (char *)a2, (int)a3, (int)a4,
		               (void *)a5, (int *)a6);
		if (r < 0) return -ry_errno_from_wsa();
		return r;
	}
	case SYS_shutdown:
		if (!ry_fd_is_sock(a1)) return -EBADF;
		if (p_shutdown(ry_sock_handle(a1), (int)a2) == -1)
			return -ry_errno_from_wsa();
		return 0;
	case SYS_setsockopt:
		if (!ry_fd_is_sock(a1)) return -EBADF;
		if (p_setsockopt(ry_sock_handle(a1), ry_sock_level((int)a2),
		                 ry_sock_opt((int)a2, (int)a3), (const char *)a4, (int)a5) == -1)
			return -ry_errno_from_wsa();
		return 0;
	case SYS_getsockopt:
		if (!ry_fd_is_sock(a1)) return -EBADF;
		if (p_getsockopt(ry_sock_handle(a1), ry_sock_level((int)a2),
		                 ry_sock_opt((int)a2, (int)a3), (char *)a4, (int *)a5) == -1)
			return -ry_errno_from_wsa();
		return 0;
	case SYS_getsockname:
		if (!ry_fd_is_sock(a1)) return -EBADF;
		if (p_getsockname(ry_sock_handle(a1), (void *)a2, (int *)a3) == -1)
			return -ry_errno_from_wsa();
		return 0;
	case SYS_getpeername:
		if (!ry_fd_is_sock(a1)) return -EBADF;
		if (p_getpeername(ry_sock_handle(a1), (void *)a2, (int *)a3) == -1)
			return -ry_errno_from_wsa();
		return 0;
	case SYS_poll:
		return ry_poll_impl((struct ry_pollfd *)a1, (unsigned long)a2, (int)a3);
	case SYS_select: {
		unsigned long *rf = (unsigned long *)a2;
		unsigned long *wf = (unsigned long *)a3;
		unsigned long *ef = (unsigned long *)a4;
		struct ry_timeval *tv = (struct ry_timeval *)a5;
		struct ry_pollfd pf[64];
		int i, n = 0, lim = (int)a1, r;
		long ms = -1;
		if (lim > 64) lim = 64;
		if (tv) ms = (long)tv->tv_sec * 1000 + (long)tv->tv_usec / 1000;
		for (i = 0; i < lim; i++) {
			int word = i / (int)(8 * sizeof(unsigned long));
			unsigned long bit = 1UL << (i % (int)(8 * sizeof(unsigned long)));
			short ev = 0;
			if (rf && (rf[word] & bit)) ev |= RY_POLLIN;
			if (wf && (wf[word] & bit)) ev |= RY_POLLOUT;
			if (ef && (ef[word] & bit)) ev |= RY_POLLPRI;
			if (ev) {
				pf[n].fd = i;
				pf[n].events = ev;
				pf[n].revents = 0;
				n++;
			}
		}
		r = ry_poll_impl(pf, (unsigned long)n, (int)ms);
		if (r < 0) return r;
		/* fd_set 固定 1024 位 = 16 个 unsigned long */
		if (rf) for (i = 0; i < 16; i++) rf[i] = 0;
		if (wf) for (i = 0; i < 16; i++) wf[i] = 0;
		if (ef) for (i = 0; i < 16; i++) ef[i] = 0;
		for (i = 0; i < n; i++) {
			int word = pf[i].fd / (int)(8 * sizeof(unsigned long));
			unsigned long bit = 1UL << (pf[i].fd % (int)(8 * sizeof(unsigned long)));
			if (pf[i].revents & (RY_POLLIN | RY_POLLERR | RY_POLLHUP)) {
				if (rf) rf[word] |= bit;
			}
			if (pf[i].revents & RY_POLLOUT) {
				if (wf) wf[word] |= bit;
			}
			if (pf[i].revents & RY_POLLERR) {
				if (ef) ef[word] |= bit;
			}
		}
		return r;
	}
	case SYS_close: {
		if (a1 >= 0 && a1 < 3) return 0;
		if (a1 < 3 || a1 >= 3 + RY_MAX_FD || !ry_fd[a1 - 3]) return -EBADF;
		if (ry_fd_sock[a1 - 3]) p_closesocket((uintptr_t)ry_fd[a1 - 3]);
		else CloseHandle(ry_fd[a1 - 3]);
		ry_fd[a1 - 3] = 0;
		ry_fd_sock[a1 - 3] = 0;
		return 0;
	}
	case SYS_lseek: {
		HANDLE h = ry_get_handle(a1);
		long long pos = 0;
		unsigned long method = a3 == 0 ? FILE_BEGIN : (a3 == 1 ? 1 : FILE_END);
		if (!h) return -EBADF;
		if (ry_fd_is_sock(a1)) return -ESPIPE;
		if (!SetFilePointerEx(h, (long long)a2, &pos, method)) return -EIO;
		return (intptr_t)pos;
	}
	case SYS_fstat:
	case SYS_stat:
	case SYS_lstat:
	case SYS_newfstatat: {
		/* musl 这里传的是 struct kstat（不是 struct stat） */
		HANDLE h;
		intptr_t kst = (n == SYS_fstat) ? a2 : (n == SYS_newfstatat ? a3 : a2);
		struct ry_kstat *st = (struct ry_kstat *)kst;
		long long size = 0;
		if (n == SYS_fstat) {
			h = ry_get_handle(a1);
			if (!h) return -EBADF;
			GetFileSizeEx(h, &size);
		} else {
			intptr_t fd;
			intptr_t path = (n == SYS_newfstatat) ? a2 : a1;
			if (n == SYS_newfstatat && a1 != AT_FDCWD) return -ENOSYS;
			fd = ry_openat(path, 0);
			if (fd < 0) return fd;
			h = ry_get_handle(fd);
			GetFileSizeEx(h, &size);
			CloseHandle(h);
			ry_fd[fd - 3] = 0;
		}
		{
			unsigned i;
			for (i = 0; i < sizeof *st; i++) ((char *)st)[i] = 0;
		}
		st->st_dev = 1;
		st->st_ino = 1;
		st->st_nlink = 1;
		st->st_mode = (n == SYS_fstat && ry_fd_is_sock(a1)) ? 0140777 : 0100666;
		st->st_size = size;
		st->st_blksize = 4096;
		st->st_blocks = size / 512;
		return 0;
	}
	case SYS_mmap: {
		unsigned long long len = (unsigned long long)a2;
		void *p = VirtualAlloc((void *)a1, len, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
		ry_tracehex((intptr_t)p);
		if (!p) return -ENOMEM;
		return (intptr_t)p;
	}
	case SYS_munmap:
		if (!VirtualFree((void *)a1, 0, MEM_RELEASE)) return -EINVAL;
		return 0;
	case SYS_mprotect:
	case SYS_madvise:
	case SYS_msync:
		return 0;
	case SYS_exit: {
		/* 模拟 Linux 的 clear_child_tid：退出前把该地址清零（轮询式 futex 即可看到）。 */
		int *ctid = ry_tls_ok ? (int *)TlsGetValue(ry_ctid_index) : 0;
		if (ctid) *ctid = 0;
		ExitThread((unsigned long)a1);
		return 0;
	}
	case SYS_exit_group:
		ExitProcess((unsigned)a1);
		return 0;
	case SYS_set_tid_address:
		if (ry_tls_ok) TlsSetValue(ry_ctid_index, (void *)a1);
		return (intptr_t)GetCurrentThreadId();
	case SYS_gettid:
		return (intptr_t)GetCurrentThreadId();
	case SYS_ioctl:
		return -ENOTTY;
	case SYS_fsync:
		if (a1 >= 3 && a1 < 3 + RY_MAX_FD && ry_fd[a1 - 3]) FlushFileBuffers(ry_fd[a1 - 3]);
		return 0;
	case SYS_clock_gettime: {
		struct ry_timespec *ts = (struct ry_timespec *)a2;
		if (a1 == 1 /* CLOCK_MONOTONIC */) {
			unsigned long long ms = GetTickCount64();
			ts->tv_sec = (long long)(ms / 1000);
			ts->tv_nsec = (long)((ms % 1000) * 1000000ULL);
		} else {
			long long t = ry_filetime_to_unix_100ns();
			ts->tv_sec = t / 10000000;
			ts->tv_nsec = (long)((t % 10000000) * 100);
		}
		return 0;
	}
	case SYS_gettimeofday: {
		struct ry_timeval *tv = (struct ry_timeval *)a1;
		long long t = ry_filetime_to_unix_100ns();
		if (tv) {
			tv->tv_sec = t / 10000000;
			tv->tv_usec = (long)((t % 10000000) / 10);
		}
		return 0;
	}
	case SYS_nanosleep:
	case SYS_clock_nanosleep: {
		const struct ry_timespec *ts = (const struct ry_timespec *)(n == SYS_nanosleep ? a1 : a3);
		if (ts) {
			long long ms = (long long)ts->tv_sec * 1000 + ts->tv_nsec / 1000000;
			if (ms > 0) Sleep((unsigned long)ms);
		}
		return 0;
	}
	case SYS_sched_yield:
		SwitchToThread();
		return 0;
	case SYS_getrandom:
		if (SystemFunction036((void *)a1, (unsigned long)a2)) return (intptr_t)a2;
		return -EIO;
	case SYS_unlinkat: {
		static unsigned short wpath[1024];
		if (!ry_path_to_wide((const char *)a2, wpath, 1024)) return -ENOENT;
		if (a3 & AT_REMOVEDIR) {
			if (!RemoveDirectoryW(wpath)) return -ry_errno_from_win(GetLastError());
		} else if (!DeleteFileW(wpath)) {
			return -ry_errno_from_win(GetLastError());
		}
		return 0;
	}
	case SYS_getcwd: {
		static unsigned short wbuf[1024];
		static char tmp[4096];
		char *out = (char *)a1;
		int n, i, j = 0;
		if (!GetCurrentDirectoryW(1024, wbuf)) return -EIO;
		n = WideCharToMultiByte(65001, 0, wbuf, -1, tmp, (int)sizeof tmp, 0, 0);
		if (!n) return -EIO;
		if (n >= 3 && tmp[1] == ':' && (tmp[2] == '\\' || tmp[2] == '/')) {
			/* D:\a\b -> /d/a/b；替换后长度与 n 相同（少一个字符、多一个前导 '/'）。 */
			if ((uintptr_t)a2 < (uintptr_t)n) return -ERANGE;
			out[j++] = '/';
			out[j++] = (char)((tmp[0] >= 'A' && tmp[0] <= 'Z') ? tmp[0] - 'A' + 'a' : tmp[0]);
			for (i = 2; tmp[i]; i++)
				out[j++] = (tmp[i] == '\\') ? '/' : tmp[i];
		} else {
			if ((uintptr_t)a2 < (uintptr_t)n + 1) return -ERANGE;
			out[j++] = '/';
			for (i = 0; tmp[i]; i++)
				out[j++] = (tmp[i] == '\\') ? '/' : tmp[i];
		}
		out[j] = 0;
		return j + 1; /* 含结尾 NUL，与 Linux getcwd 一致 */
	}
	case SYS_rt_sigprocmask:
		return 0;
	case SYS_rt_sigaction: {
		/* musl 的 struct sigaction 首字段即 handler（x86_64）。act 为 NULL 是查询，
		 * 这里不维护旧值（调用方极少用到）。 */
		int sig = (int)a1;
		if (sig > 0 && sig < 65 && (const void *)a2)
			ry_sig_动作[sig] = *(const unsigned long long *)(const void *)a2;
		return 0;
	}
	case SYS_tkill:
		return ry_signal_raise((int)a2);
	case SYS_tgkill:
		return ry_signal_raise((int)a3);
	case SYS_kill:
		return ry_signal_raise((int)a2);
	case SYS_futex: {
		int op = (int)a2 & 0x7f;
		volatile int *addr = (volatile int *)a1;
		if (op == 0) {           /* FUTEX_WAIT：轮询等待值变化 */
			unsigned long long deadline = 0;
			if (a4) {
				struct ry_timespec *ts = (struct ry_timespec *)a4;
				deadline = GetTickCount64()
					+ (unsigned long long)(ts->tv_sec < 0 ? 0 : ts->tv_sec) * 1000ULL
					+ (unsigned long long)(ts->tv_nsec < 0 ? 0 : ts->tv_nsec) / 1000000ULL;
			}
			if (*addr != (int)a3) return -EAGAIN;
			for (;;) {
				if (*addr != (int)a3) return 0;
				if (a4 && GetTickCount64() >= deadline) return -ETIMEDOUT;
				Sleep(1);
			}
		}
		if (op == 1) return 0;   /* FUTEX_WAKE：轮询模型下无需唤醒 */
		return -ENOSYS;
	}
	default:
		return -ENOSYS;
	}
}

/* ---------------- 线程：Windows TLS 槽 + CreateThread ---------------- */

/* musl 的 __get_tp() 由 port/include/pthread_arch.h 覆盖为调用本函数。 */
unsigned char *__ry_get_tp(void)
{
	if (ry_tls_ok) {
		void *v = TlsGetValue(ry_tls_index);
		if (v) return (unsigned char *)v;
	}
	return ry_main_tp;
}

int __set_thread_area(void *p)
{
	if (!ry_tls_ok) {
		unsigned long idx = TlsAlloc();
		unsigned long cidx;
		if (idx == 0xFFFFFFFFUL) return -1;
		cidx = TlsAlloc();
		if (cidx == 0xFFFFFFFFUL) return -1;
		ry_tls_index = idx;
		ry_ctid_index = cidx;
		ry_tls_ok = 1;
	}
	if (!TlsSetValue(ry_tls_index, p)) return -1;
	ry_main_tp = (unsigned char *)p;
	if (!ry_main_tid_valid) {
		ry_main_tid = GetCurrentThreadId();
		ry_main_tid_valid = 1;
	}
	return 0;
}

static unsigned long WINAPI ry_thread_main(void *p)
{
	struct ry_thread_start *s = (struct ry_thread_start *)p;
	int (*func)(void *) = s->func;
	void *arg = s->arg;
	void *tls = s->tls;
	int *ctid = s->ctid;
	HeapFree(GetProcessHeap(), 0, s);
	TlsSetValue(ry_tls_index, tls);
	TlsSetValue(ry_ctid_index, ctid);
	return (unsigned long)func(arg);
}

/* musl 的 __clone 语义：父线程返回 0，子线程在新栈上跑 func(arg)。
 * Windows 没有 clone，这里用 CreateThread 实现；先挂起以写入 ptid，避免竞态。 */
int __clone(int (*func)(void *), void *stack, int flags, void *arg,
            int *ptid, void *tls, int *ctid)
{
	struct ry_thread_start *s;
	unsigned long tid = 0;
	HANDLE h;
	(void)stack; (void)flags;
	if (!ry_tls_ok) return -EAGAIN;
	s = (struct ry_thread_start *)HeapAlloc(GetProcessHeap(), 0, sizeof *s);
	if (!s) return -EAGAIN;
	s->func = func;
	s->arg = arg;
	s->tls = tls;
	s->ctid = ctid;
	h = CreateThread(0, 0, ry_thread_main, s, 4 /*CREATE_SUSPENDED*/, &tid);
	if (!h) {
		HeapFree(GetProcessHeap(), 0, s);
		return -EAGAIN;
	}
	if (ptid) *ptid = (int)tid;
	ResumeThread(h);
	CloseHandle(h);
	return 0;
}
