/* sec/posixacl.cc: POSIX ACL functions based on Solaris ACLs.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <unistd.h>
#include "cygerrno.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "tls_pbuf.h"
#include "sec_posixacl.h"
#include <acl/libacl.h>

#define _ENTRY_SIZE(_cnt) ((_cnt) * sizeof (aclent_t))
#define _ACL_SIZE(_cnt)	  (sizeof (__acl_ext_t) + _ENTRY_SIZE (_cnt))
#define ACL_SIZE(_acl)    ({ acl_t __acl = _acl; \
			     _ACL_SIZE((__acl)->count - (__acl)->deleted); \
			  })
#define ACL_PERM_MASK		(ACL_READ | ACL_WRITE | ACL_EXECUTE)

外部 "C" acl_t
acl_init (整数 count)
{
  acl_t acl;

  如果 (count < 0 || count > UINT16_MAX)
    {
      set_errno (EINVAL);
      返回 NULL;
    }
  acl = (acl_t) calloc (1, 大小 (__acl_t));
  如果 (!acl)
    返回 NULL;
  acl->entry = (aclent_t *) calloc (count, 大小 (aclent_t));
  如果 (!acl->entry)
    {
      free (acl);
      返回 NULL;
    }
  acl->magic = ACL_MAGIC;
  acl->max_count = count;
  返回 acl;
}

外部 "C" acl_t
acl_dup (acl_t acl)
{
  __try
    {
      acl_t new_acl = acl_init (acl->max_count);
      如果 (new_acl)
	{
	  uint16_t new_idx = 0;

	  循环 (uint16_t idx = 0; idx < acl->count; ++idx)
	    如果 (acl->entry[idx].a_type != ACL_DELETED_TAG)
	      new_acl->entry[new_idx++] = acl->entry[idx];
	  new_acl->magic = ACL_MAGIC;
	  new_acl->count = new_idx;
	  返回 new_acl;
	}
    }
  __except (EINVAL) {}
  __endtry
  返回 NULL;
}

外部 "C" 整数
acl_free (空 *obj_p)
{
  __try
    {
      acl_t acl;

      如果 (obj_p)
	{
	  如果 (malloc_usable_size (obj_p) >= 大小 (__acl_t))
	    {
	      acl = (acl_t) obj_p;
	      如果 (acl->magic == ACL_MAGIC)
		free (acl->entry);
	    }
	  free (obj_p);
	  返回 0;
	}
      set_errno (EINVAL);
    }
  __except (EINVAL) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
acl_valid (acl_t acl)
{
  __try
    {
      如果 (!(__aclcheck (acl->entry, acl->count, NULL, 真)))
	返回 0;
      set_errno (EINVAL);
    }
  __except (EINVAL) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
acl_copy_entry (acl_entry_t dest_d, acl_entry_t src_d)
{
  __try
    {
      uint16_t d_idx, s_idx;
      acl_t d_acl, s_acl;

      d_acl = __from_entry (dest_d, d_idx);
      s_acl = __from_entry (src_d, s_idx);
      如果 (d_acl && s_acl)
	{
	  d_acl->entry[d_idx] = s_acl->entry[s_idx];
	  返回 0;
	}
      set_errno (EINVAL);
    }
  __except (EINVAL) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
acl_create_entry (acl_t *acl_p, acl_entry_t *entry_p)
{
  __try
    {
      acl_t acl = *acl_p;
      uint16_t idx;

      如果 (acl->deleted > 0)
	{
	  循环 (idx = 0; idx < acl->count; ++idx)
	    如果 (acl->entry[idx].a_type == ACL_DELETED_TAG)
	      {
		*entry_p = __to_entry (acl, idx);
		--acl->deleted;
		跳转 fill_entry;
	      }
	}
      如果 (acl->count >= acl->max_count)
	{
	  aclent_t *new_e;

	  new_e = (aclent_t *) realloc (acl->entry,
					_ENTRY_SIZE (acl->max_count + 1));
	  如果 (!new_e)
	    __leave;
	  acl->entry = new_e;
	  ++acl->max_count;
	}
      idx = acl->count++;
      *entry_p = __to_entry (acl, idx);
    fill_entry:
      acl->entry[idx].a_type = ACL_UNDEFINED_TAG;
      acl->entry[idx].a_id = ACL_UNDEFINED_ID;
      acl->entry[idx].a_perm = 0;
      返回 0;
    }
  __except (EINVAL) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
acl_delete_entry (acl_t acl, acl_entry_t entry_d)
{
  __try
    {
      acl_t acl_p;
      uint16_t idx;

      acl_p = __from_entry (entry_d, idx);

      如果 (acl_p == acl)
	{
	  acl_p->entry[idx].a_type = ACL_DELETED_TAG;
	  acl_p->entry[idx].a_id = ACL_UNDEFINED_ID;
	  acl_p->entry[idx].a_perm = 0;
	  返回 0;
	}
      set_errno (EINVAL);
    }
  __except (EINVAL) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
acl_get_entry (acl_t acl, 整数 entry_id, acl_entry_t *entry_p)
{
  __try
    {
      uint16_t idx;

      如果 (entry_id == ACL_FIRST_ENTRY)
	acl->next = 0;
      否则 如果 (entry_id != ACL_NEXT_ENTRY)
	{
	  set_errno (EINVAL);
	  __leave;
	}
      做
	{
	  如果 (acl->next >= acl->count)
	    返回 0;
	  idx = acl->next++;
	}
      当 (acl->entry[idx].a_type == ACL_DELETED_TAG);
      *entry_p = __to_entry (acl, idx);
      返回 1;
    }
  __except (EINVAL) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
acl_calc_mask (acl_t *acl_p)
{
  __try
    {
      acl_t acl = *acl_p;
      mode_t mask = 0;

      mask = __aclcalcmask (acl->entry, acl->count);
      /* If __aclcalcmask returns -1 we're done.  Otherwise create a
         mask entry here. */
      如果 (mask != (acl_perm_t) -1)
	{
	  acl_entry_t entry_d;
	  uint16_t mask_idx;

	  如果 (acl_create_entry (&acl, &entry_d) < 0)
	    __leave;
	  如果 (!__from_entry (entry_d, mask_idx))
	    {
	      set_errno (EINVAL);
	      __leave;
	    }
	  acl->entry[mask_idx].a_type = ACL_MASK;
	  acl->entry[mask_idx].a_id = ACL_UNDEFINED_ID;
	  acl->entry[mask_idx].a_perm = mask;
	  *acl_p = acl;
	}
      返回 0;
    }
  __except (EINVAL) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
acl_clear_perms (acl_permset_t permset_d)
{
  __try
    {
      acl_t acl;
      uint16_t idx;

      acl = __from_permset (permset_d, idx);
      如果 (acl)
	{
	  acl->entry[idx].a_perm = 0;
	  返回 0;
	}
      set_errno (EINVAL);
    }
  __except (EINVAL) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
acl_add_perm (acl_permset_t permset_d, acl_perm_t perm)
{
  __try
    {
      acl_t acl;
      uint16_t idx;

      acl = __from_permset (permset_d, idx);
      如果 (acl && !(perm & ~ACL_PERM_MASK))
	{
	  acl->entry[idx].a_perm |= perm;
	  返回 0;
	}
      set_errno (EINVAL);
    }
  __except (EINVAL) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
acl_delete_perm (acl_permset_t permset_d, acl_perm_t perm)
{
  __try
    {
      acl_t acl;
      uint16_t idx;

      acl = __from_permset (permset_d, idx);
      如果 (acl && !(perm & ~ACL_PERM_MASK))
	{
	  acl->entry[idx].a_perm &= ~perm;
	  返回 0;
	}
      set_errno (EINVAL);
    }
  __except (EINVAL) {}
  __endtry
      返回 -1;
}

外部 "C" 整数
acl_get_permset (acl_entry_t entry_d, acl_permset_t *permset_p)
{
  __try
    {
      acl_t acl;
      uint16_t idx;

      acl = __from_entry (entry_d, idx);
      如果 (acl)
	{
	  *permset_p = (acl_permset_t) entry_d;
	  返回 0;
	}
      set_errno (EINVAL);
    }
  __except (EINVAL) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
acl_set_permset (acl_entry_t entry_d, acl_permset_t permset_d)
{
  __try
    {
      acl_t acl_e, acl_p;
      uint16_t idx_e, idx_p;

      acl_e = __from_entry (entry_d, idx_e);
      acl_p = __from_permset (permset_d, idx_p);
      如果 (acl_e && acl_p && !(acl_p->entry[idx_p].a_perm & ~ACL_PERM_MASK))
	{
	  acl_e->entry[idx_e].a_perm = acl_p->entry[idx_p].a_perm;
	  返回 0;
	}
      set_errno (EINVAL);
    }
  __except (EINVAL) {}
  __endtry
  返回 -1;
}

外部 "C" 空 *
acl_get_qualifier (acl_entry_t entry_d)
{
  __try
    {
      acl_t acl;
      uint16_t idx;

      acl = __from_entry (entry_d, idx);
      如果 (acl && (acl->entry[idx].a_type & (ACL_USER | ACL_GROUP)))
	{
	  id_t *id = (id_t *) malloc (大小 (id_t));
	  如果 (id)
	    {
	      *id = acl->entry[idx].a_id;
	      返回 (空 *) id;
	    }
	}
      否则
	set_errno (EINVAL);
    }
  __except (EINVAL) {}
  __endtry
  返回 NULL;
}

外部 "C" 整数
acl_set_qualifier (acl_entry_t entry_d, 常量 空 *qualifier_p)
{
  __try
    {
      acl_t acl;
      uint16_t idx;

      acl = __from_entry (entry_d, idx);
      如果 (acl && (acl->entry[idx].a_type & (ACL_USER | ACL_GROUP)))
	{
	  acl->entry[idx].a_id = *(id_t *) qualifier_p;
	  返回 0;
	}
      set_errno (EINVAL);
    }
  __except (EINVAL) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
acl_get_tag_type (acl_entry_t entry_d, acl_tag_t *tag_type_p)
{
  __try
    {
      acl_t acl;
      uint16_t idx;

      acl = __from_entry (entry_d, idx);
      如果 (acl)
	{
	  *tag_type_p = acl->entry[idx].a_type;
	  返回 0;
	}
      set_errno (EINVAL);
    }
  __except (EINVAL) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
acl_set_tag_type (acl_entry_t entry_d, acl_tag_t tag_type)
{
  __try
    {
      acl_t acl;
      uint16_t idx;

      acl = __from_entry (entry_d, idx);
      如果 (acl)
	开关 (tag_type)
	  {
	  情况 ACL_USER_OBJ:
	  情况 ACL_GROUP_OBJ:
	  情况 ACL_MASK:
	  情况 ACL_OTHER:
	    acl->entry[idx].a_id = ACL_UNDEFINED_ID;
	    fallthrough;
	  情况 ACL_USER:
	  情况 ACL_GROUP:
	    acl->entry[idx].a_type = tag_type;
	    返回 0;
	  默认:
	    中断;
	  }
      set_errno (EINVAL);
    }
  __except (EINVAL) {}
  __endtry
  返回 -1;
}

外部 "C" ssize_t
acl_size (acl_t acl)
{
  __try
    {
      返回 (ssize_t) ACL_SIZE (acl);
    }
  __except (EINVAL) {}
  __endtry
  返回 -1;
}

外部 "C" ssize_t
acl_copy_ext (空 *buf_p, acl_t acl, ssize_t size)
{
  __try
    {
      ssize_t ext_size = (ssize_t) ACL_SIZE (acl);

      如果 (size <= 0)
	set_errno (EINVAL);
      否则 如果 (ext_size > size)
	set_errno (ERANGE);
      否则
	{
	  uint16_t ext_idx = 0;
	  __acl_ext_t *acl_ext = (__acl_ext_t *) buf_p;

	  acl_ext->count = acl->count - acl->deleted;
	  循环 (uint16_t idx = 0; idx < acl->count; ++idx)
	    如果 (acl->entry[idx].a_type != ACL_DELETED_TAG)
	      acl_ext->entry[ext_idx++] = acl->entry[idx];
	  返回 ext_size;
	}
    }
  __except (EINVAL) {}
  __endtry
  返回 -1;
}

外部 "C" acl_t
acl_copy_int (常量 空 *buf_p)
{
  __try
    {
      acl_t acl;
      __acl_ext_t *acl_ext = (__acl_ext_t *) buf_p;

      acl = acl_init (acl_ext->count);
      如果 (acl)
	{
	  memcpy (acl->entry, acl_ext->entry, _ENTRY_SIZE (acl_ext->count));
	  acl->count = acl_ext->count;
	  返回 acl;
	}
    }
  __except (EINVAL) {}
  __endtry
  返回 NULL;
}

外部 "C" acl_t
acl_from_text (常量 字符 *buf_p)
{
  __try
    {
      返回 (acl_t) __aclfromtext (buf_p, NULL, 真);
    }
  __except (EINVAL) {}
  __endtry
  返回 NULL;
}

外部 "C" 字符 *
acl_to_text (acl_t acl, ssize_t *len_p)
{
  __try
    {
      字符 *ret = __acltotext (acl->entry, acl->count, NULL, '\n',
			       TEXT_IS_POSIX
			       | TEXT_SOME_EFFECTIVE
			       | TEXT_END_SEPARATOR);
      如果 (ret && len_p)
	*len_p = strlen (ret);
      返回 ret;
    }
  __except (EINVAL) {}
  __endtry
  返回 NULL;
}

acl_t
fhandler_base::acl_get (acl_type_t type)
{
  set_errno (ENOTSUP);
  返回 NULL;
}

acl_t
fhandler_disk_file::acl_get (acl_type_t type)
{
  acl_t acl = NULL;
  整数 oret = 0;

  __try
    {
      tmp_pathbuf tp;
      aclent_t *aclbufp;
      uint16_t cnt, access_cnt;

      如果 (!pc.has_acls ())
	{
	  set_errno (ENOTSUP);
	  __leave;
	}
      如果 (type == ACL_TYPE_DEFAULT && !pc.isdir ())
	{
	  set_errno (ENOTDIR);
	  __leave;
	}
      aclbufp = (aclent_t *) tp.c_get ();
      如果 (!get_handle ())
	{
	  query_open (query_read_control);
	  如果 (!(oret = open (O_BINARY, 0)))
	    __leave;
	}
      cnt = facl (GETACL, MAX_ACL_ENTRIES, aclbufp);
      如果 (cnt < 0)
	__leave;
      /* Set access_cnt to number of non-default entries from file ACL. */
      如果 (!pc.isdir ())
	access_cnt = cnt;
      否则
	循环 (access_cnt = 0; access_cnt < cnt; ++access_cnt)
	  如果 (aclbufp[access_cnt].a_type & ACL_DEFAULT)
	    中断;
      如果 (type == ACL_TYPE_ACCESS)
	{
	  acl = acl_init (access_cnt);
	  如果 (!acl)
	    __leave;
	  memcpy (acl->entry, aclbufp, _ENTRY_SIZE (access_cnt));
	  acl->count = access_cnt;
	}
      否则
	{
	  cnt -= access_cnt;
	  acl = acl_init (cnt);
	  如果 (acl && cnt)
	    {
	      memcpy (acl->entry, aclbufp + access_cnt, _ENTRY_SIZE (cnt));
	      acl->count = cnt;
	      循环 (cnt = 0; cnt < acl->count; ++cnt)
		acl->entry[cnt].a_type &= ~ACL_DEFAULT;
	    }
	}
    }
  __except (EINVAL) {}
  __endtry
  如果 (oret)
    close_fs ();
  返回 acl;
}

acl_t
fhandler_socket_local::acl_get (acl_type_t type)
{
  如果 (!dev ().isfs ())
    /* acl_get_fd on a socket. */
    返回 fhandler_base::acl_get (type);

  /* acl_get_fd on a socket opened with O_PATH or acl_get_file on a
     socket file. */
  如果 (get_flags () & O_PATH)
    {
      set_errno (EBADF);
      返回 NULL;
    }
  fhandler_disk_file fh (pc);
  返回 fh.acl_get (type);
}

#ifdef __WITH_AF_UNIX
acl_t
fhandler_socket_unix::acl_get (acl_type_t type)
{
  如果 (!dev ().isfs ())
    /* acl_get_fd on a socket. */
    返回 fhandler_base::acl_get (type);

  /* acl_get_fd on a socket opened with O_PATH or acl_get_file on a
     socket file. */
  如果 (get_flags () & O_PATH)
    {
      set_errno (EBADF);
      返回 NULL;
    }
  fhandler_disk_file fh (pc);
  返回 fh.acl_get (type);
}
#endif

外部 "C" acl_t
acl_get_fd (整数 fd)
{
  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    返回 NULL;
  返回 cfd->acl_get (ACL_TYPE_ACCESS);
}

外部 "C" acl_t
acl_get_file (常量 字符 *path_p, acl_type_t type)
{
  如果 (type != ACL_TYPE_ACCESS && type != ACL_TYPE_DEFAULT)
    {
      set_errno (EINVAL);
      返回 NULL;
    }
  fhandler_base *fh;
  如果 (!(fh = build_fh_name (path_p, PC_SYM_FOLLOW, stat_suffixes)))
    返回 NULL;
  如果 (fh->error ())
    {
      set_errno (fh->error ());
      返回 NULL;
    }
  acl_t acl = fh->acl_get (type);
  删除 fh;
  返回 acl;
}

整数
fhandler_base::acl_set (acl_t acl, acl_type_t type)
{
  set_errno (ENOTSUP);
  返回 -1;
}

整数
fhandler_disk_file::acl_set (acl_t acl, acl_type_t type)
{
  整数 ret = -1;
  整数 oret = 0;

  __try
    {
      tmp_pathbuf tp;
      aclent_t *aclbufp, *aclbuf_from_file;
      uint16_t cnt, cnt_from_file, access_cnt;

      如果 (!pc.has_acls ())
	{
	  set_errno (ENOTSUP);
	  __leave;
	}
      如果 (type == ACL_TYPE_DEFAULT && !pc.isdir ())
	{
	  set_errno (ENOTDIR);
	  __leave;
	}
      如果 (acl->count > MAX_ACL_ENTRIES)
	{
	  set_errno (EINVAL);
	  __leave;
	}
      aclbuf_from_file = (aclent_t *) tp.c_get ();
      如果 (!get_handle ())
	{
	  query_open (query_write_dac);
	  如果 (!(oret = open (O_BINARY, 0)))
	    __leave;
	}
      cnt_from_file = facl (GETACL, MAX_ACL_ENTRIES, aclbuf_from_file);
      如果 (cnt_from_file < 0)
	__leave;
      aclbufp = (aclent_t *) tp.c_get ();
      /* Set access_cnt to number of non-default entries from file ACL. */
      如果 (!pc.isdir ())
	access_cnt = cnt_from_file;
      否则
	循环 (access_cnt = 0; access_cnt < cnt_from_file; ++access_cnt)
	  如果 (aclbuf_from_file[access_cnt].a_type & ACL_DEFAULT)
	    中断;
      如果 (type == ACL_TYPE_ACCESS)
	{
	  /* Check if the number of ACEs fits into the buffer. */
	  如果 (acl->count - acl->deleted + cnt_from_file - access_cnt
	      > MAX_ACL_ENTRIES)
	    {
	      set_errno (EINVAL);
	      __leave;
	    }
	  /* Copy the new ACL entries. */
	  cnt = 0;
	  循环 (uint16_t idx = 0; idx < acl->count; ++idx)
	    如果 (acl->entry[idx].a_type != ACL_DELETED_TAG)
	      aclbufp[cnt++] = acl->entry[idx];
	  /* Append default ACL from file, if any. */
	  如果 (access_cnt < cnt_from_file)
	    {
	      memcpy (aclbufp + cnt, aclbuf_from_file + access_cnt,
		      _ENTRY_SIZE (cnt_from_file - access_cnt));
	      cnt += cnt_from_file - access_cnt;
	    }
	}
      否则
	{
	  /* Check if the number of ACEs fits into the buffer. */
	  如果 (acl->count - acl->deleted + access_cnt > MAX_ACL_ENTRIES)
	    {
	      set_errno (EINVAL);
	      __leave;
	    }
	  /* Copy non-default entries from file. */
	  memcpy (aclbufp, aclbuf_from_file, _ENTRY_SIZE (access_cnt));
	  cnt = access_cnt;
	  /* Append new default ACL entries (and add ACL_DEFAULT flag). */
	  循环 (uint16_t idx = 0; idx < acl->count; ++idx)
	    如果 (acl->entry[idx].a_type != ACL_DELETED_TAG)
	      {
		aclbufp[cnt] = acl->entry[idx];
		aclbufp[cnt++].a_type |= ACL_DEFAULT;
	      }
	}
      ret = facl (SETACL, cnt, aclbufp);
    }
  __except (EINVAL) {}
  __endtry
  如果 (oret)
    close_fs ();
  返回 ret;
}

整数
fhandler_socket_local::acl_set (acl_t acl, acl_type_t type)
{
  如果 (!dev ().isfs ())
    /* acl_set_fd on a socket. */
    返回 fhandler_base::acl_set (acl, type);

  /* acl_set_fd on a socket opened with O_PATH or acl_set_file on a
     socket file. */
  如果 (get_flags () & O_PATH)
    {
      set_errno (EBADF);
      返回 -1;
    }
  fhandler_disk_file fh (pc);
  返回 fh.acl_set (acl, type);
}

#ifdef __WITH_AF_UNIX
整数
fhandler_socket_unix::acl_set (acl_t acl, acl_type_t type)
{
  如果 (!dev ().isfs ())
    /* acl_set_fd on a socket. */
    返回 fhandler_base::acl_set (acl, type);

  /* acl_set_fd on a socket opened with O_PATH or acl_set_file on a
     socket file. */
  如果 (get_flags () & O_PATH)
    {
      set_errno (EBADF);
      返回 -1;
    }
  fhandler_disk_file fh (pc);
  返回 fh.acl_set (acl, type);
}
#endif

外部 "C" 整数
acl_set_fd (整数 fd, acl_t acl)
{
  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    返回 -1;
  返回 cfd->acl_set (acl, ACL_TYPE_ACCESS);
}

外部 "C" 整数
acl_set_file(常量 字符 *path_p, acl_type_t type, acl_t acl)
{
  如果 (type != ACL_TYPE_ACCESS && type != ACL_TYPE_DEFAULT)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  fhandler_base *fh;
  如果 (!(fh = build_fh_name (path_p, PC_SYM_FOLLOW, stat_suffixes)))
    返回 -1;
  如果 (fh->error ())
    {
      set_errno (fh->error ());
      返回 -1;
    }
  整数 ret = fh->acl_set (acl, type);
  删除 fh;
  返回 ret;
}

外部 "C" 整数
acl_delete_def_file (常量 字符 *path_p)
{
  acl_t acl = (acl_t) alloca (大小 (结构体 __acl_t));
  acl->count = acl->max_count = acl->next = 0;
  如果 (!acl)
    返回 -1;
  返回 acl_set_file(path_p, ACL_TYPE_DEFAULT, acl);
}

/* libacl extensions */

外部 "C" 整数
acl_check (acl_t acl, 整数 *last)
{

  __try
    {
      整数 ret = 0;

      如果 (acl->count != 0)
	{
	  ret = __aclcheck (acl->entry, acl->count, last, 真);
	  开关 (ret)
	    {
	    情况 GRP_ERROR:
	    情况 USER_ERROR:
	    情况 CLASS_ERROR:
	    情况 OTHER_ERROR:
	      ret = ACL_MULTI_ERROR;
	      中断;
	    默认:
	      中断;
	    }
	}
      返回 ret;
    }
  __except (EINVAL) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
acl_cmp (acl_t acl1, acl_t acl2)
{
  整数 ret = -1;

  __try
    {
      tmp_pathbuf tp;

      __acl_ext_t *acl1d = (__acl_ext_t *) tp.c_get ();
      __acl_ext_t *acl2d = (__acl_ext_t *) tp.c_get ();
      如果 (acl_copy_ext (acl1d, acl1, NT_MAX_PATH) < 0)
	__leave;
      如果 (acl_copy_ext (acl2d, acl2, NT_MAX_PATH) < 0)
	__leave;
      如果 (acl1d->count != acl2d->count)
	返回 1;
      如果 (__aclsort (acl1d->count, acl1d->entry))
	__leave;
      如果 (__aclsort (acl2d->count, acl2d->entry))
	__leave;
      循环 (整数 idx = 0; idx < acl1d->count; ++idx)
	{
	  如果 (acl1d->entry[idx].a_type != acl2d->entry[idx].a_type)
	    {
	      ret = 1;
	      __leave;
	    }
	  如果 ((acl1d->entry[idx].a_perm & ACL_PERM_MASK)
	      != (acl2d->entry[idx].a_perm & ACL_PERM_MASK))
	    {
	      ret = 1;
	      __leave;
	    }
	  如果 ((acl1d->entry[idx].a_type & (ACL_USER | ACL_GROUP))
	      && acl1d->entry[idx].a_id != acl2d->entry[idx].a_id)
	    {
	      ret = 1;
	      __leave;
	    }
	}
      ret = 0;
    }
  __except (EINVAL) {}
  __endtry
  返回 ret;
}

外部 "C" 整数
acl_entries (acl_t acl)
{
  __try
    {
      返回 acl->count - acl->deleted;
    }
  __except (EINVAL) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
acl_equiv_mode (acl_t acl, mode_t *mode_p)
{
  __try
    {
      如果 (acl->count != 3)
	{
	  set_errno (EINVAL);
	  __leave;
	}
      整数 u_idx = -1, g_idx = -1, o_idx = -1;
      循环 (整数 idx = 0; idx < 3; ++idx)
	开关 (acl->entry[idx].a_type)
	  {
	  情况 ACL_USER_OBJ:
	    u_idx = idx;
	    中断;
	  情况 ACL_GROUP_OBJ:
	    g_idx = idx;
	    中断;
	  情况 ACL_OTHER:
	    o_idx = idx;
	    中断;
	  }
      如果 (u_idx == -1 || g_idx == -1 || o_idx == -1)
	{
	  set_errno (EINVAL);
	  __leave;
	}
      如果 (mode_p)
	*mode_p = ((acl->entry[u_idx].a_perm & ACL_PERM_MASK) << 6)
		  | ((acl->entry[g_idx].a_perm & ACL_PERM_MASK) << 3)
		  | (acl->entry[o_idx].a_perm & ACL_PERM_MASK);
      返回 0;
    }
  __except (EINVAL) {}
  __endtry
  返回 -1;
}

静态 常量 字符 *acl_err_txt[] =
{
  "Multiple entries",
  "Duplicate entries",
  "Invalid entry type",
  "Missing or wrong entry"
};

外部 "C" 常量 字符 *
acl_error (整数 code)
{
  如果 (code < ACL_MULTI_ERROR || code > ACL_MISS_ERROR)
    返回 NULL;
  返回 acl_err_txt[code - ACL_MULTI_ERROR];
}

静态 整数
扩展访问控制项文件句柄 (fhandler_base *fh)
{
  整数 ret = -1;

  如果 (!fh->pc.has_acls ())
    set_errno (ENOTSUP);
  否则
    {
      ret = fh->facl (GETACLCNT, 0, NULL);
      如果 (ret >= 0)
	ret = (ret > MIN_ACL_ENTRIES) ? 1 : 0;
    }
  返回 ret;
}

外部 "C" 整数
acl_extended_fd (整数 fd)
{
  __try
    {
      cygheap_fdget cfd (fd);
      如果 (cfd < 0)
	__leave;
      返回 扩展访问控制项文件句柄 (cfd);
    }
  __except (EBADF) {}
  __endtry
  返回 -1;
}

静态 整数
扩展访问控制项文件 (path_conv &pc)
{
  整数 ret = -1;

  __try
    {
      如果 (pc.error)
	set_errno (pc.error);
      否则 如果 (!pc.exists ())
	set_errno (ENOENT);
      否则
	{
	  fhandler_base *fh;

	  如果 (!(fh = build_fh_pc (pc)))
	    __leave;
	  ret = 扩展访问控制项文件句柄 (fh);
	  删除 fh;
	}
    }
  __except (EFAULT) {}
  __endtry
  返回 ret;
}

外部 "C" 整数
acl_extended_file (常量 字符 *path_p)
{
  path_conv pc (path_p, PC_SYM_FOLLOW | PC_POSIX | PC_KEEP_HANDLE,
		stat_suffixes);
  返回 扩展访问控制项文件 (pc);
}

外部 "C" 整数
acl_extended_file_nofollow (常量 字符 *path_p)
{
  path_conv pc (path_p, PC_SYM_NOFOLLOW | PC_POSIX | PC_KEEP_HANDLE,
		stat_suffixes);
  返回 扩展访问控制项文件 (pc);
}

外部 "C" acl_t
acl_from_mode (mode_t mode)
{
  acl_t acl = acl_init (MIN_ACL_ENTRIES);
  如果 (!acl)
    返回 NULL;
  acl->count = 3;
  acl->entry[0].a_type = USER_OBJ;
  acl->entry[0].a_id = ACL_UNDEFINED_ID;
  acl->entry[0].a_perm = (mode >> 6) & ACL_PERM_MASK;
  acl->entry[1].a_type = GROUP_OBJ;
  acl->entry[1].a_id = ACL_UNDEFINED_ID;
  acl->entry[1].a_perm = (mode >> 3) & ACL_PERM_MASK;
  acl->entry[2].a_type = OTHER_OBJ;
  acl->entry[2].a_id = ACL_UNDEFINED_ID;
  acl->entry[2].a_perm = mode & ACL_PERM_MASK;
  返回 acl;
}

外部 "C" 整数
acl_get_perm (acl_permset_t permset_d, acl_perm_t perm)
{
  __try
    {
      acl_t acl;
      uint16_t idx;

      acl = __from_permset (permset_d, idx);
      如果 (acl && !(perm & ~ACL_PERM_MASK))
	返回 (~acl->entry[idx].a_perm & perm) ? 0 : 1;
      set_errno (EINVAL);
    }
  __except (EINVAL) {}
  __endtry
  返回 -1;
}

外部 "C" 字符 *
acl_to_any_text (acl_t acl, 常量 字符 *prefix, 字符 separator, 整数 options)
{
  __try
    {
      返回 __acltotext (acl->entry, acl->count, prefix, separator,
			  TEXT_IS_POSIX | options);
    }
  __except (EINVAL) {}
  __endtry
  返回 NULL;
}
