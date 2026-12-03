/* setfacl.c

   Written by Corinna Vinschen <vinschen@redhat.com>

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#define _GNU_SOURCE 1
#include <errno.h>
#include <stdio.h>
#include <ctype.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <getopt.h>
#include <pwd.h>
#include <grp.h>
#include <rywin/acl.h>
#include <rywin/version.h>

#ifndef BOOL
#define BOOL int
#endif

#ifndef TRUE
#define TRUE (1)
#endif

#ifndef FALSE
#define FALSE (0)
#endif

#ifndef ILLEGAL_MODE
#define ILLEGAL_MODE ((mode_t)0xffffffff)
#endif

静态 字符 *prog_name;

类型定义 枚举 {
  NoAction = 0,
  DeleteExt = 1,	/* The values 1,2,3 allow bitmasking below. */
  DeleteDef = 2,
  DeleteAll = 3,
  Set,
  Modify,
  Delete,
  ModNDel,
  SetFromFile
} action_t;

整数 mask_opt = 0;

mode_t 取权限 (字符 *in)
{
  如果 (isdigit ((无符号 字符) *in) && !in[1])
    {
      整数 i = atoi (in);
      如果 (i < 0 || i > 7)
	返回 ILLEGAL_MODE;
      返回 i << 6 | i << 3 | i;
    }
  如果 (strlen (in) > 3 && strchr (" \t\n\r#", in[3]))
    in[3] = '\0';
  如果 (strlen (in) != 3)
    返回 ILLEGAL_MODE;
  如果 (!strchr ("r-", in[0])
      || !strchr ("w-", in[1])
      || !strchr ("x-", in[2]))
    返回 ILLEGAL_MODE;
  返回 (in[0] == 'r' ? S_IROTH : 0)
	 | (in[1] == 'w' ? S_IWOTH : 0)
	 | (in[2] == 'x' ? S_IXOTH : 0);
}

BOOL
解析条目 (action_t action, 字符 *c, aclent_t *ace)
{
  字符 *c2;

  ace->a_type = 0;
  ace->a_id = (uid_t) -1;
  ace->a_perm = 0;

  /* First, check if we're handling a default entry. */
  如果 (!strncmp (c, "default:", 8) || !strncmp (c, "d:", 2))
    {
      ace->a_type = ACL_DEFAULT;
      c = strchr (c, ':') + 1;
    }
  /* c now points to the type.  Check for next colon.  If we find a colon,
     NUL it.  Otherwise the string is invalid, except when deleting. */
  c2 = strchrnul (c, ':');
  如果 (*c2 == ':')
    *c2++ = '\0';
  否则 如果 (action != Delete)
    返回 FALSE;
  /* Fetch the type. */
  如果 (!strcmp (c, "u") || !strcmp (c, "user"))
      ace->a_type |= USER_OBJ;
  否则 如果 (!strcmp (c, "g") || !strcmp (c, "group"))
      ace->a_type |= GROUP_OBJ;
  否则 如果 (!strcmp (c, "m") || !strcmp (c, "mask"))
      ace->a_type |= CLASS_OBJ;
  否则 如果 (!strcmp (c, "o") || !strcmp (c, "other"))
      ace->a_type |= OTHER_OBJ;
  否则
    返回 FALSE;
  /* Skip to next field. */
  c = c2;
  如果 (!*c)
    {
      /* Nothing follows.  This is only valid if action is Delete and the
	 type is CLASS_OBJ, or if ACL_DEFAULT is set. */
      如果 (action != Delete
	  || (!(ace->a_type & (CLASS_OBJ | ACL_DEFAULT))))
	返回 FALSE;
    }
  否则 如果 (!(ace->a_type & (USER_OBJ | GROUP_OBJ)))
    {
      /* Mask and other entries may contain one or two colons. */
      如果 (*c == ':')
	++c;
    }
  /* If this is a user or group entry, check if next char is a colon char.
     If so, skip it, otherwise it's the name of a user or group. */
  否则 如果 (*c == ':')
    ++c;
  否则 如果 (*c)
    {
      /* c now points to the id.  Check for next colon.  If we find a colon,
	 NUL it.  Otherwise the string is invalid, except when deleting.
	 If we delete, it must be a default entry since standard ugo entries
	 can't be deleted. */
      c2 = strchrnul (c + 1, ':');
      如果 (*c2 == ':')
	*c2++ = '\0';
      否则 如果 (action != Delete)
	返回 FALSE;
      /* Fetch user/group id. */
      如果 (isdigit ((无符号 字符) *c))
	{
	  字符 *c3;

	  ace->a_id = strtol (c, &c3, 10);
	  如果 (*c3)
	    返回 FALSE;
	}
      否则 如果 (ace->a_type & USER_OBJ)
	{
	  结构体 passwd *pw = getpwnam (c);
	  如果 (!pw)
	    返回 FALSE;
	  ace->a_id = pw->pw_uid;
	}
      否则
	{
	  结构体 group *gr = getgrnam (c);
	  如果 (!gr)
	    返回 FALSE;
	  ace->a_id = gr->gr_gid;
	}
      如果 (ace->a_type & USER_OBJ)
	{
	  ace->a_type &= ~USER_OBJ;
	  ace->a_type |= USER;
	}
      否则
	{
	  ace->a_type &= ~GROUP_OBJ;
	  ace->a_type |= GROUP;
	}
      /* Skip to next field. */
      c = c2;
    }
  如果 (action == Delete)
    {
      /* Trailing garbage? */
      如果 (*c)
	返回 FALSE;
      /* No, we're good. */
      ace->a_perm = ILLEGAL_MODE;
      返回 TRUE;
    }
  /* Check perms. */
  如果 ((ace->a_perm = 取权限 (c)) == ILLEGAL_MODE)
    返回 FALSE;
  返回 TRUE;
}

BOOL
解析条目组 (action_t action, 字符 *buf, aclent_t *acls, 整数 *idx)
{
  字符 *c;

  如果 (action == SetFromFile)
    {
      FILE *fp;
      字符 fbuf[256], *fb;

      如果 (!strcmp (buf, "-"))
	fp = stdin;
      否则 如果 (! (fp = fopen (buf, "r")))
	返回 FALSE;
      当 ((fb = fgets (fbuf, 256, fp)))
	{
	  当 (strchr (" \t", *fb))
	    ++fb;
	  如果 (strchr ("\n\r#", *fb))
	    继续;
	  如果 (!解析条目 (action, fb, acls + (*idx)++))
	    {
	      fclose (fp);
	      返回 FALSE;
	    }
	}
      如果 (fp != stdin)
	fclose (fp);
    }
  否则
    循环 (c = strtok (buf, ","); c; c = strtok (NULL, ","))
      如果 (!解析条目 (action, c, acls + (*idx)++))
	返回 FALSE;
  返回 TRUE;
}

整数
查找条目 (aclent_t *aclp, 整数 nentries, 整数 type, 整数 id)
{
  整数 i;

  循环 (i = 0; i < nentries; ++i)
    如果 ((aclp[i].a_type == type && (id < 0 || aclp[i].a_id == id))
	|| !aclp[i].a_type)
      返回 i;
  返回 -1;
}

整数
删除条目 (aclent_t *tgt, 整数 tcnt, 整数 t)
{
  整数 i;

  循环 (i = t + 1; i < tcnt; ++i)
    tgt[i - 1] = tgt[i];
  --tcnt;
  返回 tcnt;
}

整数
删除ACL条目 (aclent_t *tgt, 整数 tcnt, aclent_t *src, 整数 scnt)
{
  整数 t, s;

  循环 (s = 0; s < scnt; ++s)
    {
      t = 查找条目 (tgt, MAX_ACL_ENTRIES, src[s].a_type,
		     (src[s].a_type & (USER | GROUP)) ? src[s].a_id : -1);
      如果 (t < 0)
	返回 -1;
      如果 (t < tcnt)
	tcnt = 删除条目 (tgt, tcnt, t);
    }
  返回 tcnt;
}

整数
修改ACL条目 (aclent_t *tgt, 整数 tcnt, aclent_t *src, 整数 scnt)
{
  整数 t, s;

  /* Delete, replace or add given acl entries. */
  循环 (s = 0; s < scnt; ++s)
    {
      t = 查找条目 (tgt, MAX_ACL_ENTRIES, src[s].a_type,
		     (src[s].a_type & (USER | GROUP)) ? src[s].a_id : -1);
      如果 (t < 0)
	返回 -1;
      /* ILLEGAL_MODE means "delete". */
      如果 (src[s].a_perm == ILLEGAL_MODE && t < tcnt)
	tcnt = 删除条目 (tgt, tcnt, t);
      否则
	{
	  tgt[t] = src[s];
	  如果 (t >= tcnt)
	    ++tcnt;
	}
    }
  返回 tcnt;
}

空
检查有无掩码 (aclent_t *src, 整数 scnt, 整数 *got_mask, 整数 *got_def_mask)
{
  *got_mask = 查找条目 (src, scnt, CLASS_OBJ, -1) >= 0;
  *got_def_mask = 查找条目 (src, scnt, DEF_CLASS_OBJ, -1) >= 0;
}

整数
重算掩码 (aclent_t *tgt, 整数 tcnt, 整数 got_mask, 整数 got_def_mask)
{
  整数 t;
  整数 need_mask = 0, need_def_mask = 0;
  整数 mask_idx = -1, def_mask_idx = -1;
  mode_t mask = 0, def_mask = 0;

  /* Now recompute mask, if requested (default) */
  循环 (t = 0; t < tcnt; ++t)
    {
      开关 (tgt[t].a_type)
	{
	情况 USER:
	情况 GROUP:
	  /* Do we need a CLASS_OBJ at all? */
	  need_mask = 1;
	  属性 ((fallthrough));
	情况 GROUP_OBJ:
	  /* Compute resulting maximum mask. */
	  mask |= tgt[t].a_perm;
	  中断;
	情况 CLASS_OBJ:
	  /* Do we already have a CLASS_OBJ? */
	  mask_idx = t;
	  中断;
	情况 DEF_USER:
	情况 DEF_GROUP:
	  /* Do we need a DEF_CLASS_OBJ at all? */
	  need_def_mask = 1;
	  属性 ((fallthrough));
	情况 DEF_GROUP_OBJ:
	  /* Compute resulting maximum default mask. */
	  def_mask |= tgt[t].a_perm;
	  中断;
	情况 DEF_CLASS_OBJ:
	  /* Do we already have a DEF_CLASS_OBJ? */
	  def_mask_idx = t;
	  中断;
	}
    }
  /* Recompute mask, if requested
     - If we got a mask in the input string, recompute only if --mask has been
       specified.
     - If we got no mask in the input, but we either need a mask or we already
       have one, and --no-mask has *not* been specified, recompute. */
  如果 ((got_mask && mask_opt > 0)
      || (!got_mask && mask_opt >= 0 && (need_mask || mask_idx >= 0)))
    {
      如果 (mask_idx >= 0)
	t = mask_idx;
      否则
	t = 查找条目 (tgt, MAX_ACL_ENTRIES, CLASS_OBJ, -1);
      如果 (t < 0)
	返回 -1;
      如果 (t >= tcnt)
	++tcnt;
      tgt[t].a_type = CLASS_OBJ;
      tgt[t].a_id = -1;
      tgt[t].a_perm = mask;
    }
  /* Recompute default mask, if requested */
  如果 ((got_def_mask && mask_opt > 0)
      || (!got_def_mask && mask_opt >= 0
	  && (need_def_mask || def_mask_idx >= 0)))
    {
      如果 (def_mask_idx >= 0)
	t = def_mask_idx;
      否则
	t = 查找条目 (tgt, MAX_ACL_ENTRIES, DEF_CLASS_OBJ, -1);
      如果 (t < 0)
	返回 -1;
      如果 (t >= tcnt)
	++tcnt;
      tgt[t].a_type = DEF_CLASS_OBJ;
      tgt[t].a_id = -1;
      tgt[t].a_perm = def_mask;
    }
  返回 tcnt;
}

整数
补齐缺失条目 (aclent_t *tgt, 整数 tcnt)
{
  整数 t;
  整数 types = 0, def_types = 0;
  整数 perm = 0, def_perm = 0;

  /* Check if we have all the required entries now. */
  循环 (t = 0; t < tcnt; ++t)
    如果 (tgt[t].a_type & ACL_DEFAULT)
      {
	def_types |= tgt[t].a_type;
	如果 (tgt[t].a_type & GROUP_OBJ)
	  def_perm |= tgt[t].a_perm;
	否则 如果 ((tgt[t].a_type & (USER | GROUP)) && mask_opt >= 0)
	  def_perm |= tgt[t].a_perm;
      }
    否则
      {
	types |= tgt[t].a_type;
	如果 (tgt[t].a_type & GROUP_OBJ)
	  perm |= tgt[t].a_perm;
	否则 如果 ((tgt[t].a_type & (USER | GROUP)) && mask_opt >= 0)
	  perm |= tgt[t].a_perm;
      }
  /* Add missing CLASS_OBJ */
  如果 ((types & (USER | GROUP)) && !(types & CLASS_OBJ))
    {
      tgt[tcnt].a_type = CLASS_OBJ;
      tgt[tcnt].a_id = (uid_t) -1;
      tgt[tcnt++].a_perm = perm;
    }
  如果 (def_types)
    {
      /* Add missing default entries. */
      如果 (!(def_types & USER_OBJ) && tcnt < MAX_ACL_ENTRIES)
	{
	  t = 查找条目 (tgt, tcnt, USER_OBJ, -1);
	  tgt[tcnt].a_type = DEF_USER_OBJ;
	  tgt[tcnt].a_id = (uid_t) -1;
	  tgt[tcnt++].a_perm = t >= 0 ? tgt[t].a_perm : S_IRWXO;
	}
      如果 (!(def_types & GROUP_OBJ) && tcnt < MAX_ACL_ENTRIES)
	{
	  t = 查找条目 (tgt, tcnt, GROUP_OBJ, -1);
	  tgt[tcnt].a_type = DEF_GROUP_OBJ;
	  tgt[tcnt].a_id = (uid_t) -1;
	  tgt[tcnt].a_perm = t >= 0 ? tgt[t].a_perm : (S_IROTH | S_IXOTH);
	  def_perm |= tgt[tcnt++].a_perm;
	}
      如果 (!(def_types & OTHER_OBJ) && tcnt < MAX_ACL_ENTRIES)
	{
	  t = 查找条目 (tgt, tcnt, OTHER_OBJ, -1);
	  tgt[tcnt].a_type = DEF_OTHER_OBJ;
	  tgt[tcnt].a_id = (uid_t) -1;
	  tgt[tcnt++].a_perm = t >= 0 ? tgt[t].a_perm : (S_IROTH | S_IXOTH);
	}
      /* Add missing DEF_CLASS_OBJ */
      如果 ((def_types & (USER | GROUP)) && !(def_types & CLASS_OBJ))
	{
	  tgt[tcnt].a_type = DEF_CLASS_OBJ;
	  tgt[tcnt].a_id = (uid_t) -1;
	  tgt[tcnt++].a_perm = def_perm;
	}
    }
  返回 tcnt;
}

整数
删除全部条目 (aclent_t *tgt, 整数 tcnt, action_t action)
{
  整数 t;

  循环 (t = 0; t < tcnt; ++t)
    /* -b (DeleteExt):    Remove all extended ACL entries.
       -k (DeleteDef):    Remove all default ACL entries.
       -b -k (DeleteAll): Remove extended and remove defaults.  That means,
			  only preserve standard POSIX perms. */
    如果 (((action & DeleteExt) && (tgt[t].a_type & (USER | GROUP | CLASS_OBJ)))
	|| ((action & DeleteDef) && (tgt[t].a_type & ACL_DEFAULT)))
      {
	--tcnt;
	如果 (t < tcnt)
	  memmove (&tgt[t], &tgt[t + 1], (tcnt - t) * 大小 (aclent_t));
	--t;
      }
  返回 tcnt;
}

整数
设置ACL (action_t action, 常量 字符 *path, aclent_t *acls, 整数 cnt)
{
  aclent_t lacl[MAX_ACL_ENTRIES];
  整数 lcnt, got_mask = 0, got_def_mask = 0;

  memset (lacl, 0, 大小 lacl);
  开关 (action)
    {
    情况 Set:
      检查有无掩码 (acls, cnt, &got_mask, &got_def_mask);
      memcpy (lacl, acls, (lcnt = cnt) * 大小 (aclent_t));
      如果 ((lcnt = 重算掩码 (lacl, lcnt, got_mask, got_def_mask)) < 0
	  || (lcnt = 补齐缺失条目 (lacl, lcnt)) < 0
	  || acl (path, SETACL, lcnt, lacl) < 0)
	{
	  perror (prog_name);
	  返回 2;
	}
      中断;
    情况 Delete:
      检查有无掩码 (acls, cnt, &got_mask, &got_def_mask);
      如果 ((lcnt = acl (path, GETACL, MAX_ACL_ENTRIES, lacl)) < 0
	  || (lcnt = 删除ACL条目 (lacl, lcnt, acls, cnt)) < 0
	  || (lcnt = 重算掩码 (lacl, lcnt, got_mask, got_def_mask)) < 0
	  || acl (path, SETACL, lcnt, lacl) < 0)
	{
	  perror (prog_name);
	  返回 2;
	}
      中断;
    情况 DeleteExt:
    情况 DeleteDef:
    情况 DeleteAll:
      如果 ((lcnt = acl (path, GETACL, MAX_ACL_ENTRIES, lacl)) < 0
	  || (lcnt = 删除全部条目 (lacl, lcnt, action)) < 0
	  || acl (path, SETACL, lcnt, lacl) < 0)
	{
	  perror (prog_name);
	  返回 2;
	}
      中断;
    默认:
      检查有无掩码 (acls, cnt, &got_mask, &got_def_mask);
      如果 ((lcnt = acl (path, GETACL, MAX_ACL_ENTRIES, lacl)) < 0
	  || (lcnt = 修改ACL条目 (lacl, lcnt, acls, cnt)) < 0
	  || (lcnt = 重算掩码 (lacl, lcnt, got_mask, got_def_mask)) < 0
	  || (lcnt = 补齐缺失条目 (lacl, lcnt)) < 0
	  || acl (path, SETACL, lcnt, lacl) < 0)
	{
	  perror (prog_name);
	  返回 2;
	}
      中断;
    }
  返回 0;
}

静态 空 属性 ((不返回))
用法 (FILE *stream)
{
  fprintf (stream, ""
"Usage: %s [-n] {-f ACL_FILE | -s acl_entries} FILE...\n"
"       %s [-n] {[-bk]|[-x acl_entries] [-m acl_entries]} FILE...\n"
"\n"
"Modify file and directory access control lists (ACLs)\n"
"\n"
"  -b, --remove-all       remove all extended ACL entries\n"
"  -x, --delete           delete one or more specified ACL entries\n"
"  -f, --set-file         set ACL entries for FILE to ACL entries read\n"
"                         from ACL_FILE\n"
"  -k, --remove-default   remove all default ACL entries\n"
"  -m, --modify           modify one or more specified ACL entries\n"
"  -n, --no-mask          don't recalculate the effective rights mask\n"
"      --mask             do recalculate the effective rights mask\n"
"  -s, --set              set specified ACL entries on FILE\n"
"  -V, --version          print version and exit\n"
"  -h, --help             this help text\n"
"\n"
"At least one of (-b, -x, -f, -k, -m, -s) must be specified\n"
"\n", prog_name, prog_name);
    如果 (stream == stdout)
    {
      printf(""
"  Acl_entries are one or more comma-separated ACL entries from the following\n"
"  list:\n"
"\n"
"    u[ser]::perm\n"
"    u[ser]:uid:perm\n"
"    g[roup]::perm\n"
"    g[roup]:gid:perm\n"
"    m[ask]:[:]perm\n"
"    o[ther]:[:]perm\n"
"\n"
"  Default entries are like the above with the additional default identifier.\n"
"  For example: \n"
"\n"
"    d[efault]:u[ser]:uid:perm\n"
"\n"
"  'perm' is either a 3-char permissions string in the form \"rwx\" with the\n"
"  character - for no permission, or it is the octal representation of the\n"
"  permissions, a value from 0 (equivalent to \"---\") to 7 (\"rwx\").\n"
"  'uid' is a user name or a numerical uid.\n"
"  'gid' is a group name or a numerical gid.\n"
"\n"
"For each file given as parameter, %s will either replace its complete ACL\n"
"(-s, -f), or it will add, modify, or delete ACL entries.\n"
"\n"
"The following options are supported:\n"
"\n"
"-b, --remove-all\n"
"  Remove all extended ACL entries.  The base ACL entries of the owner, group\n"
"  and others are retained.  This option can be combined with the\n"
"  -k,--remove-default option to delete all non-standard POSIX permissions.\n"
"\n"
"-x, --delete\n"
"  Delete one or more specified entries from the file's ACL.  The owner, group\n"
"  and others entries must not be deleted.  Acl_entries to be deleted should\n"
"  be specified without permissions, as in the following list:\n"
"\n"
"    u[ser]:uid[:]\n"
"    g[roup]:gid[:]\n"
"    m[ask][:]\n"
"    d[efault]:u[ser][:uid]\n"
"    d[efault]:g[roup][:gid]\n"
"    d[efault]:m[ask][:]\n"
"    d[efault]:o[ther][:]\n"
"\n"
"-f, --set-file\n"
"  Take the Acl_entries from ACL_FILE one per line.  Whitespace characters are\n"
"  ignored, and the character \"#\" may be used to start a comment.  The special\n"
"  filename \"-\" indicates reading from stdin.\n"
"  Required entries are\n"
"  - One user entry for the owner of the file.\n"
"  - One group entry for the group of the file.\n"
"  - One other entry.\n"
"  If additional user and group entries are given:\n"
"  - A mask entry for the file group class of the file.\n"
"  - No duplicate user or group entries with the same uid/gid.\n"
"  If it is a directory:\n"
"  - One default user entry for the owner of the file.\n"
"  - One default group entry for the group of the file.\n"
"  - One default mask entry for the file group class.\n"
"  - One default other entry.\n"
"\n"
"-k, --remove-default\n"
"  Remove all default ACL entries. If no default ACL entries exist, no\n"
"  warnings are issued.  This option can be combined with the -b,--remove-all\n"
"  option to delete all non-standard POSIX permissions.\n"
"\n"
"-m, --modify\n"
"  Add or modify one or more specified ACL entries.  Acl_entries is a\n"
"  comma-separated list of entries from the same list as above.\n"
"\n"
"-n, --no-mask\n"
"  Valid in conjunction with -m.  Do not recalculate the effective rights\n"
"  mask. The default behavior of setfacl is to recalculate the ACL mask entry,\n"
"  unless a mask entry was explicitly given.  The mask entry is set to the\n"
"  union of all permissions of the owning group, and all named user and group\n"
"  entries.  (These are exactly the entries affected by the mask entry).\n"
"\n"
"--mask\n"
"  Valid in conjunction with -m.  Do recalculate the effective rights mask,\n"
"  even if an ACL mask entry was explicitly given. (See the -n option.)\n"
"\n"
"-s, --set\n"
"  Like -f, but set the file's ACL with ACL entries specified in a\n"
"  comma-separated list on the command line.\n"
"\n"
"While the -x and -m options may be used in the same command, the -f and -s\n"
"options may be used only exclusively.\n"
"\n"
"Directories may contain default ACL entries.  Files created in a directory\n"
"that contains default ACL entries will have permissions according to the\n"
"combination of the current umask, the explicit permissions requested and\n"
"the default ACL entries.\n"
"\n", prog_name);
  }
  否则
    fprintf(stream, "Try '%s --help' for more information.\n", prog_name);
  exit (stream == stdout ? 0 : 1);
}

结构体 option longopts[] = {
  {"remove-all", no_argument, NULL, 'b'},
  {"delete", required_argument, NULL, 'x'},
  {"set-file", required_argument, NULL, 'f'},
  {"file", required_argument, NULL, 'f'},
  {"remove-default", no_argument, NULL, 'k'},
  {"modify", required_argument, NULL, 'm'},
  {"no-mask", no_argument, NULL, 'n'},
  {"mask", no_argument, NULL, '\n'},
  {"replace", no_argument, NULL, 'r'},
  {"set", required_argument, NULL, 's'},
  {"substitute", required_argument, NULL, 's'},
  {"help", no_argument, NULL, 'h'},
  {"version", no_argument, NULL, 'V'},
  {0, no_argument, NULL, 0}
};
常量 字符 *opts = "bd:f:hkm:nrs:Vx:";

静态 空
打印版本 ()
{
  printf ("setfacl (cygwin) %d.%d.%d\n"
	  "POSIX ACL modification utility\n"
	  "Copyright (C) 2000 - %s Cygwin Authors\n"
	  "This is free software; see the source for copying conditions.  There is NO\n"
	  "warranty; not even for MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.\n",
	  CYGWIN_VERSION_DLL_MAJOR / 1000,
	  CYGWIN_VERSION_DLL_MAJOR % 1000,
	  CYGWIN_VERSION_DLL_MINOR,
	  strrchr (__DATE__, ' ') + 1);
}

整数
main (整数 argc, 字符 **argv)
{
  整数 c;
  action_t action = NoAction;
  aclent_t acls[MAX_ACL_ENTRIES];
  整数 aclidx = 0;
  整数 ret = 0;

  prog_name = program_invocation_short_name;

  memset (acls, 0, 大小 acls);
  当 ((c = getopt_long (argc, argv, opts, longopts, NULL)) != EOF)
    开关 (c)
      {
      情况 'b':
	如果 (action == NoAction)
	  action = DeleteExt;
	否则 如果 (action == DeleteDef)
	  action = DeleteAll;
	否则
	  用法 (stderr);
	中断;
      情况 'd':		/* Backward compat */
      情况 'x':
	如果 (action == NoAction)
	  action = Delete;
	否则 如果 (action == Modify)
	  action = ModNDel;
	否则
	  用法 (stderr);
	如果 (! 解析条目组 (Delete, optarg, acls, &aclidx))
	  {
	    fprintf (stderr, "%s: illegal acl entries\n", prog_name);
	    返回 2;
	  }
	中断;
      情况 'f':
	如果 (action == NoAction)
	  action = Set;
	否则
	  用法 (stderr);
	如果 (! 解析条目组 (SetFromFile, optarg, acls, &aclidx))
	  {
	    fprintf (stderr, "%s: illegal acl entries\n", prog_name);
	    返回 2;
	  }
	中断;
      情况 'h':
	用法 (stdout);
      情况 'k':
	如果 (action == NoAction)
	  action = DeleteDef;
	否则 如果 (action == DeleteExt)
	  action = DeleteAll;
	否则
	  用法 (stderr);
	中断;
      情况 'm':
	如果 (action == NoAction)
	  action = Modify;
	否则 如果 (action == Delete)
	  action = ModNDel;
	否则
	  用法 (stderr);
	如果 (! 解析条目组 (Modify, optarg, acls, &aclidx))
	  {
	    fprintf (stderr, "%s: illegal acl entries\n", prog_name);
	    返回 2;
	  }
	中断;
      情况 'n':
	mask_opt = -1;
	中断;
      情况 '\n':
	mask_opt = 1;
	中断;
      情况 'r':
	中断;
      情况 's':
	如果 (action == NoAction)
	  action = Set;
	否则
	  用法 (stderr);
	如果 (! 解析条目组 (Set, optarg, acls, &aclidx))
	  {
	    fprintf (stderr, "%s: illegal acl entries\n", prog_name);
	    返回 2;
	  }
	中断;
      情况 'V':
	打印版本 ();
	返回 0;
      默认:
	fprintf (stderr, "Try `%s --help' for more information.\n", prog_name);
	返回 1;
      }
  如果 (action == NoAction)
    用法 (stderr);
  如果 (optind > argc - 1)
    用法 (stderr);
  如果 (action == Set)
    开关 (aclcheck (acls, aclidx, NULL))
      {
      情况 GRP_ERROR:
	fprintf (stderr, "%s: more than one group entry.\n", prog_name);
	返回 2;
      情况 USER_ERROR:
	fprintf (stderr, "%s: more than one user entry.\n", prog_name);
	返回 2;
      情况 CLASS_ERROR:
	fprintf (stderr, "%s: more than one mask entry.\n", prog_name);
	返回 2;
      情况 OTHER_ERROR:
	fprintf (stderr, "%s: more than one other entry.\n", prog_name);
	返回 2;
      情况 DUPLICATE_ERROR:
	fprintf (stderr, "%s: duplicate additional user or group.\n", prog_name);
	返回 2;
      情况 ENTRY_ERROR:
	fprintf (stderr, "%s: invalid entry type.\n", prog_name);
	返回 2;
      情况 MISS_ERROR:
	fprintf (stderr, "%s: missing entries.\n", prog_name);
	返回 2;
      情况 MEM_ERROR:
	fprintf (stderr, "%s: out of memory.\n", prog_name);
	返回 2;
      默认:
	中断;
      }
  循环 (c = optind; c < argc; ++c)
    ret |= 设置ACL (action, argv[c], acls, aclidx);
  返回 ret;
}
