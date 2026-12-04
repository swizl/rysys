/* sys/acl.h header file for Cygwin.
   Written by C. Vinschen.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef _SYS_ACL_H
#define _SYS_ACL_H

#include <_ansi.h>

#include <sys/types.h>
#include <sys/stat.h>

#ifdef __cplusplus
外部 "C" {
#endif

/* POSIX ACL types and functions.  The implementation is based on the
   internal original Solaris implementation as defined in cygwin/acl.h.
   However, we don't include cygwin/acl.h from here to avoid poisoning
   the namespace. */

/* acl_perm_t constants */
#define ACL_READ		(0x4)
#define ACL_WRITE		(0x2)
#define ACL_EXECUTE		(0x1)

/* acl_tag_t constants, in sync with values from cygwin/acl.h */
#define ACL_UNDEFINED_TAG	(0x0000)
#define ACL_USER_OBJ		(0x0001)
#define ACL_USER		(0x0002)
#define ACL_GROUP_OBJ		(0x0004)
#define ACL_GROUP		(0x0008)
#define ACL_MASK		(0x0010)
#define ACL_OTHER		(0x0020)

/* acl_type_t constants */
#define ACL_TYPE_ACCESS         (0x0)
#define ACL_TYPE_DEFAULT        (0x1)

/* qualifier constant */
#define ACL_UNDEFINED_ID        ((id_t) -1)

/* entry_id constants */
#define ACL_FIRST_ENTRY         (0x0)
#define ACL_NEXT_ENTRY          (0x1)

/* types */
类型定义 uint32_t acl_perm_t, acl_type_t, acl_tag_t;
类型定义 uint64_t acl_permset_t;
类型定义 uint64_t acl_entry_t;

结构体 __acl_t;
类型定义 结构体 __acl_t *acl_t;

外部 整数	acl_add_perm (acl_permset_t __permset_d, acl_perm_t __perm);
外部 整数	acl_calc_mask (acl_t *__acl_p);
外部 整数	acl_clear_perms (acl_permset_t __permset_d);
外部 整数	acl_copy_entry (acl_entry_t __dest_d, acl_entry_t __src_d);
外部 ssize_t	acl_copy_ext (空 *__buf_p, acl_t __acl, ssize_t __size);
外部 acl_t	acl_copy_int (常量 空 *__buf_p);
外部 整数	acl_create_entry (acl_t *__acl_p, acl_entry_t *__entry_p);
外部 整数	acl_delete_def_file (常量 字符 *__path_p);
外部 整数	acl_delete_entry (acl_t __acl, acl_entry_t __entry_d);
外部 整数	acl_delete_perm (acl_permset_t __permset_d, acl_perm_t __perm);
外部 acl_t	acl_dup (acl_t __acl);
外部 整数	acl_free (空 *__obj_p);
外部 acl_t	acl_from_text (常量 字符 *__buf_p);
外部 整数	acl_get_entry (acl_t __acl, 整数 __entry_id,
			       acl_entry_t *__entry_p);
外部 acl_t	acl_get_fd (整数 __fd);
外部 acl_t	acl_get_file (常量 字符 *__path_p, acl_type_t __type);
外部 整数	acl_get_permset (acl_entry_t __entry_d,
				 acl_permset_t *__permset_p);
外部 空    *acl_get_qualifier (acl_entry_t __entry_d);
外部 整数	acl_get_tag_type (acl_entry_t __entry_d,
				  acl_tag_t *__tag_type_p);
外部 acl_t	acl_init (整数 __count);
外部 整数	acl_set_fd (整数 __fd, acl_t __acl);
外部 整数	acl_set_file (常量 字符 *__path_p, acl_type_t __type,
			      acl_t __acl);
外部 整数	acl_set_permset (acl_entry_t __entry_d,
				 acl_permset_t __permset_d);
外部 整数	acl_set_qualifier (acl_entry_t __entry_d,
				   常量 空 *__tag_qualifier_p);
外部 整数	acl_set_tag_type (acl_entry_t __entry_d, acl_tag_t __tag_type);
外部 ssize_t	acl_size (acl_t __acl);
外部 字符    *acl_to_text (acl_t __acl, ssize_t *__len_p);
外部 整数	acl_valid (acl_t __acl);

#ifdef __cplusplus
}
#endif
#endif /* _SYS_ACL_H */
