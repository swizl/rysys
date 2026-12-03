/* fhandler_dev_clipboard: code to access /dev/clipboard

   Written by Charles Wilson (cwilson@ece.gatech.edu)

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <wchar.h>
#include "cygerrno.h"
#include "path.h"
#include "fhandler.h"
#include "sync.h"
#include "dtable.h"
#include "cygheap.h"
#include "child_info.h"
#include <sys/clipboard.h>
#include <unistd.h>

/* Opening clipboard immediately after CloseClipboard()
   sometimes fails. Therefore use retry-loop. */
静态 内联 布尔类型
打开剪贴板 ()
{
  常量 整数 max_retry = 20;
  循环 (整数 i = 0; i < max_retry; i++)
    {
      /* No appropriate HWND exists here. */
      如果 (OpenClipboard (NULL))
	{
	  /* SetClipboardData() and GetClipboardData() occasionally
	     fail with ERROR_CLIPBOARD_NOT_OPEN, even though
	     OpenClipboard() succeeded if NULL HWND is used.
	     Retry until GetClipboardData() does not return
	     ERROR_CLIPBOARD_NOT_OPEN. */
	  如果 (GetClipboardData (CF_UNICODETEXT))
	    返回 真;
	  DWORD err = GetLastError ();
	  /* Here, ERROR_NOT_FOUND means the clipboard does not contains
	     valid CF_UNICODETEXT. OpenClipboard() must have succeeded. */
	  /* In Windows 10, ERROR_SXS_KEY_NOT_FOUND or NO_ERROR seem
	     to be returned instead of ERROR_NOT_FOUND. */
	  如果 (err == ERROR_NOT_FOUND || err == ERROR_SXS_KEY_NOT_FOUND
	      || err == NO_ERROR)
	    返回 真;
	  CloseClipboard ();
	  如果 (err != ERROR_CLIPBOARD_NOT_OPEN)
	    返回 假;
	}
      Sleep (1);
    }
  返回 假;
}

静态 内联 布尔类型
关闭剪贴板 ()
{
  返回 CloseClipboard ();
}

/*
 * Robert Collins:
 * FIXME: should we use GetClipboardSequenceNumber to tell if the clipboard has
 * changed? How does /dev/clipboard operate under (say) linux?
 */

fhandler_dev_clipboard::fhandler_dev_clipboard ()
  : fhandler_base (), pos (0), membuffer (NULL), msize (0)
{
  /* FIXME: check for errors and loop until we can open the clipboard */
  打开剪贴板 ();
  cygnativeformat = RegisterClipboardFormatW (CYGWIN_NATIVE);
  关闭剪贴板 ();
}

/*
 * Special clipboard dup to duplicate input and output
 * handles.
 */

整数
fhandler_dev_clipboard::dup (fhandler_base * child, 整数 flags)
{
  fhandler_dev_clipboard *fhc = (fhandler_dev_clipboard *) child;
  fhc->pos = fhc->msize = 0;
  fhc->membuffer = NULL;
  返回 fhandler_base::dup (child, flags);
}

整数
fhandler_dev_clipboard::set_clipboard (常量 空 *buf, size_t len)
{
  HGLOBAL hmem;
  /* Native CYGWIN format */
  如果 (打开剪贴板 ())
    {
      cygcb_t *clipbuf;

      hmem = GlobalAlloc (GMEM_MOVEABLE, 大小 (cygcb_t) + len);
      如果 (!hmem)
	{
	  __seterrno ();
	  关闭剪贴板 ();
	  返回 -1;
	}
      clipbuf = (cygcb_t *) GlobalLock (hmem);

      clock_gettime (CLOCK_REALTIME, &clipbuf->ts);
      clipbuf->cb_size = len;
      memcpy (clipbuf->cb_data, buf, len); // append user-supplied data

      GlobalUnlock (hmem);
      EmptyClipboard ();
      HANDLE ret = SetClipboardData (cygnativeformat, hmem);
      关闭剪贴板 ();
      /* According to MSDN, hmem must not be free'd after transferring the
	 data to the clipboard via SetClipboardData. */
      /* GlobalFree (hmem); */
      如果 (!ret)
	{
	  __seterrno ();
	  返回 -1;
	}
    }

  /* CF_TEXT/CF_OEMTEXT for copying to wordpad and the like */
  len = sys_mbstowcs (NULL, 0, (常量 字符 *) buf, len);
  如果 (!len)
    {
      set_errno (EILSEQ);
      返回 -1;
    }
  如果 (打开剪贴板 ())
    {
      PWCHAR clipbuf;

      hmem = GlobalAlloc (GMEM_MOVEABLE, (len + 1) * 大小 (WCHAR));
      如果 (!hmem)
	{
	  __seterrno ();
	  关闭剪贴板 ();
	  返回 -1;
	}
      clipbuf = (PWCHAR) GlobalLock (hmem);
      sys_mbstowcs (clipbuf, len + 1, (常量 字符 *) buf);
      GlobalUnlock (hmem);
      HANDLE ret = SetClipboardData (CF_UNICODETEXT, hmem);
      关闭剪贴板 ();
      /* According to MSDN, hmem must not be free'd after transferring the
	 data to the clipboard via SetClipboardData. */
      /* GlobalFree (hmem); */
      如果 (!ret)
	{
	  __seterrno ();
	  返回 -1;
	}
    }
  返回 0;
}

/* FIXME: arbitrary seeking is not handled */
ssize_t
fhandler_dev_clipboard::write (常量 空 *buf, size_t len)
{
  /* write to our membuffer */
  size_t cursize = msize;
  空 *tempbuffer = realloc (membuffer, cursize + len);
  如果 (!tempbuffer)
    {
      debug_printf ("Couldn't realloc() clipboard buffer for write");
      返回 -1;
    }
  membuffer = tempbuffer;
  msize = cursize + len;
  memcpy ((无符号 字符 *) membuffer + cursize, buf, len);

  /* now pass to windows */
  如果 (set_clipboard (membuffer, msize))
    {
      /* FIXME: membuffer is now out of sync with pos, but msize
		is used above */
      返回 -1;
    }

  pos = msize;
  返回 len;
}

整数
fhandler_dev_clipboard::fstat (结构体 stat *buf)
{
  buf->st_mode = S_IFCHR | STD_RBITS | STD_WBITS | S_IWGRP | S_IWOTH;
  buf->st_uid = geteuid ();
  buf->st_gid = getegid ();
  buf->st_nlink = 1;
  buf->st_blksize = PREFERRED_IO_BLKSIZE;

  buf->st_ctim.tv_sec = 1164931200L;	/* Arbitrary value: 2006-12-01 */
  buf->st_ctim.tv_nsec = 0L;
  buf->st_birthtim = buf->st_atim = buf->st_mtim = buf->st_ctim;

  如果 (打开剪贴板 ())
    {
      UINT formatlist[1] = { cygnativeformat };
      整数 format;
      HGLOBAL hglb;
      cygcb_t *clipbuf;

      如果 ((format = GetPriorityClipboardFormat (formatlist, 1)) > 0
	  && (hglb = GetClipboardData (format))
	  && (clipbuf = (cygcb_t *) GlobalLock (hglb)))
	{
	  buf->st_atim = buf->st_mtim = clipbuf->ts;
	  buf->st_size = clipbuf->cb_size;
	  GlobalUnlock (hglb);
	}
      关闭剪贴板 ();
    }

  返回 0;
}

空
fhandler_dev_clipboard::read (空 *ptr, size_t& len)
{
  HGLOBAL hglb;
  size_t ret = 0;
  UINT formatlist[2];
  UINT format;
  LPVOID cb_data;
  整数 rach;

  如果 (!打开剪贴板 ())
    {
      len = 0;
      返回;
    }
  formatlist[0] = cygnativeformat;
  formatlist[1] = CF_UNICODETEXT;
  如果 ((format = GetPriorityClipboardFormat (formatlist, 2)) <= 0
      || !(hglb = GetClipboardData (format))
      || !(cb_data = GlobalLock (hglb)))
    {
      关闭剪贴板 ();
      len = 0;
      返回;
    }
  如果 (format == cygnativeformat)
    {
      cygcb_t *clipbuf = (cygcb_t *) cb_data;

      如果 (pos < (off_t) clipbuf->cb_size)
	{
	  ret = (len > (clipbuf->cb_size - pos)) ? clipbuf->cb_size - pos : len;
	  memcpy (ptr, clipbuf->cb_data + pos, ret);
	  pos += ret;
	}
    }
  否则 如果 ((rach = get_readahead ()) >= 0)
    {
      /* Deliver from read-ahead buffer. */
      字符 * out_ptr = (字符 *) ptr;
      * out_ptr++ = rach;
      ret = 1;
      当 (ret < len && (rach = get_readahead ()) >= 0)
	{
	  * out_ptr++ = rach;
	  ret++;
	}
    }
  否则
    {
      宽字符 *buf = (宽字符 *) cb_data;

      size_t glen = GlobalSize (hglb) / 大小 (WCHAR) - 1;
      如果 (pos < (off_t) glen)
	{
	  /* If caller's buffer is too small to hold at least one
	     max-size character, redirect algorithm to local
	     read-ahead buffer, finally fill class read-ahead buffer
	     with result and feed caller from there. */
	  字符 *conv_ptr = (字符 *) ptr;
	  size_t conv_len = len;
#define cprabuf_len MB_LEN_MAX	/* max MB_CUR_MAX of all encodings */
	  字符 cprabuf [cprabuf_len];
	  如果 (len < cprabuf_len)
	    {
	      conv_ptr = cprabuf;
	      conv_len = cprabuf_len;
	    }

	  /* Comparing apples and oranges here, but the below loop could become
	     extremly slow otherwise.  We rather return a few bytes less than
	     possible instead of being even more slow than usual... */
	  如果 (glen > pos + conv_len)
	    glen = pos + conv_len;
	  /* This loop is necessary because the number of bytes returned by
	     sys_wcstombs does not indicate the number of wide chars used for
	     it, so we could potentially drop wide chars. */
	  当 ((ret = sys_wcstombs (NULL, 0, buf + pos, glen - pos))
		  != (size_t) -1
		 && (ret > conv_len
			/* Skip separated high surrogate: */
		     || ((buf [glen - 1] & 0xFC00) == 0xD800
			 && glen - pos > 1)))
	     --glen;
	  如果 (ret == (size_t) -1)
	    ret = 0;
	  否则
	    {
	      ret = sys_wcstombs ((字符 *) conv_ptr, (size_t) -1,
				  buf + pos, glen - pos);
	      pos = glen;
	      /* If using read-ahead buffer, copy to class read-ahead buffer
	         and deliver first byte. */
	      如果 (conv_ptr == cprabuf)
		{
		  puts_readahead (cprabuf, ret);
		  字符 *out_ptr = (字符 *) ptr;
		  ret = 0;
		  当 (ret < len && (rach = get_readahead ()) >= 0)
		    {
		      * out_ptr++ = rach;
		      ret++;
		    }
		}
	    }
	}
    }
  GlobalUnlock (hglb);
  关闭剪贴板 ();
  len = ret;
}

off_t
fhandler_dev_clipboard::lseek (off_t offset, 整数 whence)
{
  /* On reads we check this at read time, not seek time.
   * On writes we use this to decide how to write - empty and write, or open, copy, empty
   * and write
   */
  如果 (whence == SEEK_CUR)
    返回 0;
  如果 (whence != SEEK_SET)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  pos = offset;
  /* treat seek like rewind */
  如果 (membuffer)
    {
      free (membuffer);
      membuffer = NULL;
    }
  msize = 0;
  返回 0;
}

整数
fhandler_dev_clipboard::close (整数 flag)
{
  如果 (!have_execed)
    {
      pos = msize = 0;
      如果 (membuffer)
	{
	  free (membuffer);
	  membuffer = NULL;
	}
    }
  返回 fhandler_base::close ();
}

空
fhandler_dev_clipboard::fixup_after_exec ()
{
  如果 (!close_on_exec ())
    {
      pos = msize = 0;
      membuffer = NULL;
    }
}
