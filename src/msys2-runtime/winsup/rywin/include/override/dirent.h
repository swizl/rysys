/* dirent.h -- musl 后端下使用 Cygwin 的 dirent ABI。

   winsup 的 <sys/dirent.h> 定义 struct dirent / DIR / DT_*（Cygwin ABI，
   与 musl 的 Linux 布局不同）；函数原型原本由 newlib 的 <dirent.h> 提供。
   musl 的 <dirent.h> 会定义同名但不同布局的类型，因此这里完全取代它。 */

#ifndef __RYWIN_OVERRIDE_DIRENT_H__
#define __RYWIN_OVERRIDE_DIRENT_H__

#include "../sys/dirent.h"

#ifdef __cplusplus
extern "C" {
#endif

int alphasort (const struct dirent **, const struct dirent **);
int dirfd (DIR *);
int fdclosedir (DIR *);
DIR *opendir (const char *);
DIR *fdopendir (int);
struct dirent *readdir (DIR *);
int readdir_r (DIR *__restrict, struct dirent *__restrict,
	       struct dirent **__restrict);
void rewinddir (DIR *);
int scandir (const char *, struct dirent ***,
	     int (*) (const struct dirent *),
	     int (*) (const struct dirent **, const struct dirent **));
void seekdir (DIR *, long);
long telldir (DIR *);
int closedir (DIR *);
int scandirat (int, const char *, struct dirent ***,
	       int (*) (const struct dirent *),
	       int (*) (const struct dirent **, const struct dirent **));
int versionsort (const struct dirent **, const struct dirent **);

#ifdef __cplusplus
}
#endif

#endif /* __RYWIN_OVERRIDE_DIRENT_H__ */
