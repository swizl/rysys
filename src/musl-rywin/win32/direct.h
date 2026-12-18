/* rysys musl 移植层：direct.h（msvcrt 的目录操作，映射到 musl 的 POSIX 接口）。 */
#ifndef RYWIN_DIRECT_H
#define RYWIN_DIRECT_H

#include "windows.h"

int _mkdir(const char *path);
int _wmkdir(const wchar_t *path);

#endif /* RYWIN_DIRECT_H */
