#include "垫片32.h"
#include <stddef.h>
#include <stdint.h>
#include <stdatomic.h>
#include <limits.h>
#include <malloc.h>

int ryrt32_file_open(const char* utf8_path, int mode) {
    int64_t r = ryrt_file_open(utf8_path, mode);
    if (r < 0) return (int)r;
    if (r > INT_MAX) { ryrt_file_close(r); return RYRT_E_IO; }
    return (int)r;
}

int ryrt32_file_open_ex(const char* utf8_path, int mode, int follow) {
    int64_t r = ryrt_file_open_ex(utf8_path, mode, follow);
    if (r < 0) return (int)r;
    if (r > INT_MAX) { ryrt_file_close(r); return RYRT_E_IO; }
    return (int)r;
}

int ryrt32_path_validate(const char* utf8_path) { return (int)ryrt_path_validate(utf8_path); }

int ryrt32_diag_handle_live(void) { return (int)ryrt_diag_handle_live(); }
int ryrt32_diag_handle_peak(void) { return (int)ryrt_diag_handle_peak(); }
int ryrt32_diag_handle_registered(void) { return (int)ryrt_diag_handle_registered(); }
int ryrt32_diag_handle_removed(void) { return (int)ryrt_diag_handle_removed(); }
int ryrt32_diag_reset(void) { return (int)ryrt_diag_reset(); }

int ryrt32_file_read(int handle, void* buf, int bytes) {
    if (bytes < 0) return RYRT_E_INVALID;
    int64_t r = ryrt_file_read((int64_t)handle, buf, (int64_t)bytes);
    return r < 0 ? (int)r : (int)r;
}

int ryrt32_file_read_at(int handle, int offset, void* buf, int bytes) {
    if (bytes < 0 || offset < 0) return RYRT_E_INVALID;
    int64_t r = ryrt_file_read_at((int64_t)handle, (int64_t)offset, buf, (int64_t)bytes);
    return r < 0 ? (int)r : (int)r;
}

int ryrt32_file_write_at(int handle, int offset, const void* buf, int bytes) {
    if (bytes < 0 || offset < 0) return RYRT_E_INVALID;
    int64_t r = ryrt_file_write_at((int64_t)handle, (int64_t)offset, buf, (int64_t)bytes);
    return r < 0 ? (int)r : (int)r;
}

int ryrt32_file_write(int handle, const void* buf, int bytes) {
    if (bytes < 0) return RYRT_E_INVALID;
    int64_t r = ryrt_file_write((int64_t)handle, buf, (int64_t)bytes);
    return r < 0 ? (int)r : (int)r;
}

int ryrt32_file_seek(int handle, int offset, int whence) {
    int64_t r = ryrt_file_seek((int64_t)handle, (int64_t)offset, whence);
    if (r < 0) return (int)r;
    if (r > INT_MAX) return RYRT_E_IO;
    return (int)r;
}

int ryrt32_file_close(int handle) { return (int)ryrt_file_close((int64_t)handle); }

int ryrt32_file_size(const char* utf8_path) {
    int64_t r = ryrt_file_size(utf8_path);
    if (r < 0) return (int)r;
    if (r > INT_MAX) return RYRT_E_IO;
    return (int)r;
}

int ryrt32_file_exists(const char* utf8_path) { return (int)ryrt_file_exists(utf8_path); }
int ryrt32_file_delete(const char* utf8_path) { return (int)ryrt_file_delete(utf8_path); }
int ryrt32_file_sha256(const char* utf8_path, char* out_hex65) { return (int)ryrt_file_sha256(utf8_path, out_hex65); }

int ryrt32_dir_create(const char* utf8_path) { return (int)ryrt_dir_create(utf8_path); }
int ryrt32_dir_create_all(const char* utf8_path) { return (int)ryrt_dir_create_all(utf8_path); }
int ryrt32_dir_remove(const char* utf8_path) { return (int)ryrt_dir_remove(utf8_path); }
int ryrt32_dir_exists(const char* utf8_path) { return (int)ryrt_dir_exists(utf8_path); }

int ryrt32_dir_list(const char* utf8_path, char* out, int capacity) {
    if (capacity <= 0) return RYRT_E_INVALID;
    int64_t r = ryrt_dir_list(utf8_path, out, (int64_t)capacity);
    return r < 0 ? (int)r : (int)r;
}

int ryrt32_getcwd(char* out, int capacity) {
    int64_t r = ryrt_getcwd(out, (int64_t)capacity);
    return r < 0 ? (int)r : (int)r;
}

int ryrt32_setcwd(const char* utf8_path) { return (int)ryrt_setcwd(utf8_path); }

int ryrt32_getenv(const char* utf8_name, char* out, int capacity) {
    int64_t r = ryrt_getenv(utf8_name, out, (int64_t)capacity);
    return r < 0 ? (int)r : (int)r;
}

int ryrt32_tick_ms(void) { return (int)ryrt_tick_ms(); }
int ryrt32_sleep_ms(int ms) { return (int)ryrt_sleep_ms((int64_t)ms); }

int ryrt32_deadline_ms(int ms, int64_t* out) {
    return (int)ryrt_deadline_after_ms((int64_t)ms, out);
}

int ryrt32_deadline_expired(const int64_t* deadline) {
    return (int)ryrt_deadline_expired(deadline);
}

void* ryrt32_alloc(int bytes) { return bytes > 0 ? ryrt_alloc((int64_t)bytes) : NULL; }
void* ryrt32_alloc_aligned(int bytes, int align) {
    if (bytes <= 0 || align <= 0) return NULL;
    return _aligned_malloc((size_t)bytes, (size_t)align);
}
int ryrt32_free_aligned(void* ptr) { if (ptr) _aligned_free(ptr); return RYRT_OK; }
void ryrt32_free(void* ptr) { ryrt_free(ptr); }
int ryrt32_fill(void* ptr, int value, int bytes) {
    if (ptr && bytes > 0) ryrt_fill(ptr, value, (int64_t)bytes);
    return RYRT_OK;
}

void* ryrt32_map_readonly(const char* utf8_path, int* out_size) {
    int64_t size = 0;
    void* base = ryrt_map_readonly(utf8_path, &size);
    if (!base) return NULL;
    if (size > INT_MAX) { ryrt_unmap(base, size); return NULL; }
    if (out_size) *out_size = (int)size;
    return base;
}

int ryrt32_unmap(void* base) { return (int)ryrt_unmap(base, 0); }

int ryrt32_map_open(const char* utf8_path, int* out_size) {
    int64_t size = 0;
    int64_t h = ryrt_map_open(utf8_path, &size);
    if (h < 0) return (int)h;
    if (h > INT_MAX || size > INT_MAX) { ryrt_map_close(h); return RYRT_E_IO; }
    if (out_size) *out_size = (int)size;
    return (int)h;
}

void* ryrt32_map_base(int handle, int* out_size) {
    int64_t size = 0;
    void* base = ryrt_map_base((int64_t)handle, &size);
    if (!base) return NULL;
    if (size > INT_MAX) return NULL;
    if (out_size) *out_size = (int)size;
    return base;
}

int ryrt32_map_close(int handle) { return (int)ryrt_map_close((int64_t)handle); }

// ---- P1 扩展：文件 / 目录句柄 / 修改时间 ----
int ryrt32_file_open_at(int dir_handle, const char* utf8_rel, int mode) {
    int64_t r = ryrt_file_open_at((int64_t)dir_handle, utf8_rel, mode);
    if (r < 0) return (int)r;
    if (r > INT_MAX) { ryrt_file_close(r); return RYRT_E_IO; }
    return (int)r;
}

int ryrt32_file_truncate(int handle, int length) {
    int64_t r = ryrt_file_truncate((int64_t)handle, (int64_t)length);
    return (int)r;
}

int ryrt32_file_sync(int handle) { return (int)ryrt_file_sync((int64_t)handle); }

int ryrt32_file_rename(const char* utf8_old, const char* utf8_new, int overwrite) {
    return (int)ryrt_file_rename(utf8_old, utf8_new, overwrite);
}

int ryrt32_file_copy(const char* utf8_src, const char* utf8_dst, int overwrite) {
    return (int)ryrt_file_copy(utf8_src, utf8_dst, overwrite);
}

int ryrt32_file_readonly(const char* utf8_path) { return (int)ryrt_file_readonly(utf8_path); }
int ryrt32_file_set_readonly(const char* utf8_path, int readonly) {
    return (int)ryrt_file_set_readonly(utf8_path, readonly);
}

int ryrt32_file_mtime_ms(const char* utf8_path, int* out_high, int* out_low) {
    int64_t v = ryrt_file_mtime_ms(utf8_path);
    if (v < 0) return (int)v;
    if (out_high) *out_high = (int)((uint64_t)v >> 32);
    if (out_low) *out_low = (int)((uint64_t)v & 0xFFFFFFFFu);
    return RYRT_OK;
}

int ryrt32_dir_open(const char* utf8_path) {
    int64_t r = ryrt_dir_open(utf8_path);
    if (r < 0) return (int)r;
    if (r > INT_MAX) { ryrt_dir_close(r); return RYRT_E_IO; }
    return (int)r;
}

int ryrt32_dir_next(int dir_handle, char* out_name, int capacity, int* out_type) {
    int64_t r = ryrt_dir_next((int64_t)dir_handle, out_name, (int64_t)capacity, out_type);
    return (int)r;
}

int ryrt32_dir_close(int dir_handle) { return (int)ryrt_dir_close((int64_t)dir_handle); }

// ---- 原子读写：显式内存序（C11；作用于调用方 4 字节对齐缓冲）----
// 内存序：0 松弛 / 1 获取 / 2 释放 / 3 获取释放 / 4 顺序一致。
static _Atomic(int32_t)* 原子指针(void* addr) { return (_Atomic(int32_t)*)addr; }

static int 序有效_加载(int order) { return order == 0 || order == 1 || order == 4; }
static int 序有效_存储(int order) { return order == 0 || order == 2 || order == 4; }
static int 序有效_读改写(int order) { return order >= 0 && order <= 4; }

static memory_order 序映射(int order) {
    switch (order) {
        case 0: return memory_order_relaxed;
        case 1: return memory_order_acquire;
        case 2: return memory_order_release;
        case 3: return memory_order_acq_rel;
        default: return memory_order_seq_cst;
    }
}

int ryrt32_atomic_load(const void* addr, int order) {
    if (!addr || !序有效_加载(order)) return RYRT_E_INVALID;
    return (int)atomic_load_explicit((const _Atomic(int32_t)*)addr, 序映射(order));
}

int ryrt32_atomic_store(void* addr, int value, int order) {
    if (!addr || !序有效_存储(order)) return RYRT_E_INVALID;
    atomic_store_explicit(原子指针(addr), (int32_t)value, 序映射(order));
    return RYRT_OK;
}

// 返回加后的新值。
int ryrt32_atomic_add(void* addr, int delta, int order) {
    if (!addr || !序有效_读改写(order)) return RYRT_E_INVALID;
    int32_t 旧 = atomic_fetch_add_explicit(原子指针(addr), (int32_t)delta, 序映射(order));
    return (int)(int32_t)((int64_t)旧 + (int64_t)delta);
}

// 返回交换前的旧值。
int ryrt32_atomic_exchange(void* addr, int value, int order) {
    if (!addr || !序有效_读改写(order)) return RYRT_E_INVALID;
    return (int)atomic_exchange_explicit(原子指针(addr), (int32_t)value, 序映射(order));
}

// 返回比较交换前的旧值（命中则写入新值，未命中只回旧值）。
int ryrt32_atomic_compare_exchange(void* addr, int expected, int desired, int order) {
    if (!addr || !序有效_读改写(order)) return RYRT_E_INVALID;
    int32_t 期望 = (int32_t)expected;
    memory_order 失 = (order == 0 || order == 2) ? memory_order_relaxed
                    : (order == 1 || order == 3) ? memory_order_acquire
                    : memory_order_seq_cst;
    atomic_compare_exchange_strong_explicit(原子指针(addr), &期望, (int32_t)desired,
                                            序映射(order), 失);
    return (int)期望;
}
