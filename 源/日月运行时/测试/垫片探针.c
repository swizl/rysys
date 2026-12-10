#include "../垫片/垫片.h"
#include "../垫片/垫片32.h"
#include "../垫片/垫片网络.h"
#include "../垫片/垫片同步.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <winsock2.h>
#include <windows.h>

static int 失败 = 0;

static void 检查(const char* 名, int 条件) {
    printf("%s %s\n", 条件 ? "PASS" : "FAIL", 名);
    if (!条件) 失败++;
}

// 自测子进程模式（父进程经环境变量触发）：
//   RYRT_INHERIT_CHILD=<值>：接入继承的事件并置位，退出码 42；
//   RYRT_EMPTY_CHECK=1：读取空值变量 RYRT_EMPTY，退出码 43=存在且为空 / 44=不存在 / 45=其他。
static int 继承子模式(void) {
    char 值[32];
    DWORD 长 = GetEnvironmentVariableA("RYRT_INHERIT_CHILD", 值, (DWORD)sizeof(值));
    if (长 > 0 && 长 < sizeof(值)) {
        int 句柄 = ryrt32_sync_attach(atoi(值));
        if (句柄 <= 0) return 90;
        if (ryrt32_sync_event_set(句柄) != RYRT_OK) return 91;
        return 42;
    }
    长 = GetEnvironmentVariableA("RYRT_EMPTY_CHECK", 值, (DWORD)sizeof(值));
    if (长 > 0 && 长 < sizeof(值)) {
        char 空值[8];
        memset(空值, 0, sizeof(空值));
        int64_t r = ryrt32_getenv("RYRT_EMPTY", 空值, (int)sizeof(空值));
        if (r == 0 && 空值[0] == 0) return 43;
        return r == RYRT_E_NOTFOUND ? 44 : 45;
    }
    return -1;
}

// 取自身 exe 的 UTF-8 路径（中文目录下 GetModuleFileNameA 的 ANSI 结果不可用）。
static int 取自身路径(char* out, int capacity) {
    wchar_t 宽[MAX_PATH + 8];
    DWORD 宽长 = GetModuleFileNameW(NULL, 宽, (DWORD)(sizeof(宽) / sizeof(宽[0])));
    if (宽长 == 0) return 0;
    return WideCharToMultiByte(CP_UTF8, 0, 宽, (int)宽长, out, capacity - 1, NULL, NULL);
}

static DWORD WINAPI 客户端线程(LPVOID 参数) {
    (void)参数;
    Sleep(100);
    int s = ryrt32_net_connect("127.0.0.1", 18123);
    if (s < 0) return 1;
    if (ryrt32_net_send(s, "ping", 4) != 4) { ryrt32_net_close(s); return 2; }
    char buf[8];
    int n = ryrt32_net_recv(s, buf, 4);
    ryrt32_net_close(s);
    return (n == 4 && memcmp(buf, "pong", 4) == 0) ? 0 : 3;
}

int main(void) {
    int 子模式码 = 继承子模式();
    if (子模式码 >= 0) return 子模式码;

    const char* dir = "构建/垫片探针";
    const char* path = "构建/垫片探针/测试.txt";
    const char* text = "你好，日月运行时\nabcdef";

    if (ryrt_dir_exists(dir) == 0) {
        int64_t rc = ryrt_dir_create(dir);
        检查("目录创建", rc == RYRT_OK || rc == RYRT_E_EXISTS);
    } else {
        检查("目录已存在", 1);
    }

    if (ryrt_file_exists(path) == 1) ryrt_file_delete(path);

    int64_t h = ryrt_file_open(path, 1);
    检查("打开写入", h >= 0);
    if (h < 0) return 1;
    int64_t n = ryrt_file_write(h, text, (int64_t)strlen(text));
    检查("写入长度", n == (int64_t)strlen(text));
    检查("关闭写入", ryrt_file_close(h) == RYRT_OK);

    检查("文件存在", ryrt_file_exists(path) == 1);
    int64_t size = ryrt_file_size(path);
    检查("文件大小", size == (int64_t)strlen(text));

    h = ryrt_file_open(path, 0);
    检查("打开读取", h >= 0);
    char buf[256];
    memset(buf, 0, sizeof(buf));
    int64_t got = ryrt_file_read(h, buf, (int64_t)sizeof(buf));
    检查("读取长度", got == size);
    检查("读取内容", memcmp(buf, text, (size_t)size) == 0);
    检查("定位到 0", ryrt_file_seek(h, 0, 0) == 0);
    memset(buf, 0, sizeof(buf));
    got = ryrt_file_read(h, buf, 6);
    检查("重读前 6 字节", got == 6 && memcmp(buf, text, 6) == 0);
    检查("关闭读取", ryrt_file_close(h) == RYRT_OK);

    // ---- 句柄表：代际 / 类型 / 权限 / 存在性三态 ----
    {
        int64_t 已关 = h;  // 上一段刚关闭的文件句柄
        检查("关闭后旧句柄失效", ryrt_file_read(已关, buf, 1) == RYRT_E_BADHANDLE);
        检查("句柄 0 无效", ryrt_file_read(0, buf, 1) == RYRT_E_BADHANDLE);
        检查("打开不存在", ryrt_file_open("构建/垫片探针/不存在.txt", 0) == RYRT_E_NOTFOUND);

        int64_t 只读 = ryrt_file_open(path, 0);
        检查("只读打开", 只读 >= 0);
        检查("只读写被拒", ryrt_file_write(只读, "x", 1) == RYRT_E_ACCESS);
        检查("文件句柄当套接字", ryrt32_net_close((int)只读) == RYRT_E_BADHANDLE);
        检查("关闭只读", ryrt_file_close(只读) == RYRT_OK);

        int64_t 追加 = ryrt_file_open(path, 3);
        检查("追加打开", 追加 >= 0);
        检查("关闭追加", ryrt_file_close(追加) == RYRT_OK);

        int64_t 创建 = ryrt_file_open(path, 5);
        检查("只写或创建打开", 创建 >= 0);
        检查("关闭创建", ryrt_file_close(创建) == RYRT_OK);

        检查("不存在返回 0", ryrt_file_exists("构建/垫片探针/不存在.txt") == 0);
        检查("目录不算文件", ryrt_file_exists(dir) == 0);
        检查("目录存在 1", ryrt_dir_exists(dir) == 1);
        检查("文件不算目录", ryrt_dir_exists(path) == 0);
    }

    char hex[65];
    memset(hex, 0, sizeof(hex));
    检查("SHA-256", ryrt_file_sha256(path, hex) == 0 && strlen(hex) == 64);
    printf("SHA256=%s\n", hex);

    char list[4096];
    memset(list, 0, sizeof(list));
    int64_t used = ryrt_dir_list(dir, list, (int64_t)sizeof(list));
    检查("目录枚举", used > 0 && strstr(list, "测试.txt") != NULL);
    检查("枚举容量不足", ryrt_dir_list(dir, list, 2) == RYRT_E_CAPACITY);

    int64_t map_size = 0;
    void* base = ryrt_map_readonly(path, &map_size);
    检查("映射文件", base != NULL && map_size == size);
    if (base) {
        检查("映射内容", memcmp(base, text, (size_t)size) == 0);
        检查("解除映射", ryrt_unmap(base, map_size) == RYRT_OK);
    }

    // 句柄化映射：句柄 + 大小，基址可取，重复关闭 -14。
    {
        int64_t 映射大小 = 0;
        int64_t 映射句柄 = ryrt_map_open(path, &映射大小);
        检查("映射句柄打开", 映射句柄 > 0 && 映射大小 == size);
        int64_t 基址大小 = 0;
        void* 映射基址 = ryrt_map_base(映射句柄, &基址大小);
        检查("映射基址可取", 映射基址 != NULL && 基址大小 == size &&
             memcmp(映射基址, text, (size_t)size) == 0);
        检查("映射句柄关闭", ryrt_map_close(映射句柄) == RYRT_OK);
        检查("映射重复关闭", ryrt_map_close(映射句柄) == RYRT_E_BADHANDLE);
        检查("映射句柄缺失", ryrt_map_open("构建/垫片探针/不存在.txt", &映射大小) == RYRT_E_NOTFOUND);
    }

    char cwd[1024];
    memset(cwd, 0, sizeof(cwd));
    检查("当前目录", ryrt_getcwd(cwd, (int64_t)sizeof(cwd)) > 0);

    char env[1024];
    memset(env, 0, sizeof(env));
    int64_t env_n = ryrt_getenv("PATH", env, (int64_t)sizeof(env));
    检查("环境变量 PATH", env_n > 0);

    {
        static char 快照[65536];
        int 快照长 = ryrt32_environ_snapshot(快照, (int)sizeof(快照));
        检查("P3 环境快照", 快照长 > 0 && strstr(快照, "PATH=") != NULL);
        检查("P3 环境快照容量不足", ryrt32_environ_snapshot(快照, 4) == RYRT_E_CAPACITY);
    }
    {
        static char 地址表[512];
        int 地址长 = ryrt32_net_resolve_all("localhost", 地址表, (int)sizeof(地址表));
        检查("P3 多地址解析", 地址长 > 0);
    }

    检查("毫秒时钟", ryrt_tick_ms() > 0);
    检查("墙钟毫秒", ryrt_wall_ms() > 1600000000000LL);
    检查("高精度计时", ryrt_perf_frequency() > 0 && ryrt_perf_counter() > 0);
    {
        int64_t t0 = ryrt_tick_ms();
        ryrt_sleep_ms(30);
        检查("睡眠毫秒", ryrt_tick_ms() - t0 >= 25);
    }

    void* mem = ryrt_alloc(64);
    检查("分配内存", mem != NULL);
    if (mem) {
        ryrt_fill(mem, 0x5A, 64);
        检查("内存填充", ((unsigned char*)mem)[0] == 0x5A && ((unsigned char*)mem)[63] == 0x5A);
        ryrt_free(mem);
    }

    int listener = ryrt32_net_listen(18123);
    检查("网络监听", listener >= 0);
    HANDLE thread = CreateThread(NULL, 0, 客户端线程, NULL, 0, NULL);
    int server = ryrt32_net_accept(listener);
    检查("网络接受", server >= 0);
    char ping[8];
    memset(ping, 0, sizeof(ping));
    int ping_n = server >= 0 ? ryrt32_net_recv(server, ping, 4) : -1;
    检查("网络接收", ping_n == 4 && memcmp(ping, "ping", 4) == 0);
    if (server >= 0) {
        检查("网络发送", ryrt32_net_send(server, "pong", 4) == 4);
        ryrt32_net_close(server);
        检查("已关套接字失效", ryrt32_net_send(server, "x", 1) == RYRT_E_BADHANDLE);
    }

    ryrt32_net_close(listener);
    DWORD wait_rc = WaitForSingleObject(thread, 5000);
    DWORD client_rc = 99;
    GetExitCodeThread(thread, &client_rc);
    CloseHandle(thread);
    检查("网络客户端", wait_rc == WAIT_OBJECT_0 && client_rc == 0);

    int exit_code = -1;
    int process_rc = ryrt32_process_run("cmd.exe /c exit 7", 1, &exit_code);
    检查("创建进程", process_rc == 0 && exit_code == 7);

    检查("删除文件", ryrt_file_delete(path) == RYRT_OK);
    检查("删除后不存在", ryrt_file_exists(path) == 0);

    // ---- P1：文件扩展 / 目录句柄 / 基目录打开 / 进程参数 ----
    {
        const char* 甲 = "构建/垫片探针/甲.txt";
        const char* 乙 = "构建/垫片探针/乙.txt";
        const char* 丙 = "构建/垫片探针/丙.txt";
        ryrt_file_delete(甲);
        ryrt_file_delete(乙);
        ryrt_file_delete(丙);

        int64_t f = ryrt_file_open(甲, 1);
        检查("P1 写甲", f >= 0 && ryrt_file_write(f, "abcdef", 6) == 6);
        ryrt_file_close(f);
        检查("P1 重命名", ryrt_file_rename(甲, 乙, 0) == RYRT_OK);
        检查("P1 重命名后甲消失", ryrt_file_exists(甲) == 0);
        检查("P1 重命名后乙存在", ryrt_file_exists(乙) == 1);

        检查("P1 复制", ryrt_file_copy(乙, 丙, 0) == RYRT_OK);
        检查("P1 复制大小", ryrt_file_size(丙) == 6);

        f = ryrt_file_open(乙, 2);
        检查("P1 打开截断目标", f >= 0);
        检查("P1 截断到 3", ryrt_file_truncate(f, 3) == RYRT_OK);
        检查("P1 截断后大小", ryrt_file_size(乙) == 3);
        检查("P1 同步", ryrt_file_sync(f) == RYRT_OK);
        ryrt_file_close(f);

        检查("P1 只读初始为 0", ryrt_file_readonly(乙) == 0);
        检查("P1 设只读", ryrt_file_set_readonly(乙, 1) == RYRT_OK);
        检查("P1 只读为 1", ryrt_file_readonly(乙) == 1);
        检查("P1 取消只读", ryrt_file_set_readonly(乙, 0) == RYRT_OK);

        int 高 = 0, 低 = 0;
        检查("P1 修改时间", ryrt32_file_mtime_ms(乙, &高, &低) == 0 && 高 > 0);

        int64_t 目录 = ryrt_dir_open(dir);
        检查("P1 目录打开", 目录 >= 0);
        int 条目数 = 0, 见到乙 = 0, 类型 = 0;
        if (目录 >= 0) {
            char 名字[512];
            for (;;) {
                memset(名字, 0, sizeof(名字));
                int64_t r = ryrt_dir_next(目录, 名字, (int64_t)sizeof(名字), &类型);
                if (r <= 0) break;
                条目数++;
                if (strcmp(名字, "乙.txt") == 0) { 见到乙 = 1; 检查("P1 条目类型文件", 类型 == RYRT_条目_文件); }
            }
            检查("P1 目录读到文件", 条目数 > 0 && 见到乙 == 1);
            检查("P1 目录关闭", ryrt_dir_close(目录) == RYRT_OK);
        }

        int64_t 目录二 = ryrt_dir_open(dir);
        if (目录二 >= 0) {
            int64_t 子 = ryrt_file_open_at(目录二, "乙.txt", 0);
            检查("P1 基目录打开", 子 >= 0);
            if (子 >= 0) {
                char 小[8];
                memset(小, 0, sizeof(小));
                检查("P1 基目录读内容", ryrt_file_read(子, 小, 3) == 3 && memcmp(小, "abc", 3) == 0);
                ryrt_file_close(子);
            }
            检查("P1 拒绝 .. 穿越", ryrt_file_open_at(目录二, "../x", 0) == RYRT_E_BADPATH);
            检查("P1 拒绝绝对路径", ryrt_file_open_at(目录二, "C:\\x", 0) == RYRT_E_BADPATH);
            ryrt_dir_close(目录二);
        }

        int 退出 = -1;
        int 执行 = ryrt32_process_exec("C:\\Windows\\System32\\cmd.exe", "/c\nexit 9", 1, &退出);
        检查("P1 进程参数执行", 执行 == 0 && 退出 == 9);

        int 退出二 = -1;
        int 执行二 = ryrt32_process_exec("C:\\Windows\\System32\\cmd.exe", "/c\necho ab\"cd", 1, &退出二);
        检查("P1 引号参数", 执行二 == 0 && 退出二 == 0);

        ryrt_file_delete(乙);
        ryrt_file_delete(丙);
    }

    // ---- P3：句柄继承（显式单句柄白名单 + 子进程接入） ----
    {
        int 事件 = ryrt32_sync_event_create(0, 0);
        检查("P3 继承事件创建", 事件 > 0);
        int 系统值 = ryrt32_sync_system_value(事件);
        检查("P3 系统值有效", 系统值 > 0);
        检查("P3 系统值无效句柄", ryrt32_sync_system_value(0) == RYRT_E_BADHANDLE);
        检查("P3 接入无效值", ryrt32_sync_attach(0) == RYRT_E_BADHANDLE);

        char 自身[MAX_PATH * 3 + 8];
        memset(自身, 0, sizeof(自身));
        检查("P3 取自身路径", 取自身路径(自身, (int)sizeof(自身)) > 0);

        char 环境行[64];
        snprintf(环境行, sizeof(环境行), "RYRT_INHERIT_CHILD=%d", 系统值);
        ryrt32_process_set_env(环境行);

        int 子 = ryrt32_process_create_inherit(自身, "", 事件);
        检查("P3 继承创建", 子 > 0);
        int 子码 = -1;
        检查("P3 继承等待", 子 > 0 && ryrt32_process_wait(子, 5000, &子码) == RYRT_OK && 子码 == 42);
        int64_t 期限 = ryrt_tick_ms() + 5000;
        检查("P3 子进程置位事件", ryrt32_sync_event_wait(事件, &期限) == RYRT_OK);
        if (子 > 0) 检查("P3 继承进程关闭", ryrt32_process_close(子) == RYRT_OK);
        检查("P3 继承同步关闭", ryrt32_sync_close(事件) == RYRT_OK);

        检查("P3 继承无效句柄拒绝", ryrt32_process_create_inherit(自身, "", 0) == RYRT_E_BADHANDLE);
    }

    // ---- P3：空值环境变量（存在但为空 ≠ 不存在） ----
    {
        char 自身[MAX_PATH * 3 + 8];
        memset(自身, 0, sizeof(自身));
        if (取自身路径(自身, (int)sizeof(自身)) > 0) {
            ryrt32_process_set_env("RYRT_EMPTY_CHECK=1\nRYRT_EMPTY=");
            int 子 = ryrt32_process_create(自身, "");
            检查("P3 空值子进程创建", 子 > 0);
            int 子码 = -1;
            检查("P3 空值环境区分", 子 > 0 &&
                 ryrt32_process_wait(子, 5000, &子码) == RYRT_OK && 子码 == 43);
            if (子 > 0) 检查("P3 空值子进程关闭", ryrt32_process_close(子) == RYRT_OK);
        }
    }

    // ---- P3：路径校验 / 链接跟随 / 句柄诊断 ----
    {
        检查("P3 路径合法", ryrt_path_validate("构建/垫片探针/甲.txt") == RYRT_OK);
        检查("P3 路径点段合法", ryrt_path_validate("../x") == RYRT_OK);
        检查("P3 保留名 CON", ryrt_path_validate("构建/CON") == RYRT_E_BADPATH);
        检查("P3 保留名 COM1.txt", ryrt_path_validate("构建/COM1.txt") == RYRT_E_BADPATH);
        检查("P3 结尾点", ryrt_path_validate("构建/甲.") == RYRT_E_BADPATH);
        检查("P3 空路径", ryrt_path_validate("") == RYRT_E_INVALID);

        char 段[300];
        memset(段, 'a', sizeof(段));
        段[0] = 'x';
        段[255] = '\0';
        检查("P3 段长 255 合法", ryrt_path_validate(段) == RYRT_OK);
        段[255] = 'a';
        段[256] = '\0';
        检查("P3 段长 256 过长", ryrt_path_validate(段) == RYRT_E_NAMETOOLONG);

        const char* 诊断路 = "构建/垫片探针/诊断.txt";
        ryrt_file_delete(诊断路);
        ryrt_diag_reset();
        int64_t 基线 = ryrt_diag_handle_live();
        检查("P3 重置后登记=在用", ryrt_diag_handle_registered() == 基线);
        检查("P3 重置后摘除=0", ryrt_diag_handle_removed() == 0);
        int64_t 诊断句柄 = ryrt_file_open(诊断路, 1);
        检查("P3 诊断登记 +1", 诊断句柄 >= 0 && ryrt_diag_handle_live() == 基线 + 1);
        检查("P3 峰值不小于在用", ryrt_diag_handle_peak() >= ryrt_diag_handle_live());
        检查("P3 诊断关闭", ryrt_file_close(诊断句柄) == RYRT_OK);
        检查("P3 诊断摘除 +1", ryrt_diag_handle_live() == 基线 && ryrt_diag_handle_removed() == 1);

        int64_t 跟随 = ryrt_file_open_ex(诊断路, 0, 1);
        检查("P3 显式跟随打开", 跟随 >= 0);
        if (跟随 >= 0) ryrt_file_close(跟随);
        int64_t 不跟随 = ryrt_file_open_ex(诊断路, 0, 0);
        检查("P3 默认不跟随打开", 不跟随 >= 0);
        if (不跟随 >= 0) ryrt_file_close(不跟随);
        ryrt_file_delete(诊断路);
    }

    printf("失败数=%d\n", 失败);
    return 失败 == 0 ? 0 : 1;
}
