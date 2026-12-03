/* tls_pbuf.cc

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include <winsup.h>
#include <malloc.h>
#include "tls_pbuf.h"

#define tls_pbuf	_my_tls.locals.pathbufs

空
tls_pathbuf::create ()
{
  tls_heap = HeapCreate (HEAP_NO_SERIALIZE | HEAP_GENERATE_EXCEPTIONS,
			 NT_MAX_PATH * 大小 (WCHAR) * 10,	/* 640K */
			 NT_MAX_PATH * TP_NUM_C_BUFS		/* 4.6M */
			 + NT_MAX_PATH * TP_NUM_W_BUFS * 大小 (WCHAR));
}

空
tls_pathbuf::destroy ()
{
  如果 (tls_heap)
    HeapDestroy (tls_heap);
}

字符 *
tmp_pathbuf::c_get ()
{
  如果 (!tls_pbuf.tls_heap)
    tls_pbuf.create ();
  如果 (tls_pbuf.c_cnt >= TP_NUM_C_BUFS)
    api_fatal ("Internal error: TP_NUM_C_BUFS too small: %u", TP_NUM_C_BUFS);
  如果 (!tls_pbuf.c_buf[tls_pbuf.c_cnt]
      && !(tls_pbuf.c_buf[tls_pbuf.c_cnt]
	   = (字符 *) HeapAlloc (tls_pbuf.tls_heap, 0, NT_MAX_PATH)))
    api_fatal ("Internal error: Out of memory for new path buf.");
  返回 tls_pbuf.c_buf[tls_pbuf.c_cnt++];
}

PWCHAR
tmp_pathbuf::w_get ()
{
  如果 (!tls_pbuf.tls_heap)
    tls_pbuf.create ();
  如果 (tls_pbuf.w_cnt >= TP_NUM_W_BUFS)
    api_fatal ("Internal error: TP_NUM_W_BUFS too small: %u.", TP_NUM_W_BUFS);
  如果 (!tls_pbuf.w_buf[tls_pbuf.w_cnt]
      && !(tls_pbuf.w_buf[tls_pbuf.w_cnt]
	   = (PWCHAR) HeapAlloc (tls_pbuf.tls_heap, 0,
				 NT_MAX_PATH * 大小 (WCHAR))))
    api_fatal ("Internal error: Out of memory for new wide path buf.");
  返回 tls_pbuf.w_buf[tls_pbuf.w_cnt++];
}
