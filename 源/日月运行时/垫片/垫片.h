#ifndef 日月运行时_垫片_H
#define 日月运行时_垫片_H

// 日月最小运行时：NT 垫片（只做「进内核」这一层）
//
// 约定（日月标准 0.1）：
//   - 符号名一律 ASCII，供日月侧 `外部 函数` 直接绑定；
//   - 路径/环境变量均为 UTF-8，进入垫片后转 UTF-16W 调 Win32；
//   - 句柄为「槽号 + 代际 + 类型 + 权限」编码的非零正整数：0 无效、负数为错误码；
//     不把 OS HANDLE 泄漏给日月层（见 句柄登记/解析/摘除）；
//   - 所有函数不抛异常、不依赖 C++ 运行时。

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// ---- 通用错误码（负值，日月标准 E6-0 冻结段）----
#define RYRT_OK             0
#define RYRT_E_INVALID     -1
#define RYRT_E_NOTFOUND    -2
#define RYRT_E_ACCESS      -3
#define RYRT_E_EXISTS      -4
#define RYRT_E_IO          -5
#define RYRT_E_NOMEM       -6
#define RYRT_E_UTF8        -7
#define RYRT_E_NAMETOOLONG -8
#define RYRT_E_BADPATH     -9
#define RYRT_E_UNSUPPORTED -10
#define RYRT_E_BUSY        -11
#define RYRT_E_TIMEOUT     -12
#define RYRT_E_CLOSED      -13
#define RYRT_E_BADHANDLE   -14
#define RYRT_E_CAPACITY    -15
#define RYRT_E_ABORTED     -16
#define RYRT_E_STATE       -17
#define RYRT_E_OVERFLOW    -18
#define RYRT_E_CHECKSUM    -19
#define RYRT_E_PROTOCOL    -20

// ---- 子系统码段 ----
#define RYRT_E_NOTDIR       -101
#define RYRT_E_DIRNOTEMPTY  -102
#define RYRT_E_INUSE        -103
#define RYRT_E_REPARSE_LOOP -104
#define RYRT_E_CONNREFUSED  -121
#define RYRT_E_CONNRESET    -122
#define RYRT_E_DISCONNECTED -123
#define RYRT_E_ADDRNOTAVAIL -124
#define RYRT_E_RESOLVE      -125
#define RYRT_E_WOULDBLOCK   -126

// ---- 句柄类型 / 权限位 ----
#define RYRT_句柄_文件   1
#define RYRT_句柄_目录   2
#define RYRT_句柄_套接字 3
#define RYRT_句柄_同步   4
#define RYRT_句柄_读写锁 5
#define RYRT_句柄_条件   6
#define RYRT_句柄_映射   7
#define RYRT_句柄_进程   8
#define RYRT_句柄_线程   9

#define RYRT_权_读   1
#define RYRT_权_写   2
#define RYRT_权_执行 4
#define RYRT_权_删除 8
#define RYRT_权_枚举 16
#define RYRT_权_等待 32
#define RYRT_权_控制 64

// ---- 目录条目类型 ----
#define RYRT_条目_其他 0
#define RYRT_条目_文件 1
#define RYRT_条目_目录 2
#define RYRT_条目_链接 3

// 登记 OS 对象，返回句柄；表满返回 RYRT_E_NOMEM。
int64_t 句柄登记(void* os对象, int 类型, int 权限);
// 解析句柄：0 成功；-14 无效/类型不符；-3 权限不足。出对象可为 NULL。
int     句柄解析(int64_t 句柄, int 类型, int 权限, void** 出对象);
// 摘除句柄（关闭前调用）：0 成功；-14 无效/类型不符。出对象可为 NULL。
int     句柄摘除(int64_t 句柄, int 类型, void** 出对象);

// ---- 文件 ----
// 打开模式（枚举，非位掩码）：
//   0 只读(必须存在) / 1 只写(创建+截断) / 2 读写(必须存在)
//   3 追加(创建) / 4 读写或创建(不截断) / 5 只写或创建(不截断)
int64_t ryrt_file_open(const char* utf8_path, int mode);
// 同上，但显式指定是否跟随末段重解析点（符号链接 / 目录联接）：
//   follow=0 不跟随（标准默认，安全）；follow=1 跟随，重解析点循环返回 RYRT_E_REPARSE_LOOP。
int64_t ryrt_file_open_ex(const char* utf8_path, int mode, int follow);
// 基目录式打开：相对路径不得绝对、不得含 `..` 段（越界返回 RYRT_E_BADPATH）。
int64_t ryrt_file_open_at(int64_t 目录句柄, const char* utf8_相对路径, int mode);
int64_t ryrt_file_read(int64_t handle, void* buf, int64_t bytes);
// 指定偏移读/写：不改变文件游标（保存→定位→I/O→恢复）。
int64_t ryrt_file_read_at(int64_t handle, int64_t offset, void* buf, int64_t bytes);
int64_t ryrt_file_write_at(int64_t handle, int64_t offset, const void* buf, int64_t bytes);
int64_t ryrt_file_write(int64_t handle, const void* buf, int64_t bytes);
// whence：0 起始，1 当前，2 末尾；返回新偏移，失败 <0
int64_t ryrt_file_seek(int64_t handle, int64_t offset, int whence);
int64_t ryrt_file_close(int64_t handle);
// 截断到指定长度（不改变游标）
int64_t ryrt_file_truncate(int64_t handle, int64_t length);
// 刷盘
int64_t ryrt_file_sync(int64_t handle);
int64_t ryrt_file_size(const char* utf8_path);
// 存在性三态：1 是文件 / 0 不存在 / 负 错误（-3 权限不足等；目录不算文件）
int64_t ryrt_file_exists(const char* utf8_path);
int64_t ryrt_file_delete(const char* utf8_path);
// 覆盖=1 时替换目标
int64_t ryrt_file_rename(const char* utf8_旧路径, const char* utf8_新路径, int 覆盖);
int64_t ryrt_file_copy(const char* utf8_源, const char* utf8_目标, int 覆盖);
// 只读属性三态：1 只读 / 0 可写 / 负 错误
int64_t ryrt_file_readonly(const char* utf8_path);
int64_t ryrt_file_set_readonly(const char* utf8_path, int 只读);
// 最后修改时间（Unix 纪元毫秒），失败为负
int64_t ryrt_file_mtime_ms(const char* utf8_path);
// 流式 SHA-256，输出 64 个小写十六进制字符 + 结尾 0；成功返回 0
int64_t ryrt_file_sha256(const char* utf8_path, char* out_hex65);

// ---- 路径校验（日月标准 8.2）----
// 合法返回 0；非法 UTF-8 -7；全路径 > 32767 字节或单段 > 255 字节 -8；
// 保留名（CON/PRN/AUX/NUL/COM1..9/LPT1..9）或段以 `.`/空格结尾 -9。
int64_t ryrt_path_validate(const char* utf8_path);

// ---- 句柄诊断（快照 / 重置）----
// 快照 = 四个计数一起读：在用 / 峰值 / 累计登记 / 累计摘除。
int64_t ryrt_diag_handle_live(void);
int64_t ryrt_diag_handle_peak(void);
int64_t ryrt_diag_handle_registered(void);
int64_t ryrt_diag_handle_removed(void);
// 仅清空计数，不影响在用句柄；成功 0。
int64_t ryrt_diag_reset(void);

// ---- 目录 ----
int64_t ryrt_dir_create(const char* utf8_path);
// 递归建目录（逐段 CreateDirectoryW；已存在视为成功）。
int64_t ryrt_dir_create_all(const char* utf8_path);
// 仅删空目录：非空 -102、不存在 -2。
int64_t ryrt_dir_remove(const char* utf8_path);
// 存在性三态：1 是目录 / 0 不存在 / 负 错误
int64_t ryrt_dir_exists(const char* utf8_path);
// 以换行分隔输出目录项（仅名字），返回写入字节数；容量不足返回 RYRT_E_CAPACITY
int64_t ryrt_dir_list(const char* utf8_path, char* out, int64_t capacity);
// 目录句柄枚举：打开后逐个取条目
int64_t ryrt_dir_open(const char* utf8_path);
// 1 取到条目 / 0 枚举结束 / 负 错误；名字写入 out（UTF-8 NUL 结尾），类型写入 out_type
int64_t ryrt_dir_next(int64_t 目录句柄, char* out, int64_t capacity, int* out_type);
int64_t ryrt_dir_close(int64_t 目录句柄);

int64_t ryrt_getcwd(char* out, int64_t capacity);
int64_t ryrt_setcwd(const char* utf8_path);
int64_t ryrt_getenv(const char* utf8_name, char* out, int64_t capacity);

// ---- 时间 ----
// 单调时钟（自开机，毫秒）；墙钟为 Unix 纪元毫秒（系统时间可回拨）
int64_t ryrt_wall_ms(void);
int64_t ryrt_tick_ms(void);
// 绝对期限（单调时钟毫秒）：写入 现在 + ms；expired 判定 1/0
int64_t ryrt_deadline_after_ms(int64_t ms, int64_t* out);
int64_t ryrt_deadline_expired(const int64_t* deadline);
int64_t ryrt_perf_counter(void);
int64_t ryrt_perf_frequency(void);
int64_t ryrt_sleep_ms(int64_t ms);

// ---- 内存 / 映射 ----
void* ryrt_alloc(int64_t bytes);
void  ryrt_free(void* ptr);
void  ryrt_fill(void* ptr, int value, int64_t bytes);
void* ryrt_map_readonly(const char* utf8_path, int64_t* out_size);
int64_t ryrt_unmap(void* base, int64_t size);

// ---- 只读文件映射（句柄化，日月标准 9.2）----
// 打开只读映射：成功返回映射句柄并把大小写入 out_size；失败为负错误码。
int64_t ryrt_map_open(const char* utf8_path, int64_t* out_size);
// 取映射基址与大小；句柄无效/类型不符返回 NULL（错误码经 ryrt_diag 不可得，调用方按 NULL 判定）。
void* ryrt_map_base(int64_t 映射句柄, int64_t* out_size);
// 解除映射并释放句柄；重复关闭返回 RYRT_E_BADHANDLE。
int64_t ryrt_map_close(int64_t 映射句柄);

#ifdef __cplusplus
}
#endif

#endif // 日月运行时_垫片_H
