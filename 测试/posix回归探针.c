/* posix回归探针.c -- 客户端视角的 POSIX 回归探针。
 *
 * 用 musl 头 + crt0 + 新日月.dll 导入库编译（见 posix回归.sh），覆盖迁移文档
 * M5 退出标准里的子集：fork/exec/wait、pipe、stat、readdir、socketpair、
 * termios、signalfd、locale。每项打一行“通过/失败”，任一失败则退出码 1。
 */

#define _GNU_SOURCE 1

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <langinfo.h>
#include <locale.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>

static int failures;

static void check(const char *name, int ok)
{
    if (ok) {
        printf("通过：%s\n", name);
    } else {
        fprintf(stderr, "失败：%s（errno=%d）\n", name, errno);
        failures++;
    }
}

/* pipe + fork + waitpid：子进程写管道后以 7 退出。 */
static void test_pipe_fork_wait(void)
{
    int fds[2];
    char buf[2] = { 0, 0 };

    if (pipe(fds) != 0) {
        check("pipe 创建", 0);
        return;
    }
    pid_t pid = fork();
    if (pid < 0) {
        check("fork", 0);
        close(fds[0]);
        close(fds[1]);
        return;
    }
    if (pid == 0) {
        close(fds[0]);
        if (write(fds[1], "ok", 2) != 2) {
            _exit(9);
        }
        _exit(7);
    }
    close(fds[1]);
    ssize_t n = read(fds[0], buf, 2);
    int st = 0;
    waitpid(pid, &st, 0);

    check("pipe/fork 数据", n == 2 && memcmp(buf, "ok", 2) == 0);
    check("waitpid 退出码", WIFEXITED(st) && WEXITSTATUS(st) == 7);
    close(fds[0]);
}

static void test_stat(const char *self)
{
    struct stat st;

    memset(&st, 0, sizeof st);
    if (stat("/", &st) != 0 || !S_ISDIR(st.st_mode)) {
        fprintf(stderr, "  stat /：st_mode=0%o\n", (unsigned)st.st_mode);
    }
    check("stat /", stat("/", &st) == 0 && S_ISDIR(st.st_mode));
    memset(&st, 0, sizeof st);
    check("stat 自身", stat(self, &st) == 0 && st.st_size > 0);
}

static void test_readdir(void)
{
    DIR *d = opendir("/");
    if (!d) {
        check("opendir /", 0);
        return;
    }
    int found_dot = 0;
    int found_dev = 0;
    char seen[128] = { 0 };
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (strlen(seen) < sizeof seen - 32) {
            strncat(seen, e->d_name, 24);
            strncat(seen, " ", 2);
        }
        if (strcmp(e->d_name, ".") == 0) {
            found_dot = 1;
        } else if (strcmp(e->d_name, "dev") == 0) {
            found_dev = 1;
        }
    }
    closedir(d);
    if (!(found_dot && found_dev)) {
        fprintf(stderr, "  readdir 前几项：%s\n", seen);
    }
    check("readdir /（. 与 dev）", found_dot && found_dev);
}

static void test_socketpair(void)
{
    int sv[2];
    char buf[2] = { 0, 0 };

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) != 0) {
        check("socketpair 创建", 0);
        return;
    }
    ssize_t w = write(sv[0], "xy", 2);
    ssize_t r = read(sv[1], buf, 2);
    check("socketpair 往返", w == 2 && r == 2 && memcmp(buf, "xy", 2) == 0);
    close(sv[0]);
    close(sv[1]);
}

/* termios：在伪终端上关掉 ECHO 再读回。 */
static void test_termios(void)
{
    int fd = posix_openpt(O_RDWR | O_NOCTTY);
    if (fd < 0) {
        check("posix_openpt", 0);
        return;
    }
    check("grantpt/unlockpt", grantpt(fd) == 0 && unlockpt(fd) == 0);
    check("ptsname", ptsname(fd) != NULL);

    struct termios t;
    if (tcgetattr(fd, &t) != 0) {
        check("tcgetattr(pty)", 0);
        close(fd);
        return;
    }
    t.c_lflag &= ~ECHO;
    int set = tcsetattr(fd, TCSANOW, &t);
    struct termios t2;
    int get = tcgetattr(fd, &t2);
    check("termios ECHO 往返", set == 0 && get == 0 && (t2.c_lflag & ECHO) == 0);
    close(fd);
}

/* signalfd：阻塞 SIGUSR1 后自投递，从 fd 读出 ssi_signo。 */
static void test_signalfd(void)
{
    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGUSR1);
    if (sigprocmask(SIG_BLOCK, &mask, NULL) != 0) {
        check("sigprocmask", 0);
        return;
    }
    int sfd = signalfd(-1, &mask, 0);
    if (sfd < 0) {
        check("signalfd 创建", 0);
        sigprocmask(SIG_UNBLOCK, &mask, NULL);
        return;
    }
    kill(getpid(), SIGUSR1);
    struct signalfd_siginfo si;
    ssize_t n = read(sfd, &si, sizeof si);
    check("signalfd 收到 SIGUSR1",
          n == (ssize_t)sizeof si && si.ssi_signo == SIGUSR1);
    close(sfd);
    sigprocmask(SIG_UNBLOCK, &mask, NULL);
}

/* locale：UTF-8 码集、mbrtowc/wcrtomb 往返、strftime 年份。 */
static void test_locale(void)
{
    check("setlocale zh_CN.UTF-8", setlocale(LC_ALL, "zh_CN.UTF-8") != NULL);
    const char *codeset = nl_langinfo(CODESET);
    if (codeset == NULL || strcmp(codeset, "UTF-8") != 0) {
        fprintf(stderr, "  CODESET：%s\n", codeset ? codeset : "(null)");
    }
    check("CODESET=UTF-8", codeset != NULL && strcmp(codeset, "UTF-8") == 0);

    static const char utf8_zhong[] = "\xE4\xB8\xAD";
    mbstate_t mbs;
    memset(&mbs, 0, sizeof mbs);
    wchar_t wc = 0;
    size_t n = mbrtowc(&wc, utf8_zhong, 3, &mbs);
    if (!(n == 3 && wc == 0x4E2D)) {
        fprintf(stderr, "  mbrtowc：n=%zu wc=U+%04X\n", n, (unsigned)wc);
    }
    check("mbrtowc 中", n == 3 && wc == 0x4E2D);

    char out[8];
    memset(&mbs, 0, sizeof mbs);
    size_t m = wcrtomb(out, (wchar_t)0x4E2D, &mbs);
    if (!(m == 3 && memcmp(out, utf8_zhong, 3) == 0)) {
        fprintf(stderr, "  wcrtomb：m=%zu\n", m);
    }
    check("wcrtomb 中", m == 3 && memcmp(out, utf8_zhong, 3) == 0);

    time_t t = 0;
    struct tm tm;
    memset(&tm, 0, sizeof tm);
    gmtime_r(&t, &tm);
    char year[8] = { 0 };
    strftime(year, sizeof year, "%Y", &tm);
    check("strftime %Y", strcmp(year, "1970") == 0);
}

int main(int argc, char **argv)
{
    /* exec 覆盖：脚本用 --exec 启动，本进程 execv 自身并带 --exec-child，
       子进程（即本程序）返回 42，脚本据此判断 execv 是否真的替换成功。 */
    if (argc > 1 && strcmp(argv[1], "--exec-child") == 0) {
        FILE *f = fopen("exec-child.marker", "w");
        if (f) {
            fputs("ok", f);
            fclose(f);
        }
        return 42;
    }
    if (argc > 1 && strcmp(argv[1], "--fork-exec") == 0) {
        pid_t pid = fork();
        if (pid == 0) {
            char *av[] = { argv[0], (char *)"--exec-child", NULL };
            execv(argv[0], av);
            _exit(127);
        }
        int st = 0;
        waitpid(pid, &st, 0);
        printf("fork-exec: st=0x%x marker=%d\n", st,
               access("exec-child.marker", F_OK) == 0 ? 1 : 0);
        /* 子进程（exec 后的自身）以 42 退出，父进程必须通过 waitpid 原样拿到。 */
        return (WIFEXITED(st) && WEXITSTATUS(st) == 42) ? 0 : 10;
    }
    if (argc > 1 && strcmp(argv[1], "--exec") == 0) {
        char *av[] = { argv[0], (char *)"--exec-child", NULL };
        execv(argv[0], av);
        fprintf(stderr, "execv 失败：errno=%d\n", errno);
        return 99;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);

    test_pipe_fork_wait();
    test_stat(argv[0]);
    test_readdir();
    test_socketpair();
    test_termios();
    test_signalfd();
    test_locale();

    if (failures != 0) {
        fprintf(stderr, "posix回归：%d 项失败\n", failures);
        return 1;
    }
    printf("posix回归：全部通过\n");
    return 0;
}
