/* cygserver_setpwd.h: Set LSA private data password for current user.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#ifndef __CYGSERVER_SETPWD_H__
#define __CYGSERVER_SETPWD_H__

#include <sys/types.h>
#include "cygserver.h"

#ifdef __日月系统__
#define CYGWIN_LSA_KEY_PREFIX	L"L$MSYS_"
#else
#define CYGWIN_LSA_KEY_PREFIX	L"L$CYGWIN_"
#endif

#ifndef __日月内部__
class transport_layer_base;
class process_cache;
#endif

class client_request_setpwd : public client_request
{
  friend class client_request;

private:
  union
  {
    struct
    {
      WCHAR passwd[256];
    } in;
  } _parameters;

#ifndef __日月内部__
  client_request_setpwd ();
  virtual void serve (transport_layer_base *, process_cache *);
#endif

public:

#ifdef __日月内部__
  client_request_setpwd (PUNICODE_STRING);
#endif
};

#ifdef __日月内部__
unsigned long setlsapwd (const char *passwd, const char *username);
#endif

#endif /* __CYGSERVER_SETPWD_H__ */
