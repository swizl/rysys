/* sec/acl.cc: Solaris compatible ACL functions.

   Written by Corinna Vinschen <corinna@vinschen.de>

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <stdlib.h>
#include <ctype.h>
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "ntdll.h"
#include "tls_pbuf.h"
#include "sec_posixacl.h"

/* How does a correctly constructed new-style Windows ACL claiming to be a
   POSIX ACL look like?

   - NULL deny ACE (special bits, CLASS_OBJ).

   - USER_OBJ deny.  If the user has less permissions than the sum of CLASS_OBJ
     (or GROUP_OBJ if CLASS_OBJ doesn't exist) and OTHER_OBJ, deny the excess
     permissions so that group and other perms don't spill into the owner perms.

       USER_OBJ deny ACE   == ~USER_OBJ & (CLASS_OBJ | OTHER_OBJ)
     or
       USER_OBJ deny ACE   == ~USER_OBJ & (GROUP_OBJ | OTHER_OBJ)

   - USER deny.  If a user has more permissions than CLASS_OBJ, or if the
     user has less permissions than OTHER_OBJ, deny the excess permissions.

       USER deny ACE       == (USER & ~CLASS_OBJ) | (~USER & OTHER_OBJ)

   - USER_OBJ  allow ACE
   - USER      allow ACEs

   The POSIX permissions returned for a USER entry are the allow bits alone!

   - GROUP{_OBJ} deny.  If a group has more permissions than CLASS_OBJ,
     or less permissions than OTHER_OBJ, deny the excess permissions.

       GROUP{_OBJ} deny ACEs  == (GROUP & ~CLASS_OBJ)

   - GROUP_OBJ	allow ACE
   - GROUP	allow ACEs

   The POSIX permissions returned for a GROUP entry are the allow bits alone!

   - 2. GROUP{_OBJ} deny.  If a group has less permissions than OTHER_OBJ,
     deny the excess permissions.

       2. GROUP{_OBJ} deny ACEs  == (~GROUP & OTHER_OBJ)

   - OTHER_OBJ	allow ACE

   Rinse and repeat for default ACEs with INHERIT flags set.

   - Default NULL deny ACE (S_ISGID, CLASS_OBJ). */

						/* POSIX <-> Win32 */

/* Historically, these bits are stored in a NULL allow SID ACE.  To distinguish
   the new ACL style from the old one, we're using an access denied ACE, plus
   setting an as yet unused bit in the access mask.  The new ACEs can exist
   twice in an ACL, the "normal one" containing CLASS_OBJ and special bits
   and the one with INHERIT bit set to pass the DEF_CLASS_OBJ bits and the
   S_ISGID bit on. */
#define CYG_ACE_ISVTX		0x001		/* 0x200 <-> 0x001 */
#define CYG_ACE_ISGID		0x002		/* 0x400 <-> 0x002 */
#define CYG_ACE_ISUID		0x004		/* 0x800 <-> 0x004 */
#define CYG_ACE_ISBITS_TO_POSIX(val)	\
				(((val) & 0x007) << 9)
#define CYG_ACE_ISBITS_TO_WIN(val) \
				(((val) & (S_ISVTX | S_ISUID | S_ISGID)) >> 9)

#define CYG_ACE_MASK_X		0x008		/* 0x001 <-> 0x008 */
#define CYG_ACE_MASK_W		0x010		/* 0x002 <-> 0x010 */
#define CYG_ACE_MASK_R		0x020		/* 0x004 <-> 0x020 */
#define CYG_ACE_MASK_RWX	0x038
#define CYG_ACE_MASK_VALID	0x040		/* has mask if set */
#define CYG_ACE_MASK_TO_POSIX(val)	\
				(((val) & CYG_ACE_MASK_RWX) >> 3)
#define CYG_ACE_MASK_TO_WIN(val)	\
				((((val) & S_IRWXO) << 3) \
				 | CYG_ACE_MASK_VALID)
#define CYG_ACE_NEW_STYLE	READ_CONTROL	/* New style if set. */

/* Define own bit masks rather than using the GENERIC masks.  The latter
   also contain standard rights, which we don't need here. */
#define FILE_ALLOW_READ		(FILE_READ_DATA | FILE_READ_ATTRIBUTES | \
				 FILE_READ_EA)
#define FILE_DENY_READ		(FILE_READ_DATA | FILE_READ_EA)
#define FILE_ALLOW_WRITE	(FILE_WRITE_DATA | FILE_WRITE_ATTRIBUTES | \
				 FILE_WRITE_EA | FILE_APPEND_DATA)
#define FILE_DENY_WRITE		FILE_ALLOW_WRITE | FILE_DELETE_CHILD
#define FILE_DENY_WRITE_OWNER	(FILE_WRITE_DATA | FILE_WRITE_EA | \
				 FILE_APPEND_DATA | FILE_DELETE_CHILD)
#define FILE_ALLOW_EXEC		(FILE_EXECUTE)
#define FILE_DENY_EXEC		FILE_ALLOW_EXEC

#define STD_RIGHTS_OTHER	(STANDARD_RIGHTS_READ | SYNCHRONIZE)
#define STD_RIGHTS_OWNER	(STANDARD_RIGHTS_ALL | SYNCHRONIZE)

整数
searchace (aclent_t *aclp, 整数 nentries, 整数 type, uid_t id)
{
  整数 i;

  循环 (i = 0; i < nentries; ++i)
    如果 ((aclp[i].a_type == type
	 && (id == ACL_UNDEFINED_ID || aclp[i].a_id == id))
	|| !aclp[i].a_type)
      返回 i;
  返回 -1;
}

/* From the attributes and the POSIX ACL list, compute a new-style Cygwin
   security descriptor.  The function returns a pointer to the
   SECURITY_DESCRIPTOR in sd_ret, or NULL if the function fails.

   This function *requires* a verified and sorted acl list! */
PSECURITY_DESCRIPTOR
set_posix_access (mode_t attr, uid_t uid, gid_t gid,
		  aclent_t *aclbufp, 整数 nentries,
		  security_descriptor &sd_ret,
		  布尔类型 is_samba)
{
  SECURITY_DESCRIPTOR sd;
  cyg_ldap cldap;
  PSID owner = NULL, group = NULL;
  cygsid smb_owner, smb_group;
  NTSTATUS status;
  tmp_pathbuf tp;
  cygpsid *aclsid;
  PACL acl;
  size_t acl_len = 大小 (ACL);
  mode_t user_obj, group_obj, other_obj, deny;
  mode_t class_obj = 0;
  DWORD access;
  整数 idx, start_idx, tmp_idx;
  布尔类型 owner_eq_group = 假;
  布尔类型 dev_has_admins = 假;
  布尔类型 has_class_obj;

  /* Initialize local security descriptor. */
  RtlCreateSecurityDescriptor (&sd, SECURITY_DESCRIPTOR_REVISION);

  /* As in alloc_sd, set SE_DACL_PROTECTED to prevent the DACL from being
     modified by inheritable ACEs. */
  RtlSetControlSecurityDescriptor (&sd, SE_DACL_PROTECTED, SE_DACL_PROTECTED);

  /* Fetch owner and group and set in security descriptor.

     For Samba we check if there's an RFC2307 mapping in place, otherwise
     we're trying to create an ACL with the wrong Windows SIDs rather than
     the correct Unix SIDs.  Same happens below for mapping other USER and
     GROUP SIDs. */
  如果 (is_samba)
    {
      uint32_t smb_uid, smb_gid;

      smb_uid = cygheap->ugid_cache.reverse_get_uid (uid);
      如果 (smb_uid != ILLEGAL_UID)
	owner = smb_owner.create (22, 2, 1, smb_uid);
      smb_gid = cygheap->ugid_cache.reverse_get_gid (gid);
      如果 (smb_gid != ILLEGAL_GID)
	group = smb_group.create (22, 2, 2, smb_gid);
    }
  如果 (!owner)
    owner = sidfromuid (uid, &cldap);
  如果 (!group)
    group = sidfromgid (gid, &cldap);
  如果 (!owner || !group)
    {
      set_errno (EINVAL);
      返回 NULL;
    }
  status = RtlSetOwnerSecurityDescriptor (&sd, owner, FALSE);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      返回 NULL;
    }
  status = RtlSetGroupSecurityDescriptor (&sd, group, FALSE);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      返回 NULL;
    }
  owner_eq_group = RtlEqualSid (owner, group);
  如果 (S_ISCHR (attr))
    dev_has_admins = well_known_admins_sid == owner
		     || well_known_admins_sid == group;

  /* No POSIX ACL?  Use attr to generate one from scratch. */
  如果 (!aclbufp)
    {
      aclbufp = (aclent_t *) tp.c_get ();
      aclbufp[0].a_type = USER_OBJ;
      aclbufp[0].a_id = ACL_UNDEFINED_ID;
      aclbufp[0].a_perm = (attr >> 6) & S_IRWXO;
      aclbufp[1].a_type = GROUP_OBJ;
      aclbufp[1].a_id = ACL_UNDEFINED_ID;
      aclbufp[1].a_perm = (attr >> 3) & S_IRWXO;
      aclbufp[2].a_type = OTHER_OBJ;
      aclbufp[2].a_id = ACL_UNDEFINED_ID;
      aclbufp[2].a_perm = attr & S_IRWXO;
      nentries = MIN_ACL_ENTRIES;
      如果 (S_ISDIR (attr))
	{
	  aclbufp[3].a_type = DEF_USER_OBJ;
	  aclbufp[3].a_id = ACL_UNDEFINED_ID;
	  aclbufp[3].a_perm = (attr >> 6) & S_IRWXO;
	  aclbufp[4].a_type = DEF_GROUP_OBJ;
	  aclbufp[4].a_id = ACL_UNDEFINED_ID;
	  aclbufp[4].a_perm = (attr >> 3) & S_IRWXO;
	  aclbufp[5].a_type = DEF_OTHER_OBJ;
	  aclbufp[5].a_id = ACL_UNDEFINED_ID;
	  aclbufp[5].a_perm = attr & S_IRWXO;
	  nentries += MIN_ACL_ENTRIES;
	}
    }

  /* Collect SIDs of all entries in aclbufp. */
  aclsid = (cygpsid *) tp.w_get ();
  循环 (idx = 0; idx < nentries; ++idx)
    开关 (aclbufp[idx].a_type)
      {
      情况 USER_OBJ:
	aclsid[idx] = owner;
	中断;
      情况 DEF_USER_OBJ:
	aclsid[idx] = well_known_creator_owner_sid;
	中断;
      情况 USER:
      情况 DEF_USER:
	aclsid[idx] = NO_SID;
	如果 (is_samba)
	  {
	    uint32_t smb_uid;
	    cygsid *smb_sid;

	    smb_uid = cygheap->ugid_cache.reverse_get_uid (aclbufp[idx].a_id);
	    如果 (smb_uid != ILLEGAL_UID)
	      {
		smb_sid = (cygsid *) alloca (大小 (cygsid));
		aclsid[idx] = smb_sid->create (22, 2, 1, smb_uid);
	      }
	  }
	如果 (!aclsid[idx])
	  {
	    结构体 passwd *pw = internal_getpwuid (aclbufp[idx].a_id, &cldap);
	    如果 (pw)
	      {
		/* Don't allow to pass special accounts as USER, only as
		   USER_OBJ, GROUP_OBJ, or GROUP */
#define BUILTIN	"U-BUILTIN\\"
#define NT_AUTH "U-NT AUTHORITY\\"
#define NT_SVC  "U-NT SERVICE\\"
		如果 (strncmp (pw->pw_gecos, BUILTIN, strlen (BUILTIN)) != 0
		    && strncmp (pw->pw_gecos, NT_AUTH, strlen (NT_AUTH)) != 0
		    && strncmp (pw->pw_gecos, NT_SVC, strlen (NT_SVC)) != 0)
		  aclsid[idx] = (PSID) ((pg_pwd *) pw)->sid;
	      }
	  }
	中断;
      情况 GROUP_OBJ:
	aclsid[idx] = group;
	中断;
      情况 DEF_GROUP_OBJ:
	aclsid[idx] = !(attr & S_ISGID) ? (PSID) well_known_creator_group_sid
					: group;
	中断;
      情况 GROUP:
      情况 DEF_GROUP:
	aclsid[idx] = NO_SID;
	如果 (is_samba)
	  {
	    uint32_t smb_gid;
	    cygsid *smb_sid;

	    smb_gid = cygheap->ugid_cache.reverse_get_gid (aclbufp[idx].a_id);
	    如果 (smb_gid != ILLEGAL_GID)
	      {
		smb_sid = (cygsid *) alloca (大小 (cygsid));
		aclsid[idx] = smb_sid->create (22, 2, 2, smb_gid);
	      }
	  }
	如果 (!aclsid[idx])
	  aclsid[idx] = sidfromgid (aclbufp[idx].a_id, &cldap);
	中断;
      情况 CLASS_OBJ:
      情况 DEF_CLASS_OBJ:
	aclsid[idx] = well_known_null_sid;
	中断;
      情况 OTHER_OBJ:
      情况 DEF_OTHER_OBJ:
	aclsid[idx] = well_known_world_sid;
	中断;
      }

  /* Initialize ACL. */
  acl = (PACL) tp.w_get ();
  RtlCreateAcl (acl, ACL_MAXIMUM_SIZE, ACL_REVISION);

  /* This loop has two runs, the first handling the actual permission,
     the second handling the default permissions. */
  idx = 0;
  循环 (整数 def = 0; def <= ACL_DEFAULT; def += ACL_DEFAULT)
    {
      DWORD inherit = def ? SUB_CONTAINERS_AND_OBJECTS_INHERIT | INHERIT_ONLY
			  : NO_INHERITANCE;

      /* No default ACEs on files. */
      如果 (def && !S_ISDIR (attr))
	{
	  /* Trying to set default ACEs on a non-directory is an error.
	     The underlying functions on Linux return EACCES. */
	  如果 (idx < nentries && aclbufp[idx].a_type & ACL_DEFAULT)
	    {
	      set_errno (EACCES);
	      返回 NULL;
	    }
	  中断;
	}

      /* To check if the NULL SID deny ACE is required we need user_obj.  */
      tmp_idx = searchace (aclbufp, nentries, def | USER_OBJ);
      /* No default entries present? */
      如果 (tmp_idx < 0)
	中断;
      user_obj = aclbufp[tmp_idx].a_perm;
      /* To compute deny access masks, we need group_obj, other_obj and... */
      tmp_idx = searchace (aclbufp, nentries, def | GROUP_OBJ);
      group_obj = aclbufp[tmp_idx].a_perm;
      tmp_idx = searchace (aclbufp, nentries, def | OTHER_OBJ);
      other_obj = aclbufp[tmp_idx].a_perm;

      /* ... class_obj.  Create NULL deny ACE.  Only the S_ISGID attribute gets
	 inherited.  For directories check if we are also going to generate
	 default entries.  If not we have a problem.  We can't generate only a
	 single, inheritable NULL SID ACE because that leads to (fixable, TODO)
	 access problems when trying to create the matching child permissions.
	 Therefore we remove the S_ISGID bit on the directory because having it
	 set would be misleading. */
      如果 (!def && S_ISDIR (attr) && (attr & S_ISGID))
	{
	  /* Check for a required entry per POSIX. */
	  tmp_idx = searchace (aclbufp, nentries, DEF_USER_OBJ);
	  如果 (tmp_idx < 0)
	    attr &= ~S_ISGID;
	}
      access = CYG_ACE_ISBITS_TO_WIN (def ? attr & S_ISGID : attr)
	       | CYG_ACE_NEW_STYLE;
      tmp_idx = searchace (aclbufp, nentries, def | CLASS_OBJ);
      如果 (tmp_idx >= 0)
	{
	  has_class_obj = 真;
	  class_obj = aclbufp[tmp_idx].a_perm;
	  access |= CYG_ACE_MASK_TO_WIN (class_obj);
	}
      否则
	{
	  /* Setting class_obj to group_obj allows to write below code without
	     additional checks for existence of a CLASS_OBJ. */
	  has_class_obj = 假;
	  class_obj = group_obj;
	}
      /* Note that Windows filters the ACE Mask value so it only reflects
	 the bit values supported by the object type.  The result is that
	 we can't set a CLASS_OBJ value for ptys.  The get_posix_access
	 function has to workaround that.

	 We also don't write the NULL SID ACE in case we have a simple POSIX
	 permission ACL with the user perms >= group perms >= other perms and
	 no special bits set.  In all other cases we either need the NULL SID
	 ACE or we write it to avoid calls to AuthZ from get_posix_access. */
      如果 (!S_ISCHR (attr)
	  && (has_class_obj
	      || access != CYG_ACE_NEW_STYLE
	      || ((user_obj | group_obj | other_obj) != user_obj
		  || (group_obj | other_obj) != group_obj))
	  && !add_access_denied_ace (acl, access, well_known_null_sid, acl_len,
				     inherit))
	返回 NULL;

      /* Do we potentially chmod a file with owner SID == group SID?  If so,
	 make sure the owner perms are always >= group perms. */
      如果 (!def && owner_eq_group)
	  aclbufp[0].a_perm |= group_obj & class_obj;

      /* This loop has two runs, the first w/ check_types == (USER_OBJ | USER),
	 the second w/ check_types == (GROUP_OBJ | GROUP).  Each run creates
	 first the deny, then the allow ACEs for the current types. */
      循环 (整数 check_types = USER_OBJ | USER;
	   check_types < CLASS_OBJ;
	   check_types <<= 2)
	{
	  /* Create deny ACEs for users, then 1st run for groups.  For groups,
	     only take CLASS_OBJ permissions into account.  Class permissions
	     are handled in the 2nd deny loop below. */
	  循环 (start_idx = idx;
	       idx < nentries && aclbufp[idx].a_type & check_types;
	       ++idx)
	    {
	      /* Avoid creating DENY ACEs for the second occurrence of
		 accounts which show up twice, as USER_OBJ and USER, or
		 GROUP_OBJ and GROUP. */
	      如果 ((aclbufp[idx].a_type & USER && aclsid[idx] == owner)
		  || (aclbufp[idx].a_type & GROUP && aclsid[idx] == group))
		继续;
	      /* For the rules how to construct the deny access mask, see the
		 comment right at the start of this file. */
	      如果 (aclbufp[idx].a_type & USER_OBJ)
		deny = ~aclbufp[idx].a_perm & (class_obj | other_obj);
	      否则 如果 (aclbufp[idx].a_type & USER)
		deny = (aclbufp[idx].a_perm & ~class_obj)
		       | (~aclbufp[idx].a_perm & other_obj);
	      /* Accommodate Windows: Only generate deny masks for SYSTEM
		 and the Administrators group in terms of the execute bit,
		 if they are not the primary group. */
	      否则 如果 (aclbufp[idx].a_type & GROUP
		       && (aclsid[idx] == well_known_system_sid
			   || aclsid[idx] == well_known_admins_sid))
		deny = aclbufp[idx].a_perm & ~(class_obj | S_IROTH | S_IWOTH);
	      否则
		deny = (aclbufp[idx].a_perm & ~class_obj);
	      如果 (!deny)
		继续;
	      access = 0;
	      如果 (deny & S_IROTH)
		access |= FILE_DENY_READ;
	      如果 (deny & S_IWOTH)
		access |= (aclbufp[idx].a_type & USER_OBJ)
			  ? FILE_DENY_WRITE_OWNER : FILE_DENY_WRITE;
	      如果 (deny & S_IXOTH)
		access |= FILE_DENY_EXEC;
	      如果 (!add_access_denied_ace (acl, access, aclsid[idx], acl_len,
					  inherit))
		返回 NULL;
	    }
	  /* Create allow ACEs for users, then groups. */
	  循环 (idx = start_idx;
	       idx < nentries && aclbufp[idx].a_type & check_types;
	       ++idx)
	    {
	      /* Don't set FILE_READ/WRITE_ATTRIBUTES unconditionally on Samba,
		 otherwise it enforces read permissions. */
	      access = STD_RIGHTS_OTHER | (is_samba ? 0 : FILE_READ_ATTRIBUTES);
	      如果 (aclbufp[idx].a_type & USER_OBJ)
		{
		  access |= STD_RIGHTS_OWNER;
		  如果 (!is_samba)
		    access |= FILE_WRITE_ATTRIBUTES;
		  /* Set FILE_DELETE_CHILD on files with "rwx" perms for the
		     owner so that the owner gets "full control" (Duh). */
		  如果 (aclbufp[idx].a_perm == S_IRWXO)
		    access |= FILE_DELETE_CHILD;
		}
	      如果 (aclbufp[idx].a_perm & S_IROTH)
		access |= FILE_ALLOW_READ;
	      如果 (aclbufp[idx].a_perm & S_IWOTH)
		access |= FILE_ALLOW_WRITE;
	      如果 (aclbufp[idx].a_perm & S_IXOTH)
		access |= FILE_ALLOW_EXEC;
	      /* Handle S_ISVTX. */
	      如果 (S_ISDIR (attr)
		  && (aclbufp[idx].a_perm & (S_IWOTH | S_IXOTH))
		     == (S_IWOTH | S_IXOTH)
		  && (!(attr & S_ISVTX) || aclbufp[idx].a_type & USER_OBJ))
		access |= FILE_DELETE_CHILD;
	      /* For ptys, make sure the Administrators group has WRITE_DAC
		 and WRITE_OWNER perms. */
	      如果 (dev_has_admins && aclsid[idx] == well_known_admins_sid)
		access |= STD_RIGHTS_OWNER;
	      如果 (!add_access_allowed_ace (acl, access, aclsid[idx], acl_len,
					   inherit))
		返回 NULL;
	    }
	  /* 2nd deny loop: Create deny ACEs for groups when they have less
	     permissions than OTHER_OBJ. */
	  如果 (check_types == (GROUP_OBJ | GROUP))
	    循环 (idx = start_idx;
		 idx < nentries && aclbufp[idx].a_type & check_types;
		 ++idx)
	      {
		如果 (aclbufp[idx].a_type & GROUP && aclsid[idx] == group)
		  继续;
		/* Only generate deny masks for SYSTEM and the Administrators
		   group if they are the primary group. */
		如果 (aclbufp[idx].a_type & GROUP
		    && (aclsid[idx] == well_known_system_sid
			|| aclsid[idx] == well_known_admins_sid))
		  deny = 0;
		否则
		  deny = (~aclbufp[idx].a_perm & other_obj);
		如果 (!deny)
		  继续;
		access = 0;
		如果 (deny & S_IROTH)
		  access |= FILE_DENY_READ;
		如果 (deny & S_IWOTH)
		  access |= FILE_DENY_WRITE;
		如果 (deny & S_IXOTH)
		  access |= FILE_DENY_EXEC;
		如果 (!add_access_denied_ace (acl, access, aclsid[idx], acl_len,
					    inherit))
		  返回 NULL;
	      }
	}
      /* For ptys if the admins group isn't in the ACL, add an ACE to make
	 sure the admins group has WRITE_DAC and WRITE_OWNER perms. */
      如果 (S_ISCHR (attr) && !dev_has_admins
	  && !add_access_allowed_ace (acl,
				      STD_RIGHTS_OWNER | FILE_ALLOW_READ
				      | FILE_ALLOW_WRITE,
				      well_known_admins_sid, acl_len,
				      NO_INHERITANCE))
	返回 NULL;
      /* Create allow ACE for other.  It's preceeded by class_obj if it exists.
	 If so, skip it. */
      如果 (aclbufp[idx].a_type & CLASS_OBJ)
	++idx;
      access = STD_RIGHTS_OTHER | (is_samba ? 0 : FILE_READ_ATTRIBUTES);
      如果 (aclbufp[idx].a_perm & S_IROTH)
	access |= FILE_ALLOW_READ;
      如果 (aclbufp[idx].a_perm & S_IWOTH)
	access |= FILE_ALLOW_WRITE;
      如果 (aclbufp[idx].a_perm & S_IXOTH)
	access |= FILE_ALLOW_EXEC;
      /* Handle S_ISVTX. */
      如果 (S_ISDIR (attr)
	  && (aclbufp[idx].a_perm & (S_IWOTH | S_IXOTH)) == (S_IWOTH | S_IXOTH)
	  && !(attr & S_ISVTX))
	access |= FILE_DELETE_CHILD;
      如果 (!add_access_allowed_ace (acl, access, aclsid[idx++], acl_len,
				   inherit))
	返回 NULL;
    }

  /* Set AclSize to computed value. */
  acl->AclSize = acl_len;
  debug_printf ("ACL-Size: %u", acl_len);
  /* Create DACL for local security descriptor. */
  status = RtlSetDaclSecurityDescriptor (&sd, TRUE, acl, FALSE);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      返回 NULL;
    }
  /* Make self relative security descriptor in sd_ret. */
  DWORD sd_size = 0;
  RtlAbsoluteToSelfRelativeSD (&sd, sd_ret, &sd_size);
  如果 (sd_size <= 0)
    {
      __seterrno ();
      返回 NULL;
    }
  如果 (!sd_ret.realloc (sd_size))
    {
      set_errno (ENOMEM);
      返回 NULL;
    }
  status = RtlAbsoluteToSelfRelativeSD (&sd, sd_ret, &sd_size);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      返回 NULL;
    }
  debug_printf ("Created SD-Size: %u", sd_ret.size ());
  返回 sd_ret;
}

/* This function *requires* a verified and sorted acl list! */
整数
setacl (HANDLE handle, path_conv &pc, 整数 nentries, aclent_t *aclbufp,
	布尔类型 &writable)
{
  security_descriptor sd, sd_ret;
  mode_t attr = pc.isdir () ? S_IFDIR : 0;
  uid_t uid;
  gid_t gid;

  如果 (get_file_sd (handle, pc, sd, 假))
    返回 -1;
  如果 (get_posix_access (sd, attr, &uid, &gid, NULL, 0) < 0)
    返回 -1;
  如果 (!set_posix_access (attr, uid, gid, aclbufp, nentries,
			 sd_ret, pc.fs_is_samba ()))
    返回 -1;
  /* FIXME?  Caller needs to know if any write perms are set to allow removing
     the DOS R/O bit. */
  writable = 真;
  返回 set_file_sd (handle, pc, sd_ret, 假);
}

/* Temporary access denied bits used by getace and get_posix_access during
   Windows ACL processing.  These bits get removed before the created POSIX
   ACL gets published. */
#define DENY_R 040000
#define DENY_W 020000
#define DENY_X 010000
#define DENY_RWX (DENY_R | DENY_W | DENY_X)
/* Temporary bit to indicate that an incoming Windows ACE is valid for
   the object as well (so it's not an INHERIT_ONLY ACE).  Used by
   get_posix_access to create useful default perms. */
#define FULL_ACE 0100000

/* New style ACL means, just read the bits and store them away.  Don't
   create masked values on your own. */
静态 空
取访问控制项 (aclent_t &acl, 整数 type, 整数 id, DWORD win_ace_mask,
	DWORD win_ace_type, 布尔类型 new_style)
{
  acl.a_type = type;
  acl.a_id = id;

  如果 ((win_ace_mask & FILE_READ_BITS)
      && (new_style || !(acl.a_perm & (S_IROTH | DENY_R))))
    {
      如果 (win_ace_type == ACCESS_ALLOWED_ACE_TYPE)
	acl.a_perm |= S_IROTH;
      否则 如果 (win_ace_type == ACCESS_DENIED_ACE_TYPE)
	acl.a_perm |= DENY_R;
    }

  如果 ((win_ace_mask & FILE_WRITE_BITS)
      && (new_style || !(acl.a_perm & (S_IWOTH | DENY_W))))
    {
      如果 (win_ace_type == ACCESS_ALLOWED_ACE_TYPE)
	acl.a_perm |= S_IWOTH;
      否则 如果 (win_ace_type == ACCESS_DENIED_ACE_TYPE)
	acl.a_perm |= DENY_W;
    }

  如果 ((win_ace_mask & FILE_EXEC_BITS)
      && (new_style || !(acl.a_perm & (S_IXOTH | DENY_X))))
    {
      如果 (win_ace_type == ACCESS_ALLOWED_ACE_TYPE)
	acl.a_perm |= S_IXOTH;
      否则 如果 (win_ace_type == ACCESS_DENIED_ACE_TYPE)
	acl.a_perm |= DENY_X;
    }
}

/* From the SECURITY_DESCRIPTOR given in psd, compute user, owner, posix
   attributes, as well as the POSIX acl.  The function returns the number
   of entries returned in aclbufp, or -1 in case of error.

   When called from chmod, it also returns the fact if the ACL is a "standard"
   ACL.  A "standard" ACL is an ACL which only consists of ACEs for owner,
   group, other, as well as (this is Windows) the Administrators group and
   SYSTEM.  See fhandler_disk_file::fchmod for how this is used to fake
   stock POSIX perms even if Administrators and SYSTEM is in the ACE. */
整数
get_posix_access (PSECURITY_DESCRIPTOR psd,
		  mode_t &attr_ret, uid_t *uid_ret, gid_t *gid_ret,
		  aclent_t *aclbufp, 整数 nentries, 布尔类型 *std_acl)
{
  tmp_pathbuf tp;
  NTSTATUS status;
  BOOLEAN dummy, acl_exists;
  SECURITY_DESCRIPTOR_CONTROL ctrl;
  ULONG rev;
  PACL acl;
  PACCESS_ALLOWED_ACE ace;
  cygpsid owner_sid, group_sid;
  cyg_ldap cldap;
  uid_t uid;
  gid_t gid;
  mode_t attr = 0;
  aclent_t *lacl = NULL;
  cygpsid ace_sid, *aclsid;
  整数 pos = 0, type, idx;
  id_t id;

  布尔类型 owner_eq_group;
  布尔类型 just_created = 假;
  布尔类型 standard_ACEs_only = 真;
  布尔类型 new_style = 假;
  布尔类型 saw_user_obj = 假;
  布尔类型 saw_group_obj = 假;
  布尔类型 saw_other_obj = 假;
  布尔类型 saw_def_user_obj = 假;
  布尔类型 saw_def_group_obj = 假;
  布尔类型 has_class_perm = 假;
  布尔类型 has_def_class_perm = 假;

  mode_t class_perm = 0;
  mode_t def_class_perm = 0;
  整数 types_def = 0;
  整数 def_pgrp_pos = -1;

  如果 (aclbufp && nentries < MIN_ACL_ENTRIES)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  /* If reading the security descriptor failed, treat the object as
     unreadable. */
  如果 (!psd)
    {
      attr_ret &= S_IFMT;
      如果 (uid_ret)
        *uid_ret = ACL_UNDEFINED_ID;
      如果 (gid_ret)
        *gid_ret = ACL_UNDEFINED_ID;
      如果 (aclbufp)
	{
	  aclbufp[0].a_type = USER_OBJ;
	  aclbufp[0].a_id = ACL_UNDEFINED_ID;
	  aclbufp[0].a_perm = 0;
	  aclbufp[1].a_type = GROUP_OBJ;
	  aclbufp[1].a_id = ACL_UNDEFINED_ID;
	  aclbufp[1].a_perm = 0;
	  aclbufp[2].a_type = OTHER_OBJ;
	  aclbufp[2].a_id = ACL_UNDEFINED_ID;
	  aclbufp[2].a_perm = 0;
	  返回 MIN_ACL_ENTRIES;
	}
      返回 0;
    }
  /* Fetch owner, group, and ACL from security descriptor. */
  status = RtlGetOwnerSecurityDescriptor (psd, (PSID *) &owner_sid, &dummy);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      返回 -1;
    }
  status = RtlGetGroupSecurityDescriptor (psd, (PSID *) &group_sid, &dummy);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      返回 -1;
    }
  status = RtlGetDaclSecurityDescriptor (psd, &acl_exists, &acl, &dummy);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      返回 -1;
    }
  /* Set uidret, gidret, and initalize attributes. */
  uid = owner_sid.get_uid (&cldap);
  gid = group_sid.get_gid (&cldap);
  attr = attr_ret & S_IFMT;
  just_created = attr_ret & S_JUSTCREATED;
  /* Remember the fact that owner and group are the same account. */
  owner_eq_group = owner_sid == group_sid;

  /* Create and initialize local aclent_t array. */
  lacl = (aclent_t *) tp.c_get ();
  memset (lacl, 0, MAX_ACL_ENTRIES * 大小 (aclent_t *));
  lacl[0].a_type = USER_OBJ;
  lacl[0].a_id = uid;
  lacl[1].a_type = GROUP_OBJ;
  lacl[1].a_id = gid;
  lacl[2].a_type = OTHER_OBJ;
  lacl[2].a_id = ACL_UNDEFINED_ID;
  /* Create array to collect SIDs of all entries in lacl. */
  aclsid = (cygpsid *) tp.w_get ();
  aclsid[0] = owner_sid;
  aclsid[1] = group_sid;
  aclsid[2] = well_known_world_sid;

  /* No ACEs?  Everybody has full access. */
  如果 (!acl_exists || !acl || acl->AceCount == 0)
    {
      循环 (pos = 0; pos < MIN_ACL_ENTRIES; ++pos)
	lacl[pos].a_perm = S_IROTH | S_IWOTH | S_IXOTH;
      跳转 out;
    }

  /* Files and dirs are created with a NULL descriptor, so inheritence
     rules kick in.  If no inheritable entries exist in the parent object,
     Windows will create entries according to the user token's default DACL.
     These entries are not desired and we ignore them at creation time.
     We're just checking the SE_DACL_AUTO_INHERITED flag here, since that's
     what we set in get_file_sd.  Read the longish comment there before
     changing this test! */
  如果 (just_created
      && NT_SUCCESS (RtlGetControlSecurityDescriptor (psd, &ctrl, &rev))
      && !(ctrl & SE_DACL_AUTO_INHERITED))
    ;
  否则 循环 (idx = 0; idx < acl->AceCount; ++idx)
    {
      如果 (!NT_SUCCESS (RtlGetAce (acl, idx, (PVOID *) &ace)))
	继续;

      ace_sid = (PSID) &ace->SidStart;

      如果 (ace_sid == well_known_null_sid)
	{
	  /* Fetch special bits. */
	  attr |= CYG_ACE_ISBITS_TO_POSIX (ace->Mask);
	  如果 (ace->Header.AceType == ACCESS_DENIED_ACE_TYPE
	      && ace->Mask & CYG_ACE_NEW_STYLE)
	    {
	      /* New-style ACL.  Note the fact that a mask value is present
		 since that changes how getace fetches the information.  That's
		 fine, because the NULL deny ACE is supposed to precede all
		 USER, GROUP and GROUP_OBJ entries.  Any ACL not created that
		 way has been rearranged by the Windows functionality to create
		 the brain-dead "canonical" ACL order and is broken anyway. */
	      new_style = 真;
	      attr |= CYG_ACE_ISBITS_TO_POSIX (ace->Mask);
	      如果 (ace->Mask & CYG_ACE_MASK_VALID)
		{
		  如果 (!(ace->Header.AceFlags & INHERIT_ONLY))
		    {
		      如果 ((pos = searchace (lacl, MAX_ACL_ENTRIES, CLASS_OBJ))
			  >= 0)
			{
			  lacl[pos].a_type = CLASS_OBJ;
			  lacl[pos].a_id = ACL_UNDEFINED_ID;
			  lacl[pos].a_perm = CYG_ACE_MASK_TO_POSIX (ace->Mask);
			  aclsid[pos] = well_known_null_sid;
			  has_class_perm = 真;
			  class_perm = lacl[pos].a_perm;
			}
		    }
		  如果 (S_ISDIR (attr)
		      && (ace->Header.AceFlags & SUB_CONTAINERS_AND_OBJECTS_INHERIT) != 0)
		    {
		      如果 ((pos = searchace (lacl, MAX_ACL_ENTRIES,
					    DEF_CLASS_OBJ)) >= 0)
			{
			  lacl[pos].a_type = DEF_CLASS_OBJ;
			  lacl[pos].a_id = ACL_UNDEFINED_ID;
			  lacl[pos].a_perm = CYG_ACE_MASK_TO_POSIX (ace->Mask);
			  aclsid[pos] = well_known_null_sid;
			  has_def_class_perm = 真;
			  def_class_perm = lacl[pos].a_perm;
			}
		    }
		}
	    }
	  继续;
	}
      如果 (ace_sid == owner_sid)
	{
	  type = USER_OBJ;
	  id = uid;
	}
      否则 如果 (ace_sid == group_sid)
	{
	  type = GROUP_OBJ;
	  id = gid;
	}
      否则 如果 (ace_sid == well_known_world_sid)
	{
	  type = OTHER_OBJ;
	  id = ACL_UNDEFINED_ID;
	  如果 (ace->Header.AceType == ACCESS_ALLOWED_ACE_TYPE
	      && !(ace->Header.AceFlags & INHERIT_ONLY))
	    saw_other_obj = 真;
	}
      否则 如果 (ace_sid == well_known_creator_owner_sid)
	{
	  type = DEF_USER_OBJ;
	  id = ACL_UNDEFINED_ID;
	  saw_def_user_obj = 真;
	}
      否则 如果 (ace_sid == well_known_creator_group_sid)
	{
	  type = DEF_GROUP_OBJ;
	  id = ACL_UNDEFINED_ID;
	  saw_def_group_obj = 真;
	}
      否则
	{
	  id = ace_sid.get_id (TRUE, &type, &cldap);
	  如果 (!type)
	    继续;
	}
      /* If the SGID attribute is set on a just created file or dir, the
         first group in the ACL is the desired primary group of the new
	 object.  Alternatively, the first repetition of the owner SID is
	 the desired primary group, and we mark the object as owner_eq_group
	 object. */
      如果 (just_created && attr & S_ISGID && !saw_group_obj
	  && (type == GROUP || (type == USER_OBJ && saw_user_obj)))
	{
	  type = GROUP_OBJ;
	  lacl[1].a_id = gid = id;
	  如果 (type == USER_OBJ)
	    owner_eq_group = 真;
	}
      布尔类型 default_only_ace = 真;
      如果 (!(ace->Header.AceFlags & INHERIT_ONLY || type & ACL_DEFAULT))
	{
	  default_only_ace = 假;
	  如果 (type == USER_OBJ)
	    {
	      /* If we get a second entry for the owner SID, it's either a
		 GROUP_OBJ entry for the same SID, if owner SID == group SID,
		 or it's an additional USER entry.  The latter can happen
		 when chown'ing a file. */
	      如果 (saw_user_obj)
		{
		  如果 (owner_eq_group && !saw_group_obj)
		    {
		      type = GROUP_OBJ;
		      /* Gid and uid are not necessarily the same even if the
			 SID is the same: /etc/group is in use and the user got
			 added to /etc/group using another gid than the uid.
			 This is a border case but it happened and resetting id
			 to gid is not much of a burden. */
		      id = gid;
		      如果 (ace->Header.AceType == ACCESS_ALLOWED_ACE_TYPE)
			saw_group_obj = 真;
		    }
		  否则
		    type = USER;
		}
	      否则 如果 (ace->Header.AceType == ACCESS_ALLOWED_ACE_TYPE)
		saw_user_obj = 真;
	    }
	  否则 如果 (type == GROUP_OBJ)
	    {
	      /* Same for the primary group. */
	      如果 (ace->Header.AceType == ACCESS_ALLOWED_ACE_TYPE)
		{
		  如果 (saw_group_obj)
		    type = GROUP;
		  saw_group_obj = 真;
		}
	    }
	  如果 ((pos = searchace (lacl, MAX_ACL_ENTRIES, type, id)) >= 0)
	    {
	      取访问控制项 (lacl[pos], type, id, ace->Mask, ace->Header.AceType,
		      new_style && type & (USER | GROUP_OBJ | GROUP));
	      aclsid[pos] = ace_sid;
	      如果 (!new_style)
		{
		  /* Fix up CLASS_OBJ value. */
		  如果 (type & (USER | GROUP))
		    {
		      has_class_perm = 真;
		      /* Accommodate Windows: Never add SYSTEM and Admins to
			 CLASS_OBJ.  Unless (implicitly) if they are the
			 GROUP_OBJ entry. */
		      如果 (ace_sid != well_known_system_sid
			  && ace_sid != well_known_admins_sid)
			{
			  class_perm |= lacl[pos].a_perm;
			  standard_ACEs_only = 假;
			}
		    }
		}
	      /* For a newly created file, we'd like to know if we're running
		 with a standard ACL, one only consisting of POSIX perms, plus
		 SYSTEM and Admins as maximum non-POSIX perms entries.  If it's
		 a standard ACL, we apply umask.  That's not entirely correct,
		 but it's probably the best we can do.  Chmod also wants to
		 know this.  See there for the details. */
	      否则 如果 (type & (USER | GROUP)
		       && standard_ACEs_only
		       && ace_sid != well_known_system_sid
		       && ace_sid != well_known_admins_sid)
		standard_ACEs_only = 假;
	    }
	}
      如果 (S_ISDIR (attr)
	  && (ace->Header.AceFlags & SUB_CONTAINERS_AND_OBJECTS_INHERIT) != 0)
	{
	  如果 (type == USER_OBJ)
	    {
	      /* As above: If we get a second entry for the owner SID, it's
		 a GROUP_OBJ entry for the same SID if owner SID == group SID,
		 but this time only if the S_ISGID bit is set. Otherwise it's
		 an additional USER entry. */
	      如果 (saw_def_user_obj)
		{
		  如果 (owner_eq_group && !saw_def_group_obj && attr & S_ISGID)
		    {
		      /* Needs post-processing in the following GROUP_OBJ block.
		         Set id to ACL_UNDEFINED_ID to play it safe. */
		      type = GROUP_OBJ;
		      id = ACL_UNDEFINED_ID;
		    }
		  否则
		    type = USER;
		}
	      否则 如果 (ace->Header.AceType == ACCESS_ALLOWED_ACE_TYPE)
		saw_def_user_obj = 真;
	    }
	  如果 (type == GROUP_OBJ)
	    {
	      /* If the SGID bit is set, the inheritable entry for the
		 primary group is, in fact, the DEF_GROUP_OBJ entry,
		 so don't change the type to GROUP in this case. */
	      如果 (!new_style || saw_def_group_obj || !(attr & S_ISGID))
		type = GROUP;
	      否则 如果 (ace->Header.AceType == ACCESS_ALLOWED_ACE_TYPE)
		saw_def_group_obj = 真;
	    }
	  type |= ACL_DEFAULT;
	  types_def |= type;
	  如果 ((pos = searchace (lacl, MAX_ACL_ENTRIES, type, id)) >= 0)
	    {
	      取访问控制项 (lacl[pos], type, id, ace->Mask, ace->Header.AceType,
		      new_style && type & (USER | GROUP_OBJ | GROUP));
	      aclsid[pos] = ace_sid;
	      如果 (!new_style)
		{
		  /* Add flag that we're generating object and default ACL
		     entry from the same Windows ACE and so permissions are
		     supposed to be the same. */
		  如果 (!default_only_ace
		      && type & (USER_OBJ | USER | GROUP_OBJ | GROUP))
		    lacl[pos].a_perm |= FULL_ACE;
		  /* Fix up DEF_CLASS_OBJ value. */
		  如果 (type & (USER | GROUP))
		    {
		      has_def_class_perm = 真;
		      def_class_perm |= lacl[pos].a_perm;
		    }
		  /* And note the position of the DEF_GROUP_OBJ entry. */
		  如果 (type == DEF_GROUP_OBJ)
		    def_pgrp_pos = pos;
		}
	    }
	}
    }

  /* For old-style or non-Cygwin ACLs, check for merging permissions. */
  如果 (!new_style)
    {
      /* Make sure `pos' contains the number of used entries in lacl. */
      如果 ((pos = searchace (lacl, MAX_ACL_ENTRIES, 0)) < 0)
	pos = MAX_ACL_ENTRIES;
      /* First loop handles object permissions */
      循环 (idx = 0; idx < pos; ++idx)
	{
	  mode_t perm;

	  如果 (lacl[idx].a_type & (USER_OBJ | USER)
	      && !(lacl[idx].a_type & ACL_DEFAULT))
	    {

	      /* Don't merge if the user already has all permissions, or... */
	      如果 (lacl[idx].a_perm == S_IRWXO)
		继续;
	      /* ...the sum of perms is less than or equal the user's perms. */
	      perm = lacl[idx].a_perm
		     | (has_class_perm ? class_perm : lacl[1].a_perm)
		     | lacl[2].a_perm;
	      如果 (perm == lacl[idx].a_perm)
		继续;
	      /* Otherwise, if we utilize the Windows user DB, use Authz to
		 make sure all user permissions are correctly reflecting the
		 Windows permissions. */
	      如果 (cygheap->pg.nss_pwd_db ()
		  && authz_get_user_attribute (&perm, psd, aclsid[idx]))
		lacl[idx].a_perm = perm;
	      /* Otherwise we only check the current user.  If the user entry
		 has a deny ACE, don't check. */
	      否则 如果 (lacl[idx].a_id == myself->uid
		       && !(lacl[idx].a_perm & DENY_RWX))
		{
		  /* Sum up all permissions of groups the user is member of,
		     plus everyone perms, and merge them to user perms.  */
		  BOOL ret;

		  perm = lacl[2].a_perm & S_IRWXO;
		  循环 (整数 gidx = 1; gidx < pos; ++gidx)
		    如果 (lacl[gidx].a_type & (GROUP_OBJ | GROUP)
			&& CheckTokenMembership (cygheap->user.issetuid ()
						 ? cygheap->user.imp_token ()
						 : NULL, aclsid[gidx], &ret)
			&& ret)
		      perm |= lacl[gidx].a_perm & S_IRWXO;
		  lacl[idx].a_perm |= perm;
		}
	    }
	  /* For all groups, if everyone has more permissions, add everyone
	     perms to group perms.  Skip groups with deny ACE. */
	  否则 如果 (lacl[idx].a_type & (GROUP_OBJ | GROUP)
		   && !(lacl[idx].a_type & ACL_DEFAULT)
		   && !(lacl[idx].a_perm & DENY_RWX))
	    lacl[idx].a_perm |= lacl[2].a_perm & S_IRWXO;
	}
      /* Second loop handles default permissions in case we get object
	 and default perms from the same Windows ACE. */
      循环 (idx = 0; idx < pos; ++idx)
	{
	  整数 obj_idx = -1;

	  如果 (!(lacl[idx].a_perm & FULL_ACE))
	    继续;

	  type = lacl[idx].a_type & (USER_OBJ | USER | GROUP_OBJ | GROUP);
	  id = (type & (USER_OBJ | GROUP_OBJ)) ? ACL_UNDEFINED_ID
					       : lacl[idx].a_id;
	  开关 (type)
	    {
	    情况 USER_OBJ:
	    情况 USER:
	      obj_idx = searchace (lacl, pos, USER_OBJ, id);
	      如果 (obj_idx < 0)
		obj_idx = searchace (lacl, pos, USER,
				     lacl[idx].a_id);
	      中断;
	    情况 GROUP_OBJ:
	    情况 GROUP:
	      obj_idx = searchace (lacl, pos, GROUP_OBJ, id);
	      如果 (obj_idx < 0)
		obj_idx = searchace (lacl, pos, GROUP,
				     lacl[idx].a_id);
	      中断;
	    }
	    如果 (obj_idx >= 0 && obj_idx <= pos)
	      lacl[idx].a_perm |= lacl[obj_idx].a_perm;
	}
    }
  /* If this is an old-style or non-Cygwin ACL, and secondary user and group
     entries exist in the ACL, fake a matching CLASS_OBJ entry. The CLASS_OBJ
     permissions are the or'ed permissions of the primary group permissions
     and all secondary user and group permissions. */
  如果 (!new_style && has_class_perm
      && (pos = searchace (lacl, MAX_ACL_ENTRIES, 0)) >= 0)
    {
      lacl[pos].a_type = CLASS_OBJ;
      lacl[pos].a_id = ACL_UNDEFINED_ID;
      class_perm |= lacl[1].a_perm;
      lacl[pos].a_perm = class_perm;
      aclsid[pos] = well_known_null_sid;
    }
  /* For ptys, fake a mask if the admins group is neither owner nor group.
     In that case we have an extra ACE for the admins group, and we need a
     CLASS_OBJ to get a valid POSIX ACL.  However, Windows filters the ACE
     Mask value so it only reflects the bit values supported by the object
     type.  The result is that we can't set an explicit CLASS_OBJ value for
     ptys in the NULL SID ACE. */
  否则 如果 (S_ISCHR (attr) && owner_sid != well_known_admins_sid
	   && group_sid != well_known_admins_sid
	   && (pos = searchace (lacl, MAX_ACL_ENTRIES, CLASS_OBJ)) >= 0)
    {
      lacl[pos].a_type = CLASS_OBJ;
      lacl[pos].a_id = ACL_UNDEFINED_ID;
      lacl[pos].a_perm = lacl[1].a_perm; /* == group perms */
      aclsid[pos] = well_known_null_sid;
    }
  /* Ensure that the default acl contains at least
     DEF_(USER|GROUP|OTHER)_OBJ entries.  */
  如果 (types_def && (pos = searchace (lacl, MAX_ACL_ENTRIES, 0)) >= 0)
    {
      如果 (!(types_def & USER_OBJ))
	{
	  lacl[pos].a_type = DEF_USER_OBJ;
	  lacl[pos].a_id = ACL_UNDEFINED_ID;
	  lacl[pos].a_perm = lacl[0].a_perm;
	  aclsid[pos] = well_known_creator_owner_sid;
	  pos++;
	}
      如果 (!(types_def & GROUP_OBJ) && pos < MAX_ACL_ENTRIES)
	{
	  lacl[pos].a_type = DEF_GROUP_OBJ;
	  lacl[pos].a_id = ACL_UNDEFINED_ID;
	  lacl[pos].a_perm = lacl[1].a_perm;
	  /* If owner == group, the owner perms should be used. */
	  如果 (owner_eq_group)
	    lacl[pos].a_perm |= lacl[0].a_perm;
	  /* Note the position of the DEF_GROUP_OBJ entry. */
	  def_pgrp_pos = pos;
	  aclsid[pos] = well_known_creator_group_sid;
	  pos++;
	}
      如果 (!(types_def & OTHER_OBJ) && pos < MAX_ACL_ENTRIES)
	{
	  lacl[pos].a_type = DEF_OTHER_OBJ;
	  lacl[pos].a_id = ACL_UNDEFINED_ID;
	  lacl[pos].a_perm = lacl[2].a_perm;
	  aclsid[pos] = well_known_world_sid;
	}
    }
  /* If this is an old-style or non-Cygwin ACL, and secondary user default
     and group default entries exist in the ACL, fake a matching DEF_CLASS_OBJ
     entry. The DEF_CLASS_OBJ permissions are the or'ed permissions of the
     primary group default permissions and all secondary user and group def.
     permissions. */
  如果 (!new_style && has_def_class_perm
      && (pos = searchace (lacl, MAX_ACL_ENTRIES, 0)) >= 0)
    {
      lacl[pos].a_type = DEF_CLASS_OBJ;
      lacl[pos].a_id = ACL_UNDEFINED_ID;
      lacl[pos].a_perm = def_class_perm;
      如果 (def_pgrp_pos >= 0)
	lacl[pos].a_perm |= lacl[def_pgrp_pos].a_perm;
      aclsid[pos] = well_known_null_sid;
    }

  /* If owner SID == group SID (Microsoft Accounts) merge group perms into
     user perms but leave group perms intact.  That's a fake, but it allows
     to keep track of the POSIX group perms without much effort. */
  如果 (owner_eq_group)
    lacl[0].a_perm |= lacl[1].a_perm;
  /* If this is a just created file, and this is an ACL with only standard
     entries, or if standard POSIX permissions are missing (probably no
     inherited ACEs so created from a default DACL), assign the permissions
     specified by the file creation mask.  The values get masked by the
     actually requested permissions by the caller per POSIX 1003.1e draft 17. */
  如果 (just_created)
    {
      mode_t perms = (S_IRWXU | S_IRWXG | S_IRWXO) & ~cygheap->umask;
      如果 (standard_ACEs_only || !saw_user_obj)
	lacl[0].a_perm = (perms >> 6) & S_IRWXO;
      如果 (standard_ACEs_only || !saw_group_obj)
	lacl[1].a_perm = (perms >> 3) & S_IRWXO;
      如果 (standard_ACEs_only || !saw_other_obj)
	lacl[2].a_perm = perms & S_IRWXO;
    }
  /* Construct POSIX permission bits.  Fortunately we know exactly where
     to fetch the affecting bits from, at least as long as the array
     hasn't been sorted. */
  attr |= (lacl[0].a_perm & S_IRWXO) << 6;
  attr |= ((has_class_perm ? class_perm : lacl[1].a_perm) & S_IRWXO) << 3;
  attr |= (lacl[2].a_perm & S_IRWXO);

out:
  如果 (uid_ret)
    *uid_ret = uid;
  如果 (gid_ret)
    *gid_ret = gid;
  attr_ret = attr;
  如果 (aclbufp)
    {
      /* Make sure `pos' contains the number of used entries in lacl. */
      如果 ((pos = searchace (lacl, MAX_ACL_ENTRIES, 0)) < 0)
	pos = MAX_ACL_ENTRIES;
      如果 (pos > nentries)
	{
	  set_errno (ENOSPC);
	  返回 -1;
	}
      memcpy (aclbufp, lacl, pos * 大小 (aclent_t));
      循环 (idx = 0; idx < pos; ++idx)
	aclbufp[idx].a_perm &= S_IRWXO;
      aclsort (pos, 0, aclbufp);
    }
  如果 (std_acl)
    *std_acl = standard_ACEs_only;
  返回 pos;
}

整数
getacl (HANDLE handle, path_conv &pc, 整数 nentries, aclent_t *aclbufp)
{
  security_descriptor sd;
  mode_t attr = pc.isdir () ? S_IFDIR : 0;

  如果 (get_file_sd (handle, pc, sd, 假))
    返回 -1;
  整数 pos = get_posix_access (sd, attr, NULL, NULL, aclbufp, nentries);
  syscall_printf ("%R = getacl(%S)", pos, pc.get_nt_native_path ());
  返回 pos;
}

外部 "C" 整数
acl (常量 字符 *path, 整数 cmd, 整数 nentries, aclent_t *aclbufp)
{
  整数 res = -1;

  fhandler_base *fh = build_fh_name (path, PC_SYM_FOLLOW | PC_KEEP_HANDLE,
				     stat_suffixes);
  如果 (!fh || !fh->exists ())
    set_errno (ENOENT);
  否则 如果 (fh->error ())
    {
      debug_printf ("got %d error from build_fh_name", fh->error ());
      set_errno (fh->error ());
    }
  否则
    res = fh->facl (cmd, nentries, aclbufp);

  删除 fh;
  syscall_printf ("%R = acl(%s)", res, path);
  返回 res;
}

外部 "C" 整数
facl (整数 fd, 整数 cmd, 整数 nentries, aclent_t *aclbufp)
{
  cygheap_fdget cfd (fd);
  如果 (cfd < 0)
    {
      syscall_printf ("-1 = facl (%d)", fd);
      返回 -1;
    }
  如果 (cfd->get_flags () & O_PATH)
    {
      set_errno (EBADF);
      返回 -1;
    }
  整数 res = cfd->facl (cmd, nentries, aclbufp);
  syscall_printf ("%R = facl(%s) )", res, cfd->get_name ());
  返回 res;
}

整数
__aclcheck (aclent_t *aclbufp, 整数 nentries, 整数 *which, 布尔类型 posix)
{
  布尔类型 has_user_obj = 假;
  布尔类型 has_group_obj = 假;
  布尔类型 has_other_obj = 假;
  布尔类型 has_class_obj = 假;
  布尔类型 has_ug_objs = 假;
  布尔类型 has_def_objs = 假;
  布尔类型 has_def_user_obj = 假;
  布尔类型 has_def_group_obj = 假;
  布尔类型 has_def_other_obj = 假;
  布尔类型 has_def_class_obj = 假;
  布尔类型 has_def_ug_objs = 假;
  整数 pos2;

  循环 (整数 pos = 0; pos < nentries; ++pos)
    {
      /* POSIX ACLs may contain deleted entries.  Just ignore them. */
      如果 (posix && aclbufp[pos].a_type == ACL_DELETED_TAG)
	继续;
      /* POSIX defines two sorts of ACLs, access and default, none of which
	 is supposed to have the ACL_DEFAULT flag set. */
      如果 (posix && (aclbufp[pos].a_type & ACL_DEFAULT))
	{
	  如果 (which)
	    *which = pos;
	  返回 ENTRY_ERROR;
	}
      开关 (aclbufp[pos].a_type)
	{
	情况 USER_OBJ:
	  如果 (has_user_obj)
	    {
	      如果 (which)
		*which = pos;
	      返回 USER_ERROR;
	    }
	  has_user_obj = 真;
	  中断;
	情况 GROUP_OBJ:
	  如果 (has_group_obj)
	    {
	      如果 (which)
		*which = pos;
	      返回 GRP_ERROR;
	    }
	  has_group_obj = 真;
	  中断;
	情况 OTHER_OBJ:
	  如果 (has_other_obj)
	    {
	      如果 (which)
		*which = pos;
	      返回 OTHER_ERROR;
	    }
	  has_other_obj = 真;
	  中断;
	情况 CLASS_OBJ:
	  如果 (has_class_obj)
	    {
	      如果 (which)
		*which = pos;
	      返回 CLASS_ERROR;
	    }
	  has_class_obj = 真;
	  中断;
	情况 USER:
	情况 GROUP:
	  如果 ((pos2 = searchace (aclbufp + pos + 1, nentries - pos - 1,
				 aclbufp[pos].a_type, aclbufp[pos].a_id)) >= 0)
	    {
	      如果 (which)
		*which = pos2;
	      返回 DUPLICATE_ERROR;
	    }
	  has_ug_objs = 真;
	  中断;
	情况 DEF_USER_OBJ:
	  如果 (has_def_user_obj)
	    {
	      如果 (which)
		*which = pos;
	      返回 USER_ERROR;
	    }
	  has_def_objs = has_def_user_obj = 真;
	  中断;
	情况 DEF_GROUP_OBJ:
	  如果 (has_def_group_obj)
	    {
	      如果 (which)
		*which = pos;
	      返回 GRP_ERROR;
	    }
	  has_def_objs = has_def_group_obj = 真;
	  中断;
	情况 DEF_OTHER_OBJ:
	  如果 (has_def_other_obj)
	    {
	      如果 (which)
		*which = pos;
	      返回 OTHER_ERROR;
	    }
	  has_def_objs = has_def_other_obj = 真;
	  中断;
	情况 DEF_CLASS_OBJ:
	  如果 (has_def_class_obj)
	    {
	      如果 (which)
		*which = pos;
	      返回 CLASS_ERROR;
	    }
	  has_def_objs = has_def_class_obj = 真;
	  中断;
	情况 DEF_USER:
	情况 DEF_GROUP:
	  如果 ((pos2 = searchace (aclbufp + pos + 1, nentries - pos - 1,
				 aclbufp[pos].a_type, aclbufp[pos].a_id)) >= 0)
	    {
	      如果 (which)
		*which = pos2;
	      返回 DUPLICATE_ERROR;
	    }
	  has_def_objs = has_def_ug_objs = 真;
	  中断;
	默认:
	  如果 (which)
	    *which = pos;
	  返回 ENTRY_ERROR;
	}
    }
  如果 (!has_user_obj
      || !has_group_obj
      || !has_other_obj
      || (has_ug_objs && !has_class_obj))
    {
      如果 (which)
	*which = -1;
      返回 MISS_ERROR;
    }
  /* Check for missing default entries only on Solaris ACLs. */
  如果 (!posix &&
      ((has_def_objs
	&& !(has_def_user_obj && has_def_group_obj && has_def_other_obj))
       || (has_def_ug_objs && !has_def_class_obj)))
    {
      如果 (which)
	*which = -1;
      返回 MISS_ERROR;
    }
  返回 0;
}

外部 "C" 整数
aclcheck (aclent_t *aclbufp, 整数 nentries, 整数 *which)
{
  返回 __aclcheck (aclbufp, nentries, which, 假);
}

/* For the sake of acl_calc_mask, return -1 if the ACL doesn't need a mask
   or if a mask entry already exists (__aclcalcmask sets the mask by itself).
   Otherwise return the mask value so acl_calc_mask can create a mask entry.
   This doesn't matter when called from aclsort. */
mode_t
__aclcalcmask (aclent_t *aclbufp, 整数 nentries)
{
  mode_t mask = 0;
  布尔类型 need_mask = 假;
  整数 mask_idx = -1;

  循环 (整数 idx = 0; idx < nentries; ++idx)
    开关 (aclbufp[idx].a_type)
      {
      情况 USER:
      情况 GROUP:
	need_mask = 真;
	fallthrough;
      情况 GROUP_OBJ:
	mask |= aclbufp[idx].a_perm;
	中断;
      情况 CLASS_OBJ:
	mask_idx = idx;
	中断;
      默认:
	中断;
      }
  如果 (mask_idx != -1)
    aclbufp[mask_idx].a_perm = mask;
  如果 (need_mask && mask_idx == -1)
    返回 mask;
  返回 (acl_perm_t) -1;
}

静态 整数
比较访问控制项 (常量 空 *a1, 常量 空 *a2)
{
#define ace(i) ((const aclent_t *) a##i)
  整数 ret = ace (1)->a_type - ace (2)->a_type;
  如果 (!ret)
    ret = ace (1)->a_id - ace (2)->a_id;
  返回 ret;
#undef ace
}

/* Sorts any acl.  Called from sec_posixacl.cc. */
整数
__aclsort (整数 nentries, aclent_t *aclbufp)
{
  如果 (!aclbufp || nentries < 0)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  如果 (nentries > 0)
    qsort ((空 *) aclbufp, nentries, 大小 (aclent_t), 比较访问控制项);
  返回 0;
}

外部 "C" 整数
aclsort (整数 nentries, 整数 calclass, aclent_t *aclbufp)
{
  如果 (!aclbufp || nentries < MIN_ACL_ENTRIES
      || aclcheck (aclbufp, nentries, NULL))
    {
      set_errno (EINVAL);
      返回 -1;
    }
  qsort ((空 *) aclbufp, nentries, 大小 (aclent_t), 比较访问控制项);
  如果 (calclass)
    __aclcalcmask (aclbufp, nentries);
  返回 0;
}

外部 "C" 整数
acltomode (aclent_t *aclbufp, 整数 nentries, mode_t *modep)
{
  整数 pos;

  如果 (!aclbufp || nentries < 1 || !modep)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  *modep = 0;
  如果 ((pos = searchace (aclbufp, nentries, USER_OBJ)) < 0
      || !aclbufp[pos].a_type)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  *modep |= (aclbufp[pos].a_perm & S_IRWXO) << 6;
  如果 ((pos = searchace (aclbufp, nentries, GROUP_OBJ)) < 0
      || !aclbufp[pos].a_type)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  *modep |= (aclbufp[pos].a_perm & S_IRWXO) << 3;
  整数 cpos;
  如果 ((cpos = searchace (aclbufp, nentries, CLASS_OBJ)) >= 0
      && aclbufp[cpos].a_type == CLASS_OBJ)
    *modep |= ((aclbufp[pos].a_perm & S_IRWXO) & aclbufp[cpos].a_perm) << 3;
  如果 ((pos = searchace (aclbufp, nentries, OTHER_OBJ)) < 0
      || !aclbufp[pos].a_type)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  *modep |= aclbufp[pos].a_perm & S_IRWXO;
  返回 0;
}

外部 "C" 整数
aclfrommode (aclent_t *aclbufp, 整数 nentries, mode_t *modep)
{
  整数 pos;

  如果 (!aclbufp || nentries < 1 || !modep)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  如果 ((pos = searchace (aclbufp, nentries, USER_OBJ)) < 0
      || !aclbufp[pos].a_type)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  aclbufp[pos].a_perm = (*modep & S_IRWXU) >> 6;
  如果 ((pos = searchace (aclbufp, nentries, GROUP_OBJ)) < 0
      || !aclbufp[pos].a_type)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  aclbufp[pos].a_perm = (*modep & S_IRWXG) >> 3;
  如果 ((pos = searchace (aclbufp, nentries, CLASS_OBJ)) >= 0
      && aclbufp[pos].a_type == CLASS_OBJ)
    aclbufp[pos].a_perm = (*modep & S_IRWXG) >> 3;
  如果 ((pos = searchace (aclbufp, nentries, OTHER_OBJ)) < 0
      || !aclbufp[pos].a_type)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  aclbufp[pos].a_perm = (*modep & S_IRWXO);
  返回 0;
}

外部 "C" 整数
acltopbits (aclent_t *aclbufp, 整数 nentries, mode_t *pbitsp)
{
  返回 acltomode (aclbufp, nentries, pbitsp);
}

外部 "C" 整数
aclfrompbits (aclent_t *aclbufp, 整数 nentries, mode_t *pbitsp)
{
  返回 aclfrommode (aclbufp, nentries, pbitsp);
}

静态 字符 *
权限转字符串 (字符 *bufp, mode_t perm)
{
  *bufp++ = (perm & S_IROTH) ? 'r' : '-';
  *bufp++ = (perm & S_IWOTH) ? 'w' : '-';
  *bufp++ = (perm & S_IXOTH) ? 'x' : '-';
  返回 bufp;
}

#define _OPT(o) (options & (o))

#define _CHK(l) \
		  if (bufp + (l) >= buf + 2 * NT_MAX_PATH - 1) \
		    { \
		      set_errno (ENOMEM); \
		      return NULL; \
		    }
#define _CPY(s)	({ \
		  const char *_s = (s); \
		  _CHK (strlen (_s)); \
		  bufp = stpcpy (bufp, _s); \
		})
#define _PTS(p) { \
		  _CHK (3); \
		  bufp = 权限转字符串 (bufp, p); \
		}

#define _CMP(s)		(!strncmp (bufp, acl_part[s].str, acl_part[s].len))

结构体 _acl_part
{
  常量 字符 *str;
  size_t len;
};

静态 _acl_part acl_part_l[] =
{
  { "default:",	8 },
  { "user:",	5 },
  { "group:",	6 },
  { "mask:",	5 },
  { "other:",	6 }
};

静态 _acl_part acl_part_s[] =
{
  { "d:",	2 },
  { "u:",	2 },
  { "g:",	2 },
  { "m:",	2 },
  { "o:",	2 }
};

枚举 _acl_type {
  default_s,
  user_s,
  group_s,
  mask_s,
  other_s,
  none_s
};

字符 *
__acltotext (aclent_t *aclbufp, 整数 aclcnt, 常量 字符 *prefix, 字符 separator,
	     整数 options)
{
  如果 (!aclbufp || aclcnt < 0 || aclcnt > MAX_ACL_ENTRIES
      || (aclcnt > 0 && aclsort (aclcnt, 0, aclbufp)))
    {
      set_errno (EINVAL);
      返回 NULL;
    }
  cyg_ldap cldap;
  tmp_pathbuf tp;
  字符 *buf = tp.t_get ();
  字符 *bufp = buf;
  字符 *entry_start;
  布尔类型 first = 真;
  结构体 passwd *pw;
  结构体 group *gr;
  mode_t mask = S_IRWXO;
  mode_t def_mask = S_IRWXO;
  mode_t effective;
  整数 pos;
  _acl_part *acl_part = _OPT (TEXT_ABBREVIATE) ? acl_part_s : acl_part_l;

  *bufp = '\0';
  /* If effective rights are requested, fetch mask values. */
  如果 (_OPT (TEXT_SOME_EFFECTIVE | TEXT_ALL_EFFECTIVE))
    {
      如果 ((pos = searchace (aclbufp, aclcnt, CLASS_OBJ)) >= 0)
	mask = aclbufp[pos].a_perm;
      如果 ((pos = searchace (aclbufp, aclcnt, DEF_CLASS_OBJ)) >= 0)
	def_mask = aclbufp[pos].a_perm;
    }
  循环 (pos = 0; pos < aclcnt; ++pos)
    {
      如果 (!first)
	{
	  _CHK (1);
	  *bufp++ = separator;
	}
      first = 假;
      /* Rememeber start position of entry to compute TEXT_SMART_INDENT tabs. */
      entry_start = bufp;
      /* prefix */
      如果 (prefix)
	_CPY (prefix);
      /* Solaris default acl? */
      如果 (!_OPT (TEXT_IS_POSIX) && aclbufp[pos].a_type & ACL_DEFAULT)
	_CPY (acl_part[default_s].str);
      /* acl type */
      开关 (aclbufp[pos].a_type & ~ACL_DEFAULT)
	{
	情况 USER_OBJ:
	情况 USER:
	  _CPY (acl_part[user_s].str);
	  中断;
	情况 GROUP_OBJ:
	情况 GROUP:
	  _CPY (acl_part[group_s].str);
	  中断;
	情况 CLASS_OBJ:
	  _CPY (acl_part[mask_s].str);
	  中断;
	情况 OTHER_OBJ:
	  _CPY (acl_part[other_s].str);
	  中断;
	}
      /* id, if any  */
      开关 (aclbufp[pos].a_type & ~ACL_DEFAULT)
	{
	情况 USER:
	  如果 (_OPT (TEXT_NUMERIC_IDS)
	      || !(pw = internal_getpwuid (aclbufp[pos].a_id, &cldap)))
	    {
	      _CHK (11);
	      bufp += __small_sprintf (bufp, "%u:", aclbufp[pos].a_id);
	    }
	  否则
	    {
	      _CHK (strlen (pw->pw_name + 1));
	      bufp += __small_sprintf (bufp, "%s:", pw->pw_name);
	    }
	  中断;
	情况 GROUP:
	  如果 (_OPT (TEXT_NUMERIC_IDS)
	      || !(gr = internal_getgrgid (aclbufp[pos].a_id, &cldap)))
	    {
	      _CHK (11);
	      bufp += __small_sprintf (bufp, "%u:", aclbufp[pos].a_id);
	    }
	  否则
	    {
	      _CHK (strlen (gr->gr_name));
	      bufp += __small_sprintf (bufp, "%s:", gr->gr_name);
	    }
	  中断;
	默认:
	  _CPY (":");
	  中断;
	}
      /* real permissions */
      _PTS (aclbufp[pos].a_perm);
      如果 (!_OPT (TEXT_SOME_EFFECTIVE | TEXT_ALL_EFFECTIVE))
	继续;
      /* effective permissions */
      开关 (aclbufp[pos].a_type)
	{
	情况 USER:
	情况 GROUP_OBJ:
	情况 GROUP:
	  effective = aclbufp[pos].a_perm & mask;
	  中断;
	情况 DEF_USER:
	情况 DEF_GROUP_OBJ:
	情况 DEF_GROUP:
	  effective = aclbufp[pos].a_perm & def_mask;
	  中断;
	默认:
	  继续;
	}
      如果 (_OPT (TEXT_ALL_EFFECTIVE) || effective != aclbufp[pos].a_perm)
	{
	  如果 (_OPT (TEXT_SMART_INDENT))
	    {
	      整数 tabs = 3 - (bufp - entry_start) / 8;
	      如果 (tabs-- > 0)
		{
		  _CHK (tabs);
		  当 (tabs-- > 0)
		    *bufp++ = '\t';
		}
	    }
	  _CPY ("\t#effective:");
	  _PTS (effective);
	}
    }
  如果 (_OPT (TEXT_END_SEPARATOR))
    {
      _CHK (1);
      *bufp++ = separator;
    }
  *bufp = '\0';
  返回 strdup (buf);
}

外部 "C" 字符 *
acltotext (aclent_t *aclbufp, 整数 aclcnt)
{
  返回 __acltotext (aclbufp, aclcnt, NULL, ',', 0);
}

静态 mode_t
字符串转权限 (字符 *perm, 布尔类型 posix_long)
{
  mode_t mode = 0;
  整数 idx;

  如果 (perm[0] == 'r')
    mode |= S_IROTH;
  否则 如果 (perm[0] != '-')
    返回 01000;
  如果 (perm[1] == 'w')
    mode |= S_IWOTH;
  否则 如果 (perm[1] != '-')
    返回 01000;
  如果 (perm[2] == 'x')
    mode |= S_IXOTH;
  否则 如果 (perm[2] != '-')
    返回 01000;
  idx = 3;
  /* In posix long mode, only tabs up to a hash sign allowed. */
  如果 (posix_long)
    当 (perm[idx] == '\t')
      ++idx;
  如果 (perm[idx] == '\0' || (posix_long && perm[idx] == '#'))
    返回 mode;
  返回 01000;
}

空 *
__aclfromtext (常量 字符 *acltextp, 整数 *aclcnt, 布尔类型 posix)
{
  如果 (!acltextp || strlen (acltextp) >= 2 * NT_MAX_PATH)
    {
      set_errno (EINVAL);
      返回 NULL;
    }
  cyg_ldap cldap;
  tmp_pathbuf tp;
  常量 字符 *delim;
  _acl_part *acl_part;
  字符 *bufp, *lasts, *qualifier;
  整数 pos = 0;
  整数 acl_type;

  aclent_t *lacl = (aclent_t *) tp.c_get ();
  memset (lacl, 0, MAX_ACL_ENTRIES * 大小 (aclent_t *));
  字符 *buf = tp.t_get ();
  stpcpy (buf, acltextp);

  如果 (posix)
    {
      /* Posix long or short form.  Any \n in the string means long form. */
      如果 (strchr (buf, '\n'))
	{
	  delim = "\n";
	  acl_part = acl_part_l;
	}
      否则
	{
	  delim = ",";
	  acl_part = acl_part_s;
	}
    }
  否则
    {
      /* Solaris aclfromtext format. */
      delim = ",";
      acl_part = acl_part_l;
    }

  循环 (bufp = strtok_r (buf, delim, &lasts);
       bufp;
       bufp = strtok_r (NULL, delim, &lasts))
    {
      /* Handle default acl entries only for Solaris ACLs. */
      如果 (!posix && _CMP (default_s))
	{
	  lacl[pos].a_type |= ACL_DEFAULT;
	  bufp += acl_part[default_s].len;
	}
      lacl[pos].a_id = ACL_UNDEFINED_ID;
      循环 (acl_type = user_s; acl_type < none_s; ++acl_type)
	如果 (_CMP (acl_type))
	  中断;
      如果 (acl_type == none_s)
	{
	  set_errno (EINVAL);
	  返回 NULL;
	}
      bufp += acl_part[acl_type].len;
      开关 (acl_type)
	{
	情况 user_s:
	情况 group_s:
	  qualifier = bufp;
	  bufp = strchrnul (bufp, ':');
	  *bufp++ = '\0';
	  /* No qualifier?  USER_OBJ or GROUP_OBJ */
	  如果 (!*qualifier)
	    {
	      lacl[pos].a_type |= (acl_type == user_s) ? USER_OBJ : GROUP_OBJ;
	      中断;
	    }
	  /* Some qualifier, USER or GROUP */
	  lacl[pos].a_type |= (acl_type == user_s) ? USER : GROUP;
	  如果 (isdigit (*qualifier))
	    {
	      字符 *ep;

	      id_t id = strtol (qualifier, &ep, 10);
	      如果 (*ep == '\0')
		{
		  lacl[pos].a_id = id;
		  中断;
		}
	    }
	  如果 (acl_type == user_s)
	    {
	      结构体 passwd *pw = internal_getpwnam (qualifier, &cldap);
	      如果 (pw)
		lacl[pos].a_id = pw->pw_uid;
	    }
	  否则
	    {
	      结构体 group *gr = internal_getgrnam (qualifier, &cldap);
	      如果 (gr)
		lacl[pos].a_id = gr->gr_gid;
	    }
	  如果 (lacl[pos].a_id == ACL_UNDEFINED_ID)
	    {
	      set_errno (EINVAL);
	      返回 NULL;
	    }
	  中断;
	情况 mask_s:
	情况 other_s:
	  如果 (*bufp++ != ':')
	    {
	      set_errno (EINVAL);
	      返回 NULL;
	    }
	  lacl[pos].a_type |= (acl_type == mask_s) ? CLASS_OBJ : OTHER_OBJ;
	  中断;
	}
      /* In posix long mode, the next char after the permissions may be a tab
	 followed by effective permissions we can ignore here. */
      如果 ((lacl[pos].a_perm = 字符串转权限 (bufp, *delim == '\n')) == 01000)
	{
	  set_errno (EINVAL);
	  返回 NULL;
	}
      ++pos;
    }
  如果 (posix)
    {
      acl_t acl = (acl_t) acl_init (pos);
      如果 (acl)
	{
	  memcpy (acl->entry, lacl, pos * 大小 (aclent_t));
	  acl->count = pos;
	  如果 (aclcnt)
	    *aclcnt = pos;
	}
      返回 (空 *) acl;
    }
  否则
    {
      aclent_t *aclp = (aclent_t *) malloc (pos * 大小 (aclent_t));
      如果 (aclp)
	{
	  memcpy (aclp, lacl, pos * 大小 (aclent_t));
	  如果 (aclcnt)
	    *aclcnt = pos;
	}
      返回 (空 *) aclp;
    }
}

外部 "C" aclent_t *
aclfromtext (字符 *acltextp, 整数 *aclcnt)
{
  返回 (aclent_t *) __aclfromtext (acltextp, aclcnt, 假);
}
