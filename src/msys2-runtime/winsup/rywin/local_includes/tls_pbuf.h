/* tls_pbuf.h

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#pragma once

类 tmp_pathbuf
{
  uint32_t c_buf_old;
  uint32_t w_buf_old;
公开:
  tmp_pathbuf () 属性 ((always_inline))
  : c_buf_old (_my_tls.locals.pathbufs.c_cnt),
    w_buf_old (_my_tls.locals.pathbufs.w_cnt)
  {}
  ~tmp_pathbuf () 属性 ((always_inline))
  {
    _my_tls.locals.pathbufs.c_cnt = c_buf_old;
    _my_tls.locals.pathbufs.w_cnt = w_buf_old;
  }

  内联 布尔类型 check_usage (uint32_t c_need, uint32_t w_need)
    {
      返回 c_need + c_buf_old < TP_NUM_C_BUFS
	     && w_need + w_buf_old < TP_NUM_W_BUFS;
    }
  字符 *c_get ();  /* Create temporary TLS path buf of size NT_MAX_PATH. */
  PWCHAR w_get (); /* Create temporary TLS path buf of size 2 * NT_MAX_PATH. */
  内联 字符 *t_get () { 返回 (字符 *) w_get (); }
  内联 PUNICODE_STRING u_get (PUNICODE_STRING up)
    {
      up->Length = 0;
      up->MaximumLength = (NT_MAX_PATH - 1) * 大小 (WCHAR);
      up->Buffer = w_get ();
      返回 up;
    }
};
