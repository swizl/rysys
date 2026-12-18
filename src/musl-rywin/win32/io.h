/* rysys musl 移植层：io.h（msvcrt 的 fd/流辅助，映射到 musl 的 POSIX 等价物）。 */
#ifndef RYWIN_IO_H
#define RYWIN_IO_H

#include <stdio.h>
#include <unistd.h>

#define _fileno(f) fileno(f)
#define _fseeki64(f, off, whence) fseeko((f), (off_t)(off), (whence))
#define _ftelli64(f) ((long long)ftello(f))

/* 文本/二进制模式在 musl 上无意义，_setmode 退化为空操作 */
static inline int _setmode(int fd, int mode)
{
    (void)fd;
    (void)mode;
    return 0;
}

/* msvcrt 的宽字符/私有辅助函数（实现在 rywin_shim.c） */
FILE *_wfopen(const wchar_t *path, const wchar_t *mode);
int _wremove(const wchar_t *path);
int _wrename(const wchar_t *from, const wchar_t *to);
wchar_t *_wgetenv(const wchar_t *name);
int _putenv_s(const char *name, const char *value);
int _getpid(void);

#endif /* RYWIN_IO_H */
