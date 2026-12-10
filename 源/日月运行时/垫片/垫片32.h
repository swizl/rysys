#ifndef 日月运行时_垫片32_H
#define 日月运行时_垫片32_H

// 32 位 ABI：专供日月 FFI。
// 语言的 `外部 函数` 对「整数64」签名要求所有参数均为整数64（C009），
// 因此指针/字符串混用的 FFI 入口统一用 32 位整数与指针；
// 文件大于 2 GiB 时 size/seek 返回 RYRT_E_IO，后续再提供全 64 位通道。

#include "垫片.h"

#ifdef __cplusplus
extern "C" {
#endif

int ryrt32_file_open(const char* utf8_path, int mode);
// follow=0 不跟随末段重解析点（默认）；follow=1 跟随，循环返回 -104。
int ryrt32_file_open_ex(const char* utf8_path, int mode, int follow);
// 路径校验：0 合法 / -7 UTF-8 / -8 过长 / -9 保留名或非法结尾。
int ryrt32_path_validate(const char* utf8_path);
// 句柄诊断（快照 / 重置）。
int ryrt32_diag_handle_live(void);
int ryrt32_diag_handle_peak(void);
int ryrt32_diag_handle_registered(void);
int ryrt32_diag_handle_removed(void);
int ryrt32_diag_reset(void);
int ryrt32_file_open_at(int dir_handle, const char* utf8_rel, int mode);
int ryrt32_file_read(int handle, void* buf, int bytes);
int ryrt32_file_read_at(int handle, int offset, void* buf, int bytes);
int ryrt32_file_write_at(int handle, int offset, const void* buf, int bytes);
int ryrt32_file_write(int handle, const void* buf, int bytes);
int ryrt32_file_seek(int handle, int offset, int whence);
int ryrt32_file_close(int handle);
int ryrt32_file_size(const char* utf8_path);
int ryrt32_file_exists(const char* utf8_path);
int ryrt32_file_delete(const char* utf8_path);
int ryrt32_file_sha256(const char* utf8_path, char* out_hex65);
int ryrt32_file_truncate(int handle, int length);
int ryrt32_file_sync(int handle);
int ryrt32_file_rename(const char* utf8_old, const char* utf8_new, int overwrite);
int ryrt32_file_copy(const char* utf8_src, const char* utf8_dst, int overwrite);
int ryrt32_file_readonly(const char* utf8_path);
int ryrt32_file_set_readonly(const char* utf8_path, int readonly);
// 修改时间（Unix 纪元毫秒）写入高/低 32 位；成功 0，失败负码
int ryrt32_file_mtime_ms(const char* utf8_path, int* out_high, int* out_low);

int ryrt32_dir_create(const char* utf8_path);
int ryrt32_dir_create_all(const char* utf8_path);
int ryrt32_dir_remove(const char* utf8_path);
int ryrt32_dir_exists(const char* utf8_path);
int ryrt32_dir_list(const char* utf8_path, char* out, int capacity);
int ryrt32_dir_open(const char* utf8_path);
int ryrt32_dir_next(int dir_handle, char* out_name, int capacity, int* out_type);
int ryrt32_dir_close(int dir_handle);

int ryrt32_getcwd(char* out, int capacity);
int ryrt32_setcwd(const char* utf8_path);
int ryrt32_getenv(const char* utf8_name, char* out, int capacity);

int ryrt32_tick_ms(void);
int ryrt32_sleep_ms(int ms);
// 绝对期限：写入 8 字节（现在 + ms）；成功 0，失败负码
int ryrt32_deadline_ms(int ms, int64_t* out);
// 1 已超期 / 0 未超期 / 负 错误
int ryrt32_deadline_expired(const int64_t* deadline);

void* ryrt32_alloc(int bytes);
// 对齐分配（_aligned_malloc）；必须用 ryrt32_free_aligned 释放。
void* ryrt32_alloc_aligned(int bytes, int align);
int   ryrt32_free_aligned(void* ptr);
int   ryrt32_fill(void* ptr, int value, int bytes);
void* ryrt32_map_readonly(const char* utf8_path, int* out_size);
int   ryrt32_unmap(void* base);
// 只读映射句柄：返回 >0 句柄 / 负 错误；大小为文件字节数。
int   ryrt32_map_open(const char* utf8_path, int* out_size);
void* ryrt32_map_base(int handle, int* out_size);
int ryrt32_map_close(int handle);

// 原子读写：addr 指向 4 字节对齐缓冲；内存序 0 松弛 / 1 获取 / 2 释放 / 3 获取释放 / 4 顺序一致。
// load 仅接受 0/1/4，store 仅接受 0/2/4；非法地址或内存序返回 -1。
int ryrt32_atomic_load(const void* addr, int order);
int ryrt32_atomic_store(void* addr, int value, int order);
// 返回加后的新值。
int ryrt32_atomic_add(void* addr, int delta, int order);
// 返回交换前的旧值。
int ryrt32_atomic_exchange(void* addr, int value, int order);
// 返回比较交换前的旧值（命中则写入新值）。
int ryrt32_atomic_compare_exchange(void* addr, int expected, int desired, int order);

#ifdef __cplusplus
}
#endif

#endif // 日月运行时_垫片32_H
