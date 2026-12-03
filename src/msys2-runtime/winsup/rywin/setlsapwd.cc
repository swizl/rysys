/* setlsapwd.cc: Set LSA private data password for current user.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "shared_info.h"
#include "cygerrno.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"
#include "security.h"
#include "cygserver_setpwd.h"
#include "ntdll.h"
#include <ntsecapi.h>
#include <stdlib.h>
#include <wchar.h>

/*
 * client_request_setpwd Constructor
 */

client_request_setpwd::client_request_setpwd (PUNICODE_STRING passwd)
  : client_request (CYGSERVER_REQUEST_SETPWD, &_parameters, 大小 (_parameters))
{
  memset (_parameters.in.passwd, 0, 大小 _parameters.in.passwd);
  如果 (passwd->Length > 0 && passwd->Length < 256 * 大小 (WCHAR))
    wcpncpy (_parameters.in.passwd, passwd->Buffer, 255);

  msglen (大小 (_parameters.in));
}

无符号 长整型
setlsapwd (常量 字符 *passwd, 常量 字符 *username)
{
  无符号 长整型 ret = (无符号 长整型) -1;
  HANDLE lsa;
  WCHAR sid[128];
  WCHAR key_name[128 + wcslen (CYGWIN_LSA_KEY_PREFIX)];
  PWCHAR data_buf = NULL;
  UNICODE_STRING key;
  UNICODE_STRING data;

  如果 (username)
    {
      cygsid psid;
      结构体 passwd *pw = internal_getpwnam (username);

      如果 (!pw || !psid.getfrompw (pw))
	{
	  set_errno (ENOENT);
	  返回 ret;
	}
      wcpcpy (wcpcpy (key_name, CYGWIN_LSA_KEY_PREFIX), psid.string (sid));
    }
  否则
    wcpcpy (wcpcpy (key_name, CYGWIN_LSA_KEY_PREFIX),
	    cygheap->user.get_windows_id (sid));
  RtlInitUnicodeString (&key, key_name);
  如果 (!passwd || ! *passwd
      || sys_mbstowcs_alloc (&data_buf, HEAP_NOTHEAP, passwd))
    {
      memset (&data, 0, 大小 data);
      如果 (data_buf)
	RtlInitUnicodeString (&data, data_buf);
      /* First try it locally.  Works for admin accounts. */
      如果 ((lsa = lsa_open_policy (NULL, POLICY_CREATE_SECRET)))
	{
	  NTSTATUS status = LsaStorePrivateData (lsa, &key,
						 data.Length ? &data : NULL);
	  /* Success or we're trying to remove a password entry which doesn't
	     exist. */
	  如果 (NT_SUCCESS (status)
	      || (data.Length == 0 && status == STATUS_OBJECT_NAME_NOT_FOUND))
	    ret = 0;
	  否则
	    __seterrno_from_nt_status (status);
	  lsa_close_policy (lsa);
	}
      否则 如果 (ret && !username)
	{
	  client_request_setpwd request (&data);
	  如果 (request.make_request () == -1 || request.error_code ())
	    set_errno (request.error_code ());
	  否则
	    ret = 0;
	}
      如果 (data_buf)
	{
	  RtlSecureZeroMemory (data.Buffer, data.Length);
	  free (data_buf);
	}
    }
  返回 ret;
}
