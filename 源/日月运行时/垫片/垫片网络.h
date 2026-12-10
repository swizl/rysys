#ifndef 日月运行时_垫片网络_H
#define 日月运行时_垫片网络_H

// 网络与进程的 32 位 FFI 垫片（供日月 `外部 函数` 直接绑定）。
// 套接字/进程均用 32 位整数表示；失败返回负错误码。

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

int ryrt32_net_listen(int port);
int ryrt32_net_accept(int listener);
int ryrt32_net_connect(const char* host, int port);
int ryrt32_net_send(int sock, const void* buf, int len);
int ryrt32_net_recv(int sock, void* buf, int len);
int ryrt32_net_close(int sock);

// 限时接受/连接：deadline 为 8 字节绝对单调毫秒（可传 NULL = 无限等待）；
// 到期返回 RYRT_E_TIMEOUT，其余错误码同无限版本。
int ryrt32_net_accept_deadline(int listener, const int64_t* deadline);
int ryrt32_net_connect_deadline(const char* host, int port, const int64_t* deadline);
// 半关闭：只关发送方向，接收方向保持可读；对端 recv 读到 0（EOF）。
int ryrt32_net_shutdown_write(int sock);
// 监听/连接套接字的本地端口（getsockname）；失败返回负错误码。
int ryrt32_net_local_port(int sock);
// 主机名 → IPv4 点分十进制（UTF-8，NUL 结尾）；成功返回长度，失败负错误码。
int ryrt32_net_resolve(const char* host, char* out, int capacity);
// 读写超时（毫秒）：0 = 不超时；负值保持原值不动。
int ryrt32_net_set_timeout(int sock, int recv_ms, int send_ms);

// cmdline 为 UTF-8；wait 非 0 时等待结束并把退出码写入 out_exit。
// 成功返回 0，失败返回负错误码。
int ryrt32_process_run(const char* cmdline_utf8, int wait, int* out_exit);

// 程序 + 每行一个参数（参数内不得含换行），不经 shell。
// 空行表示空参数；行尾 \r 会被去掉。成功返回 0，失败返回负错误码。
int ryrt32_process_exec(const char* program_utf8, const char* args_lines_utf8,
                        int wait, int* out_exit);

// 设置「下一次进程创建」的显式环境：env_lines 每行一个 KEY=VALUE（空行忽略）。
// env_lines = "" 表示空环境（不继承）；设置后由下一次 ryrt32_process_exec 使用并清除。
// 返回 0；参数非法 -1；内存不足 -6。
int ryrt32_process_set_env(const char* env_lines_utf8);

// 环境快照：每行一个 KEY=VALUE（UTF-8、NUL 结尾）；返回字节数，容量不足 -15。
int ryrt32_environ_snapshot(char* out, int capacity);

// 多地址解析：每行一个地址文本（按系统返回顺序，IPv6 形如 ::1）；返回字节数，容量不足 -15。
int ryrt32_net_resolve_all(const char* host, char* out, int capacity);

// 本端/对端完整地址："ip:port"（IPv6 写作 "[ip]:port"）；返回字节数，容量不足 -15。
int ryrt32_net_local_addr(int sock, char* out, int capacity);
int ryrt32_net_peer_addr(int sock, char* out, int capacity);

// ---- UDP ----
int ryrt32_udp_open(void);
// 绑定 0.0.0.0:port；port = 0 取临时端口（配 ryrt32_net_local_port 查询）。
int ryrt32_udp_bind(int sock, int port);
// 文本按 UTF-8 字节发送；返回发送字节数（单数据报）。
int ryrt32_udp_send_to(int sock, const char* host, int port, const char* text);
// 收一个数据报；发送方地址写入 out_addr（调用方缓冲不少于 64 字节，NUL 结尾）。
int ryrt32_udp_recv_from(int sock, void* buf, int len, char* out_addr);

// 进程句柄：创建后不等待；等待 timeout_ms < 0 = 无限，到期 -12；终止后仍可等待取退出码。
// 句柄须用 ryrt32_process_close 关闭（重复关闭 -14）。
int ryrt32_process_create(const char* program_utf8, const char* args_lines_utf8);
// 显式继承一个同步句柄：handle 为 ryrt32_sync_* 的运行时句柄；
// 创建前仅对该 OS 句柄置可继承位，创建后恢复；子进程用 ryrt32_sync_attach 接入。
int ryrt32_process_create_inherit(const char* program_utf8, const char* args_lines_utf8, int handle);
int ryrt32_process_wait(int handle, int timeout_ms, int* out_exit);
int ryrt32_process_terminate(int handle);
int ryrt32_process_close(int handle);

#ifdef __cplusplus
}
#endif

#endif // 日月运行时_垫片网络_H
