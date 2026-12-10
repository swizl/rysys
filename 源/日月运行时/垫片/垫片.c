#include "垫片.h"
#include <windows.h>
#include <bcrypt.h>
#include <stdlib.h>
#include <string.h>

// 日月最小运行时：NT 垫片实现。
// 句柄一律走「槽号 + 代际 + 类型 + 权限」表，OS HANDLE / SOCKET 不离开本层。

// ------------------------------------------------------------------
// 句柄表
// ------------------------------------------------------------------
// 编码：句柄 = (代际 << 16) | (槽 + 1)，代际 1..0x7FFF，槽 0..4095。
// 因此句柄恒为正 int32，可直接经 32 位 FFI 返回；关闭后代际递增，旧值必失效。
#define 句柄槽数 4096
#define 代际上限 0x7FFF

typedef struct {
    void* os对象;
    int   类型;
    int   权限;
    int   代际;   // 0 表示从未使用；首次登记置 1
    int   在用;
} 句柄槽;

static 句柄槽 句柄表[句柄槽数];
static SRWLOCK 句柄锁 = SRWLOCK_INIT;

// 诊断计数：在用 / 峰值 / 累计登记 / 累计摘除（快照与泄漏排查用，受句柄锁保护）。
static int64_t 诊断_在用 = 0;
static int64_t 诊断_峰值 = 0;
static int64_t 诊断_登记 = 0;
static int64_t 诊断_摘除 = 0;

int64_t 句柄登记(void* os对象, int 类型, int 权限) {
    if (!os对象) return RYRT_E_INVALID;
    int64_t 结果 = RYRT_E_NOMEM;
    AcquireSRWLockExclusive(&句柄锁);
    for (int i = 0; i < 句柄槽数; i++) {
        if (句柄表[i].在用) continue;
        int 代 = 句柄表[i].代际;
        if (代 <= 0 || 代 > 代际上限) 代 = 1;
        句柄表[i].os对象 = os对象;
        句柄表[i].类型 = 类型;
        句柄表[i].权限 = 权限;
        句柄表[i].代际 = 代;
        句柄表[i].在用 = 1;
        结果 = ((int64_t)代 << 16) | (i + 1);
        诊断_在用++;
        诊断_登记++;
        if (诊断_在用 > 诊断_峰值) 诊断_峰值 = 诊断_在用;
        break;
    }
    ReleaseSRWLockExclusive(&句柄锁);
    return 结果;
}

int64_t ryrt_diag_handle_live(void) {
    AcquireSRWLockShared(&句柄锁);
    int64_t v = 诊断_在用;
    ReleaseSRWLockShared(&句柄锁);
    return v;
}

int64_t ryrt_diag_handle_peak(void) {
    AcquireSRWLockShared(&句柄锁);
    int64_t v = 诊断_峰值;
    ReleaseSRWLockShared(&句柄锁);
    return v;
}

int64_t ryrt_diag_handle_registered(void) {
    AcquireSRWLockShared(&句柄锁);
    int64_t v = 诊断_登记;
    ReleaseSRWLockShared(&句柄锁);
    return v;
}

int64_t ryrt_diag_handle_removed(void) {
    AcquireSRWLockShared(&句柄锁);
    int64_t v = 诊断_摘除;
    ReleaseSRWLockShared(&句柄锁);
    return v;
}

int64_t ryrt_diag_reset(void) {
    AcquireSRWLockExclusive(&句柄锁);
    诊断_峰值 = 诊断_在用;
    诊断_登记 = 诊断_在用;
    诊断_摘除 = 0;
    ReleaseSRWLockExclusive(&句柄锁);
    return RYRT_OK;
}

static int 句柄解码(int64_t 句柄, int* 出槽, int* 出代) {
    if (句柄 <= 0 || (句柄 >> 31) != 0) return RYRT_E_BADHANDLE;
    int 槽 = (int)(句柄 & 0xFFFF) - 1;
    int 代 = (int)((句柄 >> 16) & 代际上限);
    if (槽 < 0 || 槽 >= 句柄槽数 || 代 <= 0) return RYRT_E_BADHANDLE;
    *出槽 = 槽;
    *出代 = 代;
    return RYRT_OK;
}

int 句柄解析(int64_t 句柄, int 类型, int 权限, void** 出对象) {
    int 槽 = 0, 代 = 0;
    int rc = 句柄解码(句柄, &槽, &代);
    if (rc != RYRT_OK) return rc;
    AcquireSRWLockShared(&句柄锁);
    if (!句柄表[槽].在用 || 句柄表[槽].代际 != 代) {
        rc = RYRT_E_BADHANDLE;
    } else if (类型 != 0 && 句柄表[槽].类型 != 类型) {
        rc = RYRT_E_BADHANDLE;
    } else if ((句柄表[槽].权限 & 权限) != 权限) {
        rc = RYRT_E_ACCESS;
    } else if (出对象) {
        *出对象 = 句柄表[槽].os对象;
    }
    ReleaseSRWLockShared(&句柄锁);
    return rc;
}

int 句柄摘除(int64_t 句柄, int 类型, void** 出对象) {
    int 槽 = 0, 代 = 0;
    int rc = 句柄解码(句柄, &槽, &代);
    if (rc != RYRT_OK) return rc;
    AcquireSRWLockExclusive(&句柄锁);
    if (!句柄表[槽].在用 || 句柄表[槽].代际 != 代) {
        rc = RYRT_E_BADHANDLE;
    } else if (类型 != 0 && 句柄表[槽].类型 != 类型) {
        rc = RYRT_E_BADHANDLE;
    } else {
        if (出对象) *出对象 = 句柄表[槽].os对象;
        句柄表[槽].os对象 = NULL;
        句柄表[槽].在用 = 0;
        句柄表[槽].类型 = 0;
        句柄表[槽].权限 = 0;
        句柄表[槽].代际 = (代 + 1) & 代际上限;
        if (句柄表[槽].代际 == 0) 句柄表[槽].代际 = 1;
        if (诊断_在用 > 0) 诊断_在用--;
        诊断_摘除++;
        rc = RYRT_OK;
    }
    ReleaseSRWLockExclusive(&句柄锁);
    return rc;
}

// ------------------------------------------------------------------
// 编码 / 错误映射
// ------------------------------------------------------------------
// UTF-8 → UTF-16（调用方负责 free）
static wchar_t* 转宽(const char* utf8) {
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

static int64_t 转窄(const wchar_t* w, char* out, int64_t capacity) {
    if (!w || !out || capacity <= 0) return RYRT_E_INVALID;
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    if (n <= 0) return RYRT_E_UTF8;
    if ((int64_t)n > capacity) return RYRT_E_CAPACITY;
    if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, out, (int)capacity, NULL, NULL)) return RYRT_E_UTF8;
    return (int64_t)n - 1;
}

// ------------------------------------------------------------------
// 路径校验（日月标准 8.2）
// ------------------------------------------------------------------
// 段比较：ASCII 大小写无关，长度必须相等。
static int 段等于(const char* 段, size_t 长, const char* 字面) {
    size_t 字长 = strlen(字面);
    if (长 != 字长) return 0;
    for (size_t i = 0; i < 长; i++) {
        char a = 段[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (a != 字面[i]) return 0;
    }
    return 1;
}

// 保留设备名：去掉扩展名后为 CON / PRN / AUX / NUL / COM1..9 / LPT1..9。
static int 是保留名(const char* 段, size_t 长) {
    size_t 基 = 长;
    for (size_t i = 0; i < 长; i++) {
        if (段[i] == '.') { 基 = i; break; }
    }
    if (基 == 0) return 0;
    if (段等于(段, 基, "con") || 段等于(段, 基, "prn") ||
        段等于(段, 基, "aux") || 段等于(段, 基, "nul")) return 1;
    if (基 == 4) {
        for (int n = 1; n <= 9; n++) {
            char 名[5];
            名[0] = 'c'; 名[1] = 'o'; 名[2] = 'm'; 名[3] = (char)('0' + n); 名[4] = '\0';
            if (段等于(段, 基, 名)) return 1;
            名[0] = 'l'; 名[1] = 'p'; 名[2] = 't';
            if (段等于(段, 基, 名)) return 1;
        }
    }
    return 0;
}

int64_t ryrt_path_validate(const char* utf8_path) {
    if (!utf8_path || !*utf8_path) return RYRT_E_INVALID;
    size_t 总长 = strlen(utf8_path);
    if (总长 > 32767) return RYRT_E_NAMETOOLONG;
    wchar_t* w = 转宽(utf8_path);
    if (!w) return RYRT_E_UTF8;
    free(w);
    size_t 起 = 0;
    for (size_t i = 0; ; i++) {
        char c = utf8_path[i];
        if (c != '\\' && c != '/' && c != '\0') continue;
        size_t 长 = i - 起;
        if (长 > 255) return RYRT_E_NAMETOOLONG;
        if (长 > 0) {
            if (是保留名(utf8_path + 起, 长)) return RYRT_E_BADPATH;
            // `.` 与 `..` 段合法；其余段不得以 `.` 或空格结尾（Windows 会静默截断）。
            int 是点段 = (长 == 1 && utf8_path[起] == '.') ||
                         (长 == 2 && utf8_path[起] == '.' && utf8_path[起 + 1] == '.');
            char 末 = utf8_path[i - 1];
            if (!是点段 && (末 == '.' || 末 == ' ')) return RYRT_E_BADPATH;
        }
        if (c == '\0') break;
        起 = i + 1;
    }
    return RYRT_OK;
}

static int64_t 错误码(DWORD e) {
    switch (e) {        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
        case ERROR_INVALID_DRIVE:
        case ERROR_NO_MORE_FILES:
            return RYRT_E_NOTFOUND;
        case ERROR_ACCESS_DENIED:
        case ERROR_WRITE_PROTECT:
            return RYRT_E_ACCESS;
        case ERROR_ALREADY_EXISTS:
        case ERROR_FILE_EXISTS:
            return RYRT_E_EXISTS;
        case ERROR_NOT_ENOUGH_MEMORY:
        case ERROR_OUTOFMEMORY:
        case ERROR_TOO_MANY_OPEN_FILES:
            return RYRT_E_NOMEM;
        case ERROR_FILENAME_EXCED_RANGE:
            return RYRT_E_NAMETOOLONG;
        case ERROR_INVALID_NAME:
        case ERROR_BAD_PATHNAME:
        case ERROR_DIRECTORY:
            return RYRT_E_BADPATH;
        case ERROR_SHARING_VIOLATION:
        case ERROR_LOCK_VIOLATION:
        case ERROR_BUSY:
            return RYRT_E_INUSE;
        case ERROR_NOT_SUPPORTED:
        case ERROR_CALL_NOT_IMPLEMENTED:
            return RYRT_E_UNSUPPORTED;
        case ERROR_OPERATION_ABORTED:
            return RYRT_E_ABORTED;
        case ERROR_INVALID_HANDLE:
            return RYRT_E_BADHANDLE;
        case ERROR_DIR_NOT_EMPTY:
            return RYRT_E_DIRNOTEMPTY;
        case ERROR_DISK_FULL:
        case ERROR_HANDLE_DISK_FULL:
        case ERROR_CRC:
            return RYRT_E_IO;
        case ERROR_CANT_RESOLVE_FILENAME:
        case ERROR_TOO_MANY_LINKS:
            return RYRT_E_REPARSE_LOOP;
        default:
            return RYRT_E_IO;
    }
}

static int64_t 当前错误(void) {
    return 错误码(GetLastError());
}

// ------------------------------------------------------------------
// 文件
// ------------------------------------------------------------------
int64_t ryrt_file_open_ex(const char* utf8_path, int mode, int follow) {
    int64_t 校验 = ryrt_path_validate(utf8_path);
    if (校验 != RYRT_OK) return 校验;
    wchar_t* w = 转宽(utf8_path);
    if (!w) return RYRT_E_UTF8;
    DWORD access = 0;
    DWORD disposition = OPEN_EXISTING;
    int 权限 = 0;
    switch (mode) {
        case 0: access = GENERIC_READ; 权限 = RYRT_权_读; break;
        case 1: access = GENERIC_WRITE; disposition = CREATE_ALWAYS; 权限 = RYRT_权_写; break;
        case 2: access = GENERIC_READ | GENERIC_WRITE; 权限 = RYRT_权_读 | RYRT_权_写; break;
        case 3: access = GENERIC_WRITE; disposition = OPEN_ALWAYS; 权限 = RYRT_权_写; break;
        case 4: access = GENERIC_READ | GENERIC_WRITE; disposition = OPEN_ALWAYS;
                权限 = RYRT_权_读 | RYRT_权_写; break;
        case 5: access = GENERIC_WRITE; disposition = OPEN_ALWAYS; 权限 = RYRT_权_写; break;
        default: free(w); return RYRT_E_INVALID;
    }
    // 默认不跟随末段重解析点（安全默认）；跟随由调用方显式请求，
    // 循环/过多重解析点由系统返回 ERROR_CANT_RESOLVE_FILENAME → -104。
    DWORD 标志 = FILE_ATTRIBUTE_NORMAL;
    if (!follow) 标志 |= FILE_FLAG_OPEN_REPARSE_POINT;
    HANDLE h = CreateFileW(w, access, FILE_SHARE_READ, NULL, disposition, 标志, NULL);
    DWORD e = GetLastError();
    free(w);
    if (h == INVALID_HANDLE_VALUE) { SetLastError(e); return 当前错误(); }
    if (mode == 3) {
        LARGE_INTEGER zero; zero.QuadPart = 0;
        SetFilePointerEx(h, zero, NULL, FILE_END);
    }
    int64_t 句柄 = 句柄登记(h, RYRT_句柄_文件, 权限);
    if (句柄 < 0) { CloseHandle(h); return 句柄; }
    return 句柄;
}

int64_t ryrt_file_open(const char* utf8_path, int mode) {
    return ryrt_file_open_ex(utf8_path, mode, 0);
}

int64_t ryrt_file_read(int64_t handle, void* buf, int64_t bytes) {    if (bytes < 0 || (!buf && bytes > 0)) return RYRT_E_INVALID;
    void* os对象 = NULL;
    int rc = 句柄解析(handle, RYRT_句柄_文件, RYRT_权_读, &os对象);
    if (rc != RYRT_OK) return rc;
    HANDLE h = (HANDLE)os对象;
    int64_t done = 0;
    while (done < bytes) {
        int64_t left = bytes - done;
        DWORD chunk = (DWORD)(left > 0x40000000 ? 0x40000000 : left);
        DWORD got = 0;
        if (!ReadFile(h, (char*)buf + done, chunk, &got, NULL)) {
            return done > 0 ? done : 当前错误();
        }
        if (got == 0) break;
        done += (int64_t)got;
    }
    return done;
}

// 指定偏移读：保存游标 → 定位 → 读 → 恢复游标；失败恢复后返回错误。
int64_t ryrt_file_read_at(int64_t handle, int64_t offset, void* buf, int64_t bytes) {
    if (bytes < 0 || offset < 0 || (!buf && bytes > 0)) return RYRT_E_INVALID;
    void* os对象 = NULL;
    int rc = 句柄解析(handle, RYRT_句柄_文件, RYRT_权_读, &os对象);
    if (rc != RYRT_OK) return rc;
    HANDLE h = (HANDLE)os对象;
    LARGE_INTEGER zero; zero.QuadPart = 0;
    LARGE_INTEGER 保存;
    if (!SetFilePointerEx(h, zero, &保存, FILE_CURRENT)) return 当前错误();
    LARGE_INTEGER 目标; 目标.QuadPart = offset;
    if (!SetFilePointerEx(h, 目标, NULL, FILE_BEGIN)) return 当前错误();
    int64_t 结果 = 0;
    while (结果 < bytes) {
        int64_t left = bytes - 结果;
        DWORD chunk = (DWORD)(left > 0x40000000 ? 0x40000000 : left);
        DWORD got = 0;
        if (!ReadFile(h, (char*)buf + 结果, chunk, &got, NULL)) {
            DWORD e = GetLastError();
            SetFilePointerEx(h, 保存, NULL, FILE_BEGIN);
            if (e == ERROR_HANDLE_EOF) return 结果;
            SetLastError(e);
            return 结果 > 0 ? 结果 : 当前错误();
        }
        if (got == 0) break;
        结果 += (int64_t)got;
    }
    SetFilePointerEx(h, 保存, NULL, FILE_BEGIN);
    return 结果;
}

// 指定偏移写：同上，不改游标。
int64_t ryrt_file_write_at(int64_t handle, int64_t offset, const void* buf, int64_t bytes) {
    if (bytes < 0 || offset < 0 || (!buf && bytes > 0)) return RYRT_E_INVALID;
    void* os对象 = NULL;
    int rc = 句柄解析(handle, RYRT_句柄_文件, RYRT_权_写, &os对象);
    if (rc != RYRT_OK) return rc;
    HANDLE h = (HANDLE)os对象;
    LARGE_INTEGER zero; zero.QuadPart = 0;
    LARGE_INTEGER 保存;
    if (!SetFilePointerEx(h, zero, &保存, FILE_CURRENT)) return 当前错误();
    LARGE_INTEGER 目标; 目标.QuadPart = offset;
    if (!SetFilePointerEx(h, 目标, NULL, FILE_BEGIN)) return 当前错误();
    int64_t 结果 = 0;
    while (结果 < bytes) {
        int64_t left = bytes - 结果;
        DWORD chunk = (DWORD)(left > 0x40000000 ? 0x40000000 : left);
        DWORD put = 0;
        if (!WriteFile(h, (const char*)buf + 结果, chunk, &put, NULL)) {
            DWORD e = GetLastError();
            SetFilePointerEx(h, 保存, NULL, FILE_BEGIN);
            SetLastError(e);
            return 结果 > 0 ? 结果 : 当前错误();
        }
        if (put == 0) break;
        结果 += (int64_t)put;
    }
    SetFilePointerEx(h, 保存, NULL, FILE_BEGIN);
    return 结果;
}

int64_t ryrt_file_write(int64_t handle, const void* buf, int64_t bytes) {
    if (bytes < 0 || (!buf && bytes > 0)) return RYRT_E_INVALID;
    void* os对象 = NULL;
    int rc = 句柄解析(handle, RYRT_句柄_文件, RYRT_权_写, &os对象);
    if (rc != RYRT_OK) return rc;
    HANDLE h = (HANDLE)os对象;
    int64_t done = 0;
    while (done < bytes) {
        int64_t left = bytes - done;
        DWORD chunk = (DWORD)(left > 0x40000000 ? 0x40000000 : left);
        DWORD put = 0;
        if (!WriteFile(h, (const char*)buf + done, chunk, &put, NULL)) {
            return done > 0 ? done : 当前错误();
        }
        if (put == 0) break;
        done += (int64_t)put;
    }
    return done;
}

int64_t ryrt_file_seek(int64_t handle, int64_t offset, int whence) {
    DWORD method;
    switch (whence) {
        case 0: method = FILE_BEGIN; break;
        case 1: method = FILE_CURRENT; break;
        case 2: method = FILE_END; break;
        default: return RYRT_E_INVALID;
    }
    void* os对象 = NULL;
    int rc = 句柄解析(handle, RYRT_句柄_文件, 0, &os对象);
    if (rc != RYRT_OK) return rc;
    LARGE_INTEGER distance, result;
    distance.QuadPart = offset;
    if (!SetFilePointerEx((HANDLE)os对象, distance, &result, method)) return 当前错误();
    return result.QuadPart;
}

int64_t ryrt_file_close(int64_t handle) {
    void* os对象 = NULL;
    int rc = 句柄摘除(handle, RYRT_句柄_文件, &os对象);
    if (rc != RYRT_OK) return rc;
    return CloseHandle((HANDLE)os对象) ? RYRT_OK : 当前错误();
}

int64_t ryrt_file_size(const char* utf8_path) {
    int64_t 校验 = ryrt_path_validate(utf8_path);
    if (校验 != RYRT_OK) return 校验;
    wchar_t* w = 转宽(utf8_path);
    if (!w) return RYRT_E_UTF8;
    WIN32_FILE_ATTRIBUTE_DATA info;
    BOOL ok = GetFileAttributesExW(w, GetFileExInfoStandard, &info);
    DWORD e = GetLastError();
    free(w);
    if (!ok) { SetLastError(e); return 当前错误(); }
    if (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return RYRT_E_NOTDIR;
    return ((int64_t)info.nFileSizeHigh << 32) | (int64_t)info.nFileSizeLow;
}

int64_t ryrt_file_exists(const char* utf8_path) {
    int64_t 校验 = ryrt_path_validate(utf8_path);
    if (校验 != RYRT_OK) return 校验;
    wchar_t* w = 转宽(utf8_path);
    if (!w) return RYRT_E_UTF8;
    DWORD attr = GetFileAttributesW(w);
    DWORD e = GetLastError();
    free(w);
    if (attr == INVALID_FILE_ATTRIBUTES) {
        if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND || e == ERROR_INVALID_DRIVE)
            return 0;
        return 错误码(e);  // 权限不足等必须是可区分的错误，不能伪装成「不存在」
    }
    return (attr & FILE_ATTRIBUTE_DIRECTORY) ? 0 : 1;
}

int64_t ryrt_file_delete(const char* utf8_path) {
    int64_t 校验 = ryrt_path_validate(utf8_path);
    if (校验 != RYRT_OK) return 校验;
    wchar_t* w = 转宽(utf8_path);
    if (!w) return RYRT_E_UTF8;
    BOOL ok = DeleteFileW(w);
    DWORD e = GetLastError();
    free(w);
    if (!ok) { SetLastError(e); return 当前错误(); }
    return RYRT_OK;
}

int64_t ryrt_file_sha256(const char* utf8_path, char* out_hex65) {
    static const char hex[] = "0123456789abcdef";
    if (!out_hex65) return RYRT_E_INVALID;
    int64_t h = ryrt_file_open(utf8_path, 0);
    if (h < 0) return h;
    BCRYPT_ALG_HANDLE alg = NULL;
    BCRYPT_HASH_HANDLE hash = NULL;
    unsigned char* buf = NULL;
    unsigned char digest[32];
    int64_t rc = RYRT_E_IO;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) < 0) goto done;
    if (BCryptCreateHash(alg, &hash, NULL, 0, NULL, 0, 0) < 0) goto done;
    buf = (unsigned char*)malloc(1 << 16);
    if (!buf) { rc = RYRT_E_NOMEM; goto done; }
    for (;;) {
        int64_t n = ryrt_file_read(h, buf, 1 << 16);
        if (n < 0) { rc = n; goto done; }
        if (n == 0) break;
        if (BCryptHashData(hash, buf, (ULONG)n, 0) < 0) goto done;
    }
    if (BCryptFinishHash(hash, digest, 32, 0) < 0) goto done;
    for (int i = 0; i < 32; i++) {
        out_hex65[i * 2] = hex[digest[i] >> 4];
        out_hex65[i * 2 + 1] = hex[digest[i] & 15];
    }
    out_hex65[64] = 0;
    rc = RYRT_OK;
done:
    free(buf);
    if (hash) BCryptDestroyHash(hash);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    ryrt_file_close(h);
    return rc;
}

// ------------------------------------------------------------------
// 目录 / 路径
// ------------------------------------------------------------------
int64_t ryrt_dir_create(const char* utf8_path) {
    int64_t 校验 = ryrt_path_validate(utf8_path);
    if (校验 != RYRT_OK) return 校验;
    wchar_t* w = 转宽(utf8_path);
    if (!w) return RYRT_E_UTF8;
    BOOL ok = CreateDirectoryW(w, NULL);
    DWORD e = GetLastError();
    free(w);
    if (!ok) { SetLastError(e); return 当前错误(); }
    return RYRT_OK;
}

// 递归建目录：逐段 CreateDirectoryW；已存在视为成功；UNC 跳过 \\server\share 之前的前缀。
int64_t ryrt_dir_create_all(const char* utf8_path) {
    int64_t 校验 = ryrt_path_validate(utf8_path);
    if (校验 != RYRT_OK) return 校验;
    wchar_t* w = 转宽(utf8_path);
    if (!w) return RYRT_E_UTF8;
    size_t 长 = wcslen(w);
    while (长 > 0 && (w[长 - 1] == L'\\' || w[长 - 1] == L'/')) w[--长] = 0;
    if (长 == 0) { free(w); return RYRT_E_INVALID; }
    size_t 起始 = 1;
    if (w[0] == L'\\' && 长 > 1 && w[1] == L'\\') {
        size_t 分 = 0;
        size_t i = 2;
        while (i < 长 && 分 < 2) {
            if (w[i] == L'\\' || w[i] == L'/') 分++;
            i++;
        }
        起始 = i;
    }
    int64_t 结果 = RYRT_OK;
    for (size_t i = 起始; i <= 长; i++) {
        if (i < 长 && w[i] != L'\\' && w[i] != L'/') continue;
        wchar_t 保存 = w[i];
        w[i] = 0;
        if (!(i == 2 && w[1] == L':')) {  // 跳过盘符前缀 "C:"
            if (!CreateDirectoryW(w, NULL)) {
                DWORD e = GetLastError();
                if (e != ERROR_ALREADY_EXISTS) {
                    结果 = 错误码(e);
                    SetLastError(e);
                    w[i] = 保存;
                    break;
                }
            }
        }
        w[i] = 保存;
    }
    free(w);
    return 结果;
}

// 仅删空目录（不递归）；非空 -102、不存在 -2。
int64_t ryrt_dir_remove(const char* utf8_path) {
    int64_t 校验 = ryrt_path_validate(utf8_path);
    if (校验 != RYRT_OK) return 校验;
    wchar_t* w = 转宽(utf8_path);
    if (!w) return RYRT_E_UTF8;
    BOOL ok = RemoveDirectoryW(w);
    DWORD e = GetLastError();
    free(w);
    if (!ok) { SetLastError(e); return 当前错误(); }
    return RYRT_OK;
}

int64_t ryrt_dir_exists(const char* utf8_path) {    int64_t 校验 = ryrt_path_validate(utf8_path);
    if (校验 != RYRT_OK) return 校验;
    wchar_t* w = 转宽(utf8_path);
    if (!w) return RYRT_E_UTF8;
    DWORD attr = GetFileAttributesW(w);
    DWORD e = GetLastError();
    free(w);
    if (attr == INVALID_FILE_ATTRIBUTES) {
        if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND || e == ERROR_INVALID_DRIVE)
            return 0;
        return 错误码(e);
    }
    return (attr & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 0;
}

int64_t ryrt_dir_list(const char* utf8_path, char* out, int64_t capacity) {
    if (!out || capacity <= 0) return RYRT_E_INVALID;
    if (utf8_path && utf8_path[0]) {
        int64_t 校验 = ryrt_path_validate(utf8_path);
        if (校验 != RYRT_OK) return 校验;
    }
    wchar_t* w = 转宽(utf8_path && utf8_path[0] ? utf8_path : ".");
    if (!w) return RYRT_E_UTF8;
    size_t len = wcslen(w);
    wchar_t* pattern = (wchar_t*)malloc((len + 3) * sizeof(wchar_t));
    if (!pattern) { free(w); return RYRT_E_NOMEM; }
    wcscpy(pattern, w);
    if (len > 0 && pattern[len - 1] != L'\\' && pattern[len - 1] != L'/') wcscat(pattern, L"\\");
    wcscat(pattern, L"*");
    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW(pattern, &data);
    DWORD e = GetLastError();
    free(pattern);
    free(w);
    if (find == INVALID_HANDLE_VALUE) { SetLastError(e); return 当前错误(); }
    int64_t used = 0;
    do {
        if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0) continue;
        char name[4096];
        int64_t n = 转窄(data.cFileName, name, (int64_t)sizeof(name));
        if (n < 0) continue;
        if (used + n + 1 > capacity) { FindClose(find); return RYRT_E_CAPACITY; }
        memcpy(out + used, name, (size_t)n);
        used += n;
        out[used++] = '\n';
    } while (FindNextFileW(find, &data));
    FindClose(find);
    return used;
}

int64_t ryrt_getcwd(char* out, int64_t capacity) {
    if (!out || capacity <= 0) return RYRT_E_INVALID;
    DWORD need = GetCurrentDirectoryW(0, NULL);
    if (need == 0) return 当前错误();
    wchar_t* w = (wchar_t*)malloc((size_t)need * sizeof(wchar_t));
    if (!w) return RYRT_E_NOMEM;
    if (GetCurrentDirectoryW(need, w) == 0) { DWORD e = GetLastError(); free(w); SetLastError(e); return 当前错误(); }
    int64_t n = 转窄(w, out, capacity);
    free(w);
    return n;
}

int64_t ryrt_setcwd(const char* utf8_path) {
    int64_t 校验 = ryrt_path_validate(utf8_path);
    if (校验 != RYRT_OK) return 校验;
    wchar_t* w = 转宽(utf8_path);
    if (!w) return RYRT_E_UTF8;
    BOOL ok = SetCurrentDirectoryW(w);
    DWORD e = GetLastError();
    free(w);
    if (!ok) { SetLastError(e); return 当前错误(); }
    return RYRT_OK;
}

// ------------------------------------------------------------------
// 环境变量
// ------------------------------------------------------------------
int64_t ryrt_getenv(const char* utf8_name, char* out, int64_t capacity) {
    if (!out || capacity <= 0) return RYRT_E_INVALID;
    wchar_t* w = 转宽(utf8_name);
    if (!w) return RYRT_E_UTF8;
    // 查询长度时返回含 NUL 的所需字符数：空值变量为 1，不存在才为 0。
    DWORD need = GetEnvironmentVariableW(w, NULL, 0);
    if (need == 0) {
        DWORD e = GetLastError();
        free(w);
        return e == ERROR_ENVVAR_NOT_FOUND ? RYRT_E_NOTFOUND : 错误码(e);
    }
    wchar_t* value = (wchar_t*)malloc((size_t)need * sizeof(wchar_t));
    if (!value) { free(w); return RYRT_E_NOMEM; }
    SetLastError(ERROR_SUCCESS);
    DWORD got = GetEnvironmentVariableW(w, value, need);
    DWORD 读错 = GetLastError();
    free(w);
    if (got == 0) {
        // 空值变量：长度 0 且 ERROR_SUCCESS；仅真正的失败才返回错误码。
        if (读错 == ERROR_SUCCESS) { free(value); out[0] = 0; return 0; }
        free(value);
        return 错误码(读错);
    }
    int64_t n = 转窄(value, out, capacity);
    free(value);
    return n;
}

// ------------------------------------------------------------------
// 时间
// ------------------------------------------------------------------
// FILETIME 纪元（1601-01-01）到 Unix 纪元的 100ns 差。
#define RYRT_FILETIME_UNIX_EPOCH 116444736000000000LL

int64_t ryrt_wall_ms(void) {
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    int64_t v = ((int64_t)ft.dwHighDateTime << 32) | (int64_t)ft.dwLowDateTime;
    return (v - RYRT_FILETIME_UNIX_EPOCH) / 10000;
}

int64_t ryrt_tick_ms(void) { return (int64_t)GetTickCount64(); }

int64_t ryrt_deadline_after_ms(int64_t ms, int64_t* out) {
    if (!out) return RYRT_E_INVALID;
    if (ms < 0) ms = 0;
    *out = ryrt_tick_ms() + ms;
    return RYRT_OK;
}

int64_t ryrt_deadline_expired(const int64_t* deadline) {
    if (!deadline) return RYRT_E_INVALID;
    return ryrt_tick_ms() >= *deadline ? 1 : 0;
}

int64_t ryrt_perf_counter(void) {
    LARGE_INTEGER v;
    QueryPerformanceCounter(&v);
    return v.QuadPart;
}

int64_t ryrt_perf_frequency(void) {
    LARGE_INTEGER v;
    QueryPerformanceFrequency(&v);
    return v.QuadPart;
}

int64_t ryrt_sleep_ms(int64_t ms) {
    if (ms > 0) {
        if (ms > 0x7fffffff) ms = 0x7fffffff;
        Sleep((DWORD)ms);
    }
    return 0;
}

// ------------------------------------------------------------------
// 内存 / 映射
// ------------------------------------------------------------------
void* ryrt_alloc(int64_t bytes) { return bytes > 0 ? malloc((size_t)bytes) : NULL; }
void ryrt_free(void* ptr) { free(ptr); }
void ryrt_fill(void* ptr, int value, int64_t bytes) { if (ptr && bytes > 0) memset(ptr, value, (size_t)bytes); }

void* ryrt_map_readonly(const char* utf8_path, int64_t* out_size) {
    if (out_size) *out_size = 0;
    if (ryrt_path_validate(utf8_path) != RYRT_OK) return NULL;
    wchar_t* w = 转宽(utf8_path);
    if (!w) return NULL;
    HANDLE file = CreateFileW(w, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    free(w);
    if (file == INVALID_HANDLE_VALUE) return NULL;
    LARGE_INTEGER size;
    if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0) { CloseHandle(file); return NULL; }
    HANDLE mapping = CreateFileMappingW(file, NULL, PAGE_READONLY, 0, 0, NULL);
    if (!mapping) { CloseHandle(file); return NULL; }
    void* base = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    CloseHandle(mapping);
    CloseHandle(file);
    if (!base) return NULL;
    if (out_size) *out_size = size.QuadPart;
    return base;
}

int64_t ryrt_unmap(void* base, int64_t size) {
    (void)size;
    if (!base) return RYRT_E_INVALID;
    return UnmapViewOfFile(base) ? RYRT_OK : 当前错误();
}

// 句柄化只读映射：把 base/size 收进句柄表，句柄类型 = 映射。
typedef struct {
    void* base;
    int64_t size;
} 映射对象;

int64_t ryrt_map_open(const char* utf8_path, int64_t* out_size) {
    if (out_size) *out_size = 0;
    int64_t size = 0;
    void* base = ryrt_map_readonly(utf8_path, &size);
    if (!base) {
        int64_t 存在 = ryrt_file_exists(utf8_path);
        if (存在 < 0) return 存在;
        return 存在 == 0 ? RYRT_E_NOTFOUND : RYRT_E_IO;
    }
    映射对象* 对象 = (映射对象*)malloc(sizeof(映射对象));
    if (!对象) {
        UnmapViewOfFile(base);
        return RYRT_E_NOMEM;
    }
    对象->base = base;
    对象->size = size;
    int64_t 句柄 = 句柄登记(对象, RYRT_句柄_映射, RYRT_权_读);
    if (句柄 < 0) {
        free(对象);
        UnmapViewOfFile(base);
        return 句柄;
    }
    if (out_size) *out_size = size;
    return 句柄;
}

void* ryrt_map_base(int64_t 映射句柄, int64_t* out_size) {
    if (out_size) *out_size = 0;
    void* 对象 = NULL;
    if (句柄解析(映射句柄, RYRT_句柄_映射, RYRT_权_读, &对象) != RYRT_OK) return NULL;
    映射对象* 映射 = (映射对象*)对象;
    if (out_size) *out_size = 映射->size;
    return 映射->base;
}

int64_t ryrt_map_close(int64_t 映射句柄) {
    void* 对象 = NULL;
    int rc = 句柄摘除(映射句柄, RYRT_句柄_映射, &对象);
    if (rc != RYRT_OK) return rc;
    映射对象* 映射 = (映射对象*)对象;
    int64_t 结果 = UnmapViewOfFile(映射->base) ? RYRT_OK : 当前错误();
    free(映射);
    return 结果;
}

// ------------------------------------------------------------------
// P1：文件扩展 / 目录句柄枚举 / 基目录打开
// ------------------------------------------------------------------

// 与 ryrt_file_open 同一套模式语义；供「基目录打开」复用。
static int64_t 打开宽路径(const wchar_t* w, int mode) {
    DWORD access = 0;
    DWORD disposition = OPEN_EXISTING;
    int 权限 = 0;
    switch (mode) {
        case 0: access = GENERIC_READ; 权限 = RYRT_权_读; break;
        case 1: access = GENERIC_WRITE; disposition = CREATE_ALWAYS; 权限 = RYRT_权_写; break;
        case 2: access = GENERIC_READ | GENERIC_WRITE; 权限 = RYRT_权_读 | RYRT_权_写; break;
        case 3: access = GENERIC_WRITE; disposition = OPEN_ALWAYS; 权限 = RYRT_权_写; break;
        case 4: access = GENERIC_READ | GENERIC_WRITE; disposition = OPEN_ALWAYS;
                权限 = RYRT_权_读 | RYRT_权_写; break;
        case 5: access = GENERIC_WRITE; disposition = OPEN_ALWAYS; 权限 = RYRT_权_写; break;
        default: return RYRT_E_INVALID;
    }
    HANDLE h = CreateFileW(w, access, FILE_SHARE_READ, NULL, disposition, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD e = GetLastError();
    if (h == INVALID_HANDLE_VALUE) { SetLastError(e); return 当前错误(); }
    if (mode == 3) {
        LARGE_INTEGER zero; zero.QuadPart = 0;
        SetFilePointerEx(h, zero, NULL, FILE_END);
    }
    int64_t 句柄 = 句柄登记(h, RYRT_句柄_文件, 权限);
    if (句柄 < 0) { CloseHandle(h); return 句柄; }
    return 句柄;
}

int64_t ryrt_file_truncate(int64_t handle, int64_t length) {
    if (length < 0) return RYRT_E_INVALID;
    void* os对象 = NULL;
    int rc = 句柄解析(handle, RYRT_句柄_文件, RYRT_权_写, &os对象);
    if (rc != RYRT_OK) return rc;
    HANDLE h = (HANDLE)os对象;
    LARGE_INTEGER zero, 原位置;
    zero.QuadPart = 0;
    if (!SetFilePointerEx(h, zero, &原位置, FILE_CURRENT)) return 当前错误();
    LARGE_INTEGER 目标;
    目标.QuadPart = length;
    if (!SetFilePointerEx(h, 目标, NULL, FILE_BEGIN)) return 当前错误();
    BOOL ok = SetEndOfFile(h);
    DWORD e = GetLastError();
    LARGE_INTEGER 回位;
    回位.QuadPart = 原位置.QuadPart;
    SetFilePointerEx(h, 回位, NULL, FILE_BEGIN);
    if (!ok) { SetLastError(e); return 当前错误(); }
    return RYRT_OK;
}

int64_t ryrt_file_sync(int64_t handle) {
    void* os对象 = NULL;
    int rc = 句柄解析(handle, RYRT_句柄_文件, 0, &os对象);
    if (rc != RYRT_OK) return rc;
    return FlushFileBuffers((HANDLE)os对象) ? RYRT_OK : 当前错误();
}

int64_t ryrt_file_rename(const char* utf8_旧路径, const char* utf8_新路径, int 覆盖) {
    int64_t 校验 = ryrt_path_validate(utf8_旧路径);
    if (校验 != RYRT_OK) return 校验;
    校验 = ryrt_path_validate(utf8_新路径);
    if (校验 != RYRT_OK) return 校验;
    wchar_t* 旧 = 转宽(utf8_旧路径);
    if (!旧) return RYRT_E_UTF8;
    wchar_t* 新 = 转宽(utf8_新路径);
    if (!新) { free(旧); return RYRT_E_UTF8; }
    DWORD flags = 覆盖 ? MOVEFILE_REPLACE_EXISTING : 0;
    BOOL ok = MoveFileExW(旧, 新, flags);
    DWORD e = GetLastError();
    free(旧);
    free(新);
    if (!ok) { SetLastError(e); return 当前错误(); }
    return RYRT_OK;
}

int64_t ryrt_file_copy(const char* utf8_源, const char* utf8_目标, int 覆盖) {
    int64_t 校验 = ryrt_path_validate(utf8_源);
    if (校验 != RYRT_OK) return 校验;
    校验 = ryrt_path_validate(utf8_目标);
    if (校验 != RYRT_OK) return 校验;
    wchar_t* 源 = 转宽(utf8_源);
    if (!源) return RYRT_E_UTF8;
    wchar_t* 目标 = 转宽(utf8_目标);
    if (!目标) { free(源); return RYRT_E_UTF8; }
    BOOL ok = CopyFileW(源, 目标, 覆盖 ? FALSE : TRUE);
    DWORD e = GetLastError();
    free(源);
    free(目标);
    if (!ok) { SetLastError(e); return 当前错误(); }
    return RYRT_OK;
}

int64_t ryrt_file_readonly(const char* utf8_path) {
    int64_t 校验 = ryrt_path_validate(utf8_path);
    if (校验 != RYRT_OK) return 校验;
    wchar_t* w = 转宽(utf8_path);
    if (!w) return RYRT_E_UTF8;
    DWORD attr = GetFileAttributesW(w);
    DWORD e = GetLastError();
    free(w);
    if (attr == INVALID_FILE_ATTRIBUTES) {
        if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) return RYRT_E_NOTFOUND;
        return 错误码(e);
    }
    return (attr & FILE_ATTRIBUTE_READONLY) ? 1 : 0;
}

int64_t ryrt_file_set_readonly(const char* utf8_path, int 只读) {
    int64_t 校验 = ryrt_path_validate(utf8_path);
    if (校验 != RYRT_OK) return 校验;
    wchar_t* w = 转宽(utf8_path);
    if (!w) return RYRT_E_UTF8;
    DWORD attr = GetFileAttributesW(w);
    if (attr == INVALID_FILE_ATTRIBUTES) {
        DWORD e = GetLastError();
        free(w);
        if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) return RYRT_E_NOTFOUND;
        return 错误码(e);
    }
    if (只读) attr |= FILE_ATTRIBUTE_READONLY;
    else attr &= ~FILE_ATTRIBUTE_READONLY;
    BOOL ok = SetFileAttributesW(w, attr);
    DWORD e = GetLastError();
    free(w);
    if (!ok) { SetLastError(e); return 当前错误(); }
    return RYRT_OK;
}

int64_t ryrt_file_mtime_ms(const char* utf8_path) {
    int64_t 校验 = ryrt_path_validate(utf8_path);
    if (校验 != RYRT_OK) return 校验;
    wchar_t* w = 转宽(utf8_path);
    if (!w) return RYRT_E_UTF8;
    WIN32_FILE_ATTRIBUTE_DATA info;
    BOOL ok = GetFileAttributesExW(w, GetFileExInfoStandard, &info);
    DWORD e = GetLastError();
    free(w);
    if (!ok) { SetLastError(e); return 当前错误(); }
    ULONGLONG t = ((ULONGLONG)info.ftLastWriteTime.dwHighDateTime << 32)
                | (ULONGLONG)info.ftLastWriteTime.dwLowDateTime;
    if (t < 116444736000000000ULL) return 0;
    return (int64_t)((t - 116444736000000000ULL) / 10000ULL);
}

// 目录迭代器：句柄表里保存堆对象（FindFirstFile 句柄 + 当前项 + 绝对路径）。
typedef struct {
    HANDLE find;
    WIN32_FIND_DATAW 数据;
    int 首个;
    wchar_t 路径[1];  // 柔性尾数组
} 目录迭代;

int64_t ryrt_dir_open(const char* utf8_path) {
    if (utf8_path && utf8_path[0]) {
        int64_t 校验 = ryrt_path_validate(utf8_path);
        if (校验 != RYRT_OK) return 校验;
    }
    wchar_t* w = 转宽(utf8_path && utf8_path[0] ? utf8_path : ".");
    if (!w) return RYRT_E_UTF8;
    DWORD need = GetFullPathNameW(w, 0, NULL, NULL);
    if (need == 0) { DWORD e = GetLastError(); free(w); return 错误码(e); }
    目录迭代* 迭代 = (目录迭代*)malloc(sizeof(目录迭代) + (size_t)need * sizeof(wchar_t));
    if (!迭代) { free(w); return RYRT_E_NOMEM; }
    memset(迭代, 0, sizeof(目录迭代));
    DWORD got = GetFullPathNameW(w, need, 迭代->路径, NULL);
    free(w);
    if (got == 0) { free(迭代); return RYRT_E_IO; }
    size_t 路径长 = wcslen(迭代->路径);
    wchar_t* 模式 = (wchar_t*)malloc((路径长 + 3) * sizeof(wchar_t));
    if (!模式) { free(迭代); return RYRT_E_NOMEM; }
    wcscpy(模式, 迭代->路径);
    if (路径长 > 0 && 模式[路径长 - 1] != L'\\') wcscat(模式, L"\\");
    wcscat(模式, L"*");
    迭代->find = FindFirstFileW(模式, &迭代->数据);
    DWORD e = GetLastError();
    free(模式);
    if (迭代->find == INVALID_HANDLE_VALUE) {
        free(迭代);
        return (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) ? RYRT_E_NOTFOUND : 错误码(e);
    }
    迭代->首个 = 1;
    int64_t 句柄 = 句柄登记(迭代, RYRT_句柄_目录, RYRT_权_枚举);
    if (句柄 < 0) { FindClose(迭代->find); free(迭代); }
    return 句柄;
}

int64_t ryrt_dir_next(int64_t 目录句柄, char* out, int64_t capacity, int* out_type) {
    if (!out || capacity <= 0) return RYRT_E_INVALID;
    void* os对象 = NULL;
    int rc = 句柄解析(目录句柄, RYRT_句柄_目录, RYRT_权_枚举, &os对象);
    if (rc != RYRT_OK) return rc;
    目录迭代* 迭代 = (目录迭代*)os对象;
    for (;;) {
        if (迭代->首个) {
            迭代->首个 = 0;
        } else if (!FindNextFileW(迭代->find, &迭代->数据)) {
            DWORD e = GetLastError();
            return e == ERROR_NO_MORE_FILES ? 0 : 错误码(e);
        }
        if (wcscmp(迭代->数据.cFileName, L".") == 0 || wcscmp(迭代->数据.cFileName, L"..") == 0) continue;
        break;
    }
    int64_t n = 转窄(迭代->数据.cFileName, out, capacity);
    if (n < 0) return n;
    if (out_type) {
        DWORD a = 迭代->数据.dwFileAttributes;
        if (a & FILE_ATTRIBUTE_REPARSE_POINT) *out_type = RYRT_条目_链接;
        else if (a & FILE_ATTRIBUTE_DIRECTORY) *out_type = RYRT_条目_目录;
        else *out_type = RYRT_条目_文件;
    }
    return 1;
}

int64_t ryrt_dir_close(int64_t 目录句柄) {
    void* os对象 = NULL;
    int rc = 句柄摘除(目录句柄, RYRT_句柄_目录, &os对象);
    if (rc != RYRT_OK) return rc;
    目录迭代* 迭代 = (目录迭代*)os对象;
    if (迭代) {
        if (迭代->find && 迭代->find != INVALID_HANDLE_VALUE) FindClose(迭代->find);
        free(迭代);
    }
    return RYRT_OK;
}

// 相对路径校验：非空、非绝对、无 `..` 段。
static int 相对路径合法(const char* rel) {
    if (!rel || !rel[0]) return 0;
    if (rel[0] == '\\' || rel[0] == '/') return 0;
    if (rel[1] == ':') return 0;
    const char* p = rel;
    while (*p) {
        const char* q = p;
        while (*q && *q != '\\' && *q != '/') q++;
        if (q - p == 2 && p[0] == '.' && p[1] == '.') return 0;
        if (*q) q++;
        p = q;
    }
    return 1;
}

int64_t ryrt_file_open_at(int64_t 目录句柄, const char* utf8_相对路径, int mode) {
    void* os对象 = NULL;
    int rc = 句柄解析(目录句柄, RYRT_句柄_目录, RYRT_权_枚举, &os对象);
    if (rc != RYRT_OK) return rc;
    if (!相对路径合法(utf8_相对路径)) return RYRT_E_BADPATH;
    {
        int64_t 校验 = ryrt_path_validate(utf8_相对路径);
        if (校验 != RYRT_OK) return 校验;
    }
    目录迭代* 迭代 = (目录迭代*)os对象;
    wchar_t* 相对 = 转宽(utf8_相对路径);
    if (!相对) return RYRT_E_UTF8;
    size_t 目录长 = wcslen(迭代->路径);
    size_t 相对长 = wcslen(相对);
    wchar_t* 全 = (wchar_t*)malloc((目录长 + 相对长 + 2) * sizeof(wchar_t));
    if (!全) { free(相对); return RYRT_E_NOMEM; }
    wcscpy(全, 迭代->路径);
    if (目录长 > 0 && 全[目录长 - 1] != L'\\') wcscat(全, L"\\");
    wcscat(全, 相对);
    free(相对);
    int64_t 句柄 = 打开宽路径(全, mode);
    free(全);
    return 句柄;
}
