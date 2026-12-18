/* pwd.h -- musl 后端下使用 newlib/Cygwin 的 struct passwd。

   newlib 的 struct passwd 比 musl 多 pw_comment 字段，winsup passwd.cc
   依赖它；Cygwin ABI 以 newlib 布局为准。 */

#ifndef __RYWIN_OVERRIDE_PWD_H__
#define __RYWIN_OVERRIDE_PWD_H__

#include <sys/cdefs.h>
#include <sys/types.h>

struct passwd {
	char	*pw_name;		/* user name */
	char	*pw_passwd;		/* encrypted password */
	uid_t	pw_uid;			/* user uid */
	gid_t	pw_gid;			/* user gid */
	char	*pw_comment;		/* comment */
	char	*pw_gecos;		/* Honeywell login info */
	char	*pw_dir;		/* home directory */
	char	*pw_shell;		/* default shell */
};

#ifdef __cplusplus
extern "C" {
#endif

struct passwd	*getpwuid (uid_t);
struct passwd	*getpwnam (const char *);

#if __POSIX_VISIBLE >= 199506
int		 getpwnam_r (const char *, struct passwd *,
			char *, size_t, struct passwd **);
int		 getpwuid_r (uid_t, struct passwd *, char *,
			size_t, struct passwd **);
#endif

#if __MISC_VISIBLE || __XSI_VISIBLE >= 500
struct passwd	*getpwent (void);
void		 setpwent (void);
void		 endpwent (void);
#endif

#ifdef __cplusplus
}
#endif

#endif /* __RYWIN_OVERRIDE_PWD_H__ */
