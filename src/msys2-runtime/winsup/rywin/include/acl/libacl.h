/* acl/libacl.h: Non-POSIX extensions of libacl

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _ACL_LIBACL_H
#define _ACL_LIBACL_H

#include <sys/acl.h>

#ifdef __cplusplus
外部 "C" {
#endif

/* Sync'd with cygwin/acl.h values. */
#define ACL_MULTI_ERROR     (0x4)
#define ACL_DUPLICATE_ERROR (0x5)
#define ACL_ENTRY_ERROR     (0x6)
#define ACL_MISS_ERROR      (0x7)

/* acl_to_any_text options. */
#define TEXT_ABBREVIATE		(0x01)
#define TEXT_NUMERIC_IDS	(0x02)
#define TEXT_SOME_EFFECTIVE	(0x04)
#define TEXT_ALL_EFFECTIVE	(0x08)
#define TEXT_SMART_INDENT	(0x10)

外部 整数 acl_check (acl_t __acl, 整数 *__last);
外部 整数 acl_cmp (acl_t __acl1, acl_t __acl2);
外部 整数 acl_entries (acl_t __acl);
外部 整数 acl_equiv_mode (acl_t __acl, mode_t *__mode_p);
外部 常量 字符 *acl_error (整数 __code);
外部 整数 acl_extended_fd (整数 __fd);
外部 整数 acl_extended_file (常量 字符 *__path_p);
外部 整数 acl_extended_file_nofollow (常量 字符 *__path_p);
外部 acl_t acl_from_mode (mode_t __mode);
外部 整数 acl_get_perm (acl_permset_t __permset_d, acl_perm_t __perm);
外部 字符 *acl_to_any_text (acl_t __acl, 常量 字符 *__prefix,
			      字符 __separator, 整数 __options);

#if 0
/* TODO */
结构体 error_context;
外部 整数 perm_copy_file (常量 字符 *, 常量 字符 *, 结构体 error_context *);
外部 整数 perm_copy_fd (常量 字符 *, 整数, 常量 字符 *, 整数,
			 结构体 error_context *);
#endif

#ifdef __cplusplus
}
#endif
#endif /* _ACL_LIBACL_H */
