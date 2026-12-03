/* dtable.cc: file descriptor support.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#define  __INSIDE_CYGWIN_NET__

#include "winsup.h"
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include <wchar.h>
#include <assert.h>

#define USE_SYS_TYPES_FD_SET
#include <winsock.h>
#include "pinfo.h"
#include "cygerrno.h"
#include "perprocess.h"
#include "path.h"
#include "fhandler.h"
#include "select.h"
#include "dtable.h"
#include "cygheap.h"
#include "tls_pbuf.h"
#include "ntdll.h"
#include "shared_info.h"

静态 常量 DWORD std_consts[] = {STD_INPUT_HANDLE, STD_OUTPUT_HANDLE,
				   STD_ERROR_HANDLE};

静态 布尔类型 handle_to_fn (HANDLE, 字符 *);

#define WCLEN(x) ((sizeof (x) / sizeof (WCHAR)) - 1)
静态 常量 字符 unknown_file[] = "some disk file";
静态 常量 WCHAR DEV_NULL[] = L"\\Device\\Null";
静态 常量 WCHAR DEV_SOCKET[] = L"\\Device\\Afd";

静态 常量 WCHAR DEVICE_PREFIX[] = L"\\device\\";
静态 常量 size_t DEVICE_PREFIX_LEN WCLEN (DEVICE_PREFIX);

静态 常量 WCHAR DEV_NAMED_PIPE[] = L"\\Device\\NamedPipe\\";
静态 常量 size_t DEV_NAMED_PIPE_LEN = WCLEN (DEV_NAMED_PIPE);

静态 常量 WCHAR DEV_REMOTE[] = L"\\Device\\LanmanRedirector\\";
静态 常量 size_t DEV_REMOTE_LEN = WCLEN (DEV_REMOTE);

静态 常量 WCHAR DEV_REMOTE1[] = L"\\Device\\WinDfs\\Root\\";
静态 常量 size_t DEV_REMOTE1_LEN = WCLEN (DEV_REMOTE1);

/* Set aside space for the table of fds */
空
dtable_init ()
{
  如果 (!cygheap->fdtab.size)
    cygheap->fdtab.extend (NOFILE_INCR, 0);
}

空
set_std_handle (整数 fd)
{
  fhandler_base *fh = cygheap->fdtab[fd];
  如果 (fd == 0)
    SetStdHandle (std_consts[fd], fh ? fh->get_handle () : NULL);
  否则 如果 (fd <= 2)
    SetStdHandle (std_consts[fd], fh ? fh->get_output_handle () : NULL);
}

整数
dtable::extend (size_t howmuch, size_t min)
{
  size_t new_size = size + howmuch;
  fhandler_base **newfds;

  如果 (new_size <= OPEN_MAX)
    /* ok */;
  否则 如果 (size < OPEN_MAX && min < OPEN_MAX)
    new_size = OPEN_MAX;
  否则
    {
      set_errno (EMFILE);
      返回 0;
    }

  /* Try to allocate more space for fd table. We can't call realloc ()
     here to preserve old table if memory allocation fails */

  如果 (!(newfds = (fhandler_base **) ccalloc (HEAP_ARGV, new_size, 大小 newfds[0])))
    {
      debug_printf ("calloc failed");
      set_errno (ENOMEM);
      返回 0;
    }
  如果 (fds)
    {
      memcpy (newfds, fds, size * 大小 (fds[0]));
      cfree (fds);
    }

  size = new_size;
  fds = newfds;
  debug_printf ("size %ld, fds %p", size, fds);
  返回 1;
}

空
dtable::get_debugger_info ()
{
  外部 布尔类型 jit_debug;
  如果 (!jit_debug && being_debugged ())
    {
      字符 std[3][大小 ("/dev/ptyNNNN")];
      std[0][0] = std[1][0] = std [2][0] = '\0';
      字符 buf[大小 ("cYgstd %x") + 64];
      sprintf (buf, "cYgstd %p %zx %x", &std, 大小 (std[0]), 3);
      OutputDebugString (buf);
      循环 (整数 i = 0; i < 3; i++)
	如果 (std[i][0])
	  {
	    HANDLE h = GetStdHandle (std_consts[i]);
	    fhandler_base *fh = build_fh_name (std[i]);
	    如果 (!fh)
	      继续;
	    fds.set_fhandler (i, fh);
	    如果 (!fh->open ((i ? (i == 2 ? O_RDWR : O_WRONLY) : O_RDONLY)
			   | O_BINARY, 0777))
	      release (i);
	    否则
	      {
		CloseHandle (h);
		/* Copy to Windows' idea of a standard handle, otherwise
		   we have invalid standard handles when calling Windows
		   functions (small_printf and strace might suffer, too). */
		SetStdHandle (std_consts[i], i ? fh->get_output_handle ()
					       : fh->get_handle ());
	      }
	  }
    }
}

/* Initialize the file descriptor/handle mapping table.
   This function should only be called when a cygwin function is invoked
   by a non-cygwin function, i.e., it should only happen very rarely. */

空
dtable::stdio_init ()
{
  如果 (myself->cygstarted || ISSTATE (myself, PID_CYGPARENT))
    {
      tty_min *t = cygwin_shared->tty.get_cttyp ();
      如果 (t && t->is_console)
	init_console_handler (真);
      返回;
    }

  HANDLE in = GetStdHandle (STD_INPUT_HANDLE);
  HANDLE out = GetStdHandle (STD_OUTPUT_HANDLE);
  HANDLE err = GetStdHandle (STD_ERROR_HANDLE);

  init_std_file_from_handle (0, in);

  /* STD_ERROR_HANDLE has been observed to be the same as
     STD_OUTPUT_HANDLE.  We need separate handles (e.g. using pipes
     to pass data from child to parent).  */
  /* CV 2008-10-17: Under debugger control, std fd's have been potentially
     initialized in dtable::get_debugger_info ().  In this case
     init_std_file_from_handle is a no-op, so, even if out == err we don't
     want to duplicate the handle since it will be unused. */
  如果 (out == err && (!being_debugged () || not_open (2)))
    {
      /* Since this code is not invoked for forked tasks, we don't have
	 to worry about the close-on-exec flag here.  */
      如果 (!DuplicateHandle (GetCurrentProcess (), out,
			    GetCurrentProcess (), &err,
			    0, TRUE, DUPLICATE_SAME_ACCESS))
	{
	  /* If that fails, do this as a fall back.  */
	  err = out;
	  system_printf ("couldn't make stderr distinct from stdout, %E");
	}
    }

  init_std_file_from_handle (1, out);
  init_std_file_from_handle (2, err);
}

常量 整数 dtable::initial_archetype_size;

fhandler_base *
dtable::find_archetype (device& dev)
{
  循环 (无符号 i = 0; i < farchetype; i++)
    如果 (archetypes[i]->get_device () == (dev_t) dev)
      返回 archetypes[i];
  返回 NULL;
}

fhandler_base **
dtable::add_archetype ()
{
  如果 (farchetype++ >= narchetypes)
    archetypes = (fhandler_base **) crealloc_abort (archetypes, (narchetypes += initial_archetype_size) * 大小 archetypes[0]);
  返回 archetypes + farchetype - 1;
}

空
dtable::delete_archetype (fhandler_base *fh)
{
  循环 (无符号 i = 0; i < farchetype; i++)
    如果 (fh == archetypes[i])
      {
	debug_printf ("deleting element %d for %s(%d/%d)", i, fh->get_name (),
		      fh->dev ().get_major (), fh->dev ().get_minor ());
	如果 (i < --farchetype)
	  archetypes[i] = archetypes[farchetype];
	中断;
      }

  删除 fh;
}

整数
dtable::find_unused_handle (size_t start)
{
  /* When extending, try to allocate a NOFILE_INCR chunk
     following the empty fd.  */
  size_t extendby = NOFILE_INCR + ((start >= size) ? 1 + start - size : 0);

  /* This do loop should only ever execute twice. */
  整数 res = -1;
  做
    {
      循环 (size_t i = start; i < size; i++)
	如果 (fds[i] == NULL && !fds.reserved (i))
	  {
	    res = (整数) i;
	    跳转 out;
	  }
    }
  当 (extend (extendby, start));
out:
  返回 res;
}

空
dtable::release (整数 fd)
{
  如果 (fds[fd]->need_fixup_before ())
    dec_need_fixup_before ();
  assert (fds[fd]);
  fds[fd]->dec_refcnt ();
  fds.set_fhandler (fd, NULL);
  如果 (fd <= 2)
    set_std_handle (fd);
}

外部 "C" 整数
rywin_attach_handle_to_fd (字符 *name, 整数 fd, HANDLE handle, mode_t bin,
			    DWORD myaccess)
{
  cygheap->fdtab.lock ();
  如果 (fd == -1)
    fd = cygheap->fdtab.find_unused_handle ();
  fhandler_base *fh = build_fh_name (name);
  如果 (!fh || cygheap->fdtab.reserved (fd))
    fd = -1;
  否则
    {
      cygheap->fdtab.set_fhandler (fd, fh);
      assert (cygheap->fdtab[fd]);
      cygheap->fdtab[fd]->inc_refcnt ();
      fh->init (handle, myaccess, bin ?: fh->pc_binmode ());
    }
  cygheap->fdtab.unlock ();
  返回 fd;
}

空
dtable::init_std_file_from_handle (整数 fd, HANDLE handle)
{
  tmp_pathbuf tp;
  CONSOLE_SCREEN_BUFFER_INFO buf;
  DCB dcb;
  无符号 bin = O_BINARY;
  device dev;

  first_fd_for_open = 0;

  如果 (!not_open (fd))
    返回;

  SetLastError (0);
  DWORD access = 0;
  DWORD ft = GetFileType (handle);
  字符 *name = tp.c_get ();
  name[0] = '\0';
  如果 (ft == FILE_TYPE_UNKNOWN && GetLastError () == ERROR_INVALID_HANDLE)
    /* can't figure out what this is */;
  否则 如果 (ft == FILE_TYPE_PIPE)
    {
      整数 rcv = 0, len = 大小 (整数);

      如果 (handle_to_fn (handle, name))
	dev.parse (name);
      否则 如果 (strcmp (name, ":sock:") == 0
	       /* NtQueryObject returns an error when called on an LSP socket
		  handle.  fhandler_socket::set_socket_handle tries to fetch
		  the underlying base socket, but this might fail. */
	       || (strcmp (name, unknown_file) == 0
		   && !::getsockopt ((SOCKET) handle, SOL_SOCKET, SO_RCVBUF,
				     (字符 *) &rcv, &len)))
	{
	  /* socket */
	  dev = *af_inet_dev;
	  name[0] = '\0';
	}
      否则 如果 (fd == 0)
	dev = *piper_dev;
      否则
	dev = *pipew_dev;
    }
  否则 如果 (GetConsoleScreenBufferInfo (handle, &buf)
	   || GetNumberOfConsoleInputEvents (handle, (DWORD *) &buf))
    {
      /* Console I/O */
      如果 (CTTY_IS_VALID (myself->ctty))
	dev.parse (myself->ctty);
      否则
	dev.parse (FH_CONSOLE);
    }
  否则 如果 (GetCommState (handle, &dcb))
    /* FIXME: Not right - assumes ttyS0 */
    dev.parse (DEV_SERIAL_MAJOR, 0);
  否则
    /* Try to figure it out from context - probably a disk file */
    handle_to_fn (handle, name);

  如果 (!name[0] && !dev)
    fds.set_fhandler (fd, NULL);
  否则
    {
      fhandler_base *fh;

      如果 (dev)
	fh = build_fh_dev (dev);
      否则
	fh = build_fh_name (name);

      如果 (!fh)
	返回;

      如果 (name[0])
	{
	  bin = fh->pc_binmode ();
	  如果 (!bin)
	    {
	      bin = fh->get_default_fmode (O_RDWR);
	      如果 (!bin && dev)
		bin = O_BINARY;
	    }
	}

      IO_STATUS_BLOCK io;
      FILE_ACCESS_INFORMATION fai;
      整数 openflags = O_BINARY;

      /* Console windows are no kernel objects up to Windows 7/2008R2, so the
	 access mask returned by NtQueryInformationFile is meaningless.  CMD
	 always hands down stdin handles as R/O handles, but our tty slave
	 sides are R/W. */
      如果 (fh->is_tty ())
	{
	  openflags |= O_RDWR;
	  access |= GENERIC_READ | GENERIC_WRITE;
	}
      否则 如果 (!iscons_dev (dev)
	       && NT_SUCCESS (NtQueryInformationFile (handle, &io, &fai,
						      大小 fai,
						      FileAccessInformation)))
	{
	  如果 (fai.AccessFlags & FILE_WRITE_DATA)
	    {
	      openflags |= O_WRONLY;
	      access |= GENERIC_WRITE;
	    }
	  如果 (fai.AccessFlags & FILE_READ_DATA)
	    {
	      openflags |= openflags & O_WRONLY ? O_RDWR : O_RDONLY;
	      access |= GENERIC_READ;
	    }
	}
      否则 如果 (fd == 0)
	{
	  openflags |= O_RDONLY;
	  access |= GENERIC_READ;
	}
      否则
	{
	  openflags |= O_WRONLY;
	  access |= GENERIC_WRITE;  /* Should be rdwr for stderr but not sure that's
				       possible for some versions of handles */
	}
      如果 (!fh->init (handle, access, bin))
	api_fatal ("couldn't initialize fd %d for %s", fd, fh->get_name ());
      如果 (fh->ispipe ())
	{
	  fhandler_pipe *fhp = (fhandler_pipe *) fh;
	  fhp->set_pipe_buf_size ();
	  /* Set pipe always blocking */
	  fhp->set_pipe_non_blocking (假);
	}

      如果 (!fh->open_setup (openflags))
	api_fatal ("open_setup failed, %E");
      fh->usecount = 0;
      cygheap->fdtab.set_fhandler (fd, fh);
      assert (cygheap->fdtab[fd]);
      cygheap->fdtab[fd]->inc_refcnt ();
      set_std_handle (fd);
      paranoid_printf ("fd %d, handle %p", fd, handle);
      fh->post_open_setup (fd);
    }
}

#define cnew(name, ...) \
  ({ \
    void* ptr = (void*) ccalloc (HEAP_FHANDLER, 1, sizeof (name)); \
    ptr ? new (ptr) name (__VA_ARGS__) : NULL; \
  })

#define cnew_no_ctor(name, ...) \
  ({ \
    void* ptr = (void*) ccalloc (HEAP_FHANDLER, 1, sizeof (name)); \
    ptr ? new (ptr) name (ptr) : NULL; \
  })

fhandler_base *
build_fh_name (常量 字符 *name, 无符号 opt, suffix_info *si)
{
  path_conv pc (name, opt | PC_NULLEMPTY | PC_POSIX, si);
  如果 (pc.error)
    {
      fhandler_base *fh = cnew (fhandler_nodevice);
      如果 (fh)
	fh->set_error (pc.error);
      set_errno (fh ? pc.error : EMFILE);
      返回 fh;
    }

  返回 build_fh_pc (pc);
}

fhandler_base *
build_fh_dev (常量 device& dev, 常量 字符 *unix_name)
{
  path_conv pc (dev);
  如果 (unix_name)
    pc.set_posix (unix_name);
  否则
    pc.set_posix (dev.name ());
  返回 build_fh_pc (pc);
}

#define fh_unset ((fhandler_base *) 1)
静态 device last_tty_dev;
#define fh_last_tty_dev ((fhandler_termios *) cygheap->fdtab.find_archetype (last_tty_dev))

静态 fhandler_base *
fh_alloc (path_conv& pc)
{
  fhandler_base *fh = fh_unset;
  fhandler_base *fhraw = NULL;

  开关 (pc.dev.get_major ())
    {
    情况 DEV_PTYS_MAJOR:
      fh = cnew (fhandler_pty_slave, pc.dev.get_minor ());
      中断;
    情况 DEV_PTYM_MAJOR:
      fh = cnew (fhandler_pty_master, pc.dev.get_minor ());
      中断;
    情况 DEV_FLOPPY_MAJOR:
    情况 DEV_CDROM_MAJOR:
    情况 DEV_SD_MAJOR:
    情况 DEV_SD1_MAJOR ... DEV_SD7_MAJOR:
    情况 DEV_SD_HIGHPART_START ... DEV_SD_HIGHPART_END:
      fh = cnew (fhandler_dev_floppy);
      中断;
    情况 DEV_TAPE_MAJOR:
      fh = cnew (fhandler_dev_tape);
      中断;
    情况 DEV_SERIAL_MAJOR:
      fh = cnew (fhandler_serial);
      中断;
    情况 DEV_CONS_MAJOR:
      fh = cnew (fhandler_console, pc.dev);
      中断;
    默认:
      开关 ((dev_t) pc.dev)
	{
	情况 FH_CONSOLE:
	情况 FH_CONIN:
	情况 FH_CONOUT:
	  fh = cnew (fhandler_console, pc.dev);
	  中断;
	情况 FH_PTMX:
	  如果 (pc.isopen ())
	    fh = cnew (fhandler_pty_master, -1, (dev_t) pc.dev);
	  否则
	    fhraw = cnew_no_ctor (fhandler_pty_master, -1);
	  中断;
	情况 FH_WINDOWS:
	  fh = cnew (fhandler_windows);
	  中断;
	情况 FH_FIFO:
	  fh = cnew (fhandler_fifo);
	  中断;
	情况 FH_PIPE:
	情况 FH_PIPER:
	情况 FH_PIPEW:
	  fh = cnew (fhandler_pipe);
	  中断;
	情况 FH_INET:
	  fh = cnew (fhandler_socket_inet);
	  中断;
	情况 FH_LOCAL:
	  fh = cnew (fhandler_socket_local);
	  中断;
#ifdef __WITH_AF_UNIX
	情况 FH_UNIX:
	  fh = cnew (fhandler_socket_unix);
	  中断;
#endif /* __WITH_AF_UNIX */
	情况 FH_FS:
	  fh = cnew (fhandler_disk_file);
	  中断;
	情况 FH_NULL:
	  fh = cnew (fhandler_dev_null);
	  中断;
	情况 FH_ZERO:
	情况 FH_FULL:
	  fh = cnew (fhandler_dev_zero);
	  中断;
	情况 FH_RANDOM:
	情况 FH_URANDOM:
	  fh = cnew (fhandler_dev_random);
	  中断;
	情况 FH_CLIPBOARD:
	  fh = cnew (fhandler_dev_clipboard);
	  中断;
	情况 FH_OSS_MIXER:
	  fh = cnew (fhandler_dev_mixer);
	  中断;
	情况 FH_OSS_DSP:
	  fh = cnew (fhandler_dev_dsp);
	  中断;
	情况 FH_PROC:
	  fh = cnew (fhandler_proc);
	  中断;
	情况 FH_REGISTRY:
	  fh = cnew (fhandler_registry);
	  中断;
	情况 FH_PROCESS:
	  fh = cnew (fhandler_process);
	  中断;
	情况 FH_PROCESSFD:
	  fh = cnew (fhandler_process_fd);
	  中断;
	情况 FH_PROCNET:
	  fh = cnew (fhandler_procnet);
	  中断;
	情况 FH_PROCSYS:
	  fh = cnew (fhandler_procsys);
	  中断;
	情况 FH_PROCSYSVIPC:
	  fh = cnew (fhandler_procsysvipc);
	  中断;
	情况 FH_NETDRIVE:
	  fh = cnew (fhandler_netdrive);
	  中断;
	情况 FH_DEV:
	  fh = cnew (fhandler_dev);
	  中断;
	情况 FH_DEV_DISK:
	  fh = cnew (fhandler_dev_disk);
	  中断;
	情况 FH_DEV_FD:
	  fh = cnew (fhandler_dev_fd);
	  中断;
	情况 FH_CYGDRIVE:
	  fh = cnew (fhandler_cygdrive);
	  中断;
	情况 FH_SIGNALFD:
	  fh = cnew (fhandler_signalfd);
	  中断;
	情况 FH_TIMERFD:
	  fh = cnew (fhandler_timerfd);
	  中断;
	情况 FH_MQUEUE:
	  fh = cnew (fhandler_mqueue);
	  中断;
	情况 FH_TTY:
	  如果 (!pc.isopen ())
	    {
	      如果 (CTTY_IS_VALID (myself->ctty))
		{
		  如果 (iscons_dev (myself->ctty))
		    fhraw = cnew_no_ctor (fhandler_console, -1);
		  否则
		    fhraw = cnew_no_ctor (fhandler_pty_slave, -1);
		}
	      debug_printf ("not called from open for /dev/tty");
	    }
	  否则 如果 (!CTTY_IS_VALID (myself->ctty) && last_tty_dev
		   && !myself->set_ctty (fh_last_tty_dev, 0))
	    debug_printf ("no /dev/tty assigned");
	  否则 如果 (CTTY_IS_VALID (myself->ctty))
	    {
	      debug_printf ("determining /dev/tty assignment for ctty %p", myself->ctty);
	      如果 (iscons_dev (myself->ctty))
		fh = cnew (fhandler_console, pc.dev);
	      否则
		fh = cnew (fhandler_pty_slave,
			   minor (myself->ctty), (dev_t) pc.dev);
	      如果 (fh->dev () != FH_NADA)
		fh->set_name ("/dev/tty");
	    }
	  中断;
      }
    }

  /* If `fhraw' is set that means that this fhandler is just a dummy
     set up for stat().  Mock it up for use by stat without actually
     trying to do any real initialization.  */
  如果 (fhraw)
    {
      fh = fhraw;
      fh->set_name (pc);
      如果 (fh->use_archetype ())
	fh->archetype = fh;
    }
  如果 (fh == fh_unset)
    fh = cnew (fhandler_nodevice);
  否则 如果 (fh->dev () == FH_ERROR)
    {
      如果 (!pc.isopen () && pc.dev.isfs ())
	fh->dev () = pc.dev;	/* Special case: This file actually exists on
				   disk and we're not trying to open it so just
				   return the info from pc.  */
      否则
	{
	  删除 fh;
	  fh = NULL;
	}
    }
  返回 fh;
}

fhandler_base *
build_fh_pc (path_conv& pc)
{
  fhandler_base *fh = fh_alloc (pc);

  如果 (!fh)
    {
      set_errno (ENXIO);
      跳转 out;
    }

  如果 (!fh->use_archetype ())
    fh->set_name (pc);
  否则 如果 ((fh->archetype = cygheap->fdtab.find_archetype (fh->dev ())))
    {
      debug_printf ("found an archetype for %s(%d/%d) io_handle %p", fh->get_name (), fh->dev ().get_major (), fh->dev ().get_minor (),
		    fh->archetype->get_handle ());
      如果 (!fh->get_name ())
	fh->set_name (fh->archetype->dev ().name ());
    }
  否则 如果 (cygwin_finished_initializing && !pc.isopen ())
    fh->set_name (pc);
  否则
    {
      如果 (!fh->get_name ())
	fh->set_name (fh->dev ().native ());
      fh->archetype = fh->clone ();
      debug_printf ("created an archetype (%p) for %s(%d/%d)", fh->archetype, fh->get_name (), fh->dev ().get_major (), fh->dev ().get_minor ());
      fh->archetype->archetype = NULL;
      *cygheap->fdtab.add_archetype () = fh->archetype;
    }


  /* Keep track of the last tty-like thing opened.  We could potentially want
     to open it if /dev/tty is referenced. */
  如果 (CTTY_IS_VALID (myself->ctty) || !fh->is_tty () || !pc.isctty_capable ())
    last_tty_dev = FH_NADA;
  否则
    last_tty_dev = fh->dev ();

out:
  debug_printf ("fh %p, dev %08x", fh, fh ? (dev_t) fh->dev () : 0);
  返回 fh;
}

fhandler_base *
dtable::dup_worker (fhandler_base *oldfh, 整数 flags)
{
  fhandler_base *newfh = oldfh->clone ();
  如果 (!newfh)
    debug_printf ("clone failed");
  否则
    {
      如果 (!oldfh->archetype)
	newfh->set_handle (NULL);

      newfh->pc.close_conv_handle ();
      如果 (oldfh->dup (newfh, flags))
	{
	  删除 newfh;
	  newfh = NULL;
	  debug_printf ("oldfh->dup failed");
	}
      否则
	{
	  /* Don't increment refcnt here since we don't know if this is a
	     allocated fd.  So we leave this chore to the caller. */

	  newfh->usecount = 0;
	  newfh->archetype_usecount (1);

	  /* The O_CLOEXEC flag enforces close-on-exec behaviour. */
	  newfh->set_close_on_exec (!!(flags & O_CLOEXEC));
	  debug_printf ("duped '%s' old %p, new %p", oldfh->get_name (),
			oldfh->get_handle (), newfh->get_handle ());
	}
    }
  返回 newfh;
}

整数
dtable::dup3 (整数 oldfd, 整数 newfd, 整数 flags)
{
  整数 res = -1;
  fhandler_base *newfh = NULL;	// = NULL to avoid an incorrect warning

  debug_printf ("dup3 (%d, %d, %y)", oldfd, newfd, flags);
  lock ();
  布尔类型 do_unlock = 真;
  布尔类型 unlock_on_return;
  如果 (!(flags & O_EXCL))
    unlock_on_return = 真;	/* Relinquish lock on return */
  否则
    {
      flags &= ~O_EXCL;
      unlock_on_return = 假;	/* Return with lock set on success */
    }

  如果 (not_open (oldfd))
    {
      syscall_printf ("fd %d not open", oldfd);
      set_errno (EBADF);
      跳转 done;
    }
  如果 (newfd >= OPEN_MAX || newfd < 0)
    {
      syscall_printf ("new fd out of bounds: %d", newfd);
      set_errno (EBADF);
      跳转 done;
    }
  如果 ((flags & ~O_CLOEXEC) != 0)
    {
      syscall_printf ("invalid flags value %y", flags);
      set_errno (EINVAL);
      返回 -1;
    }

  如果 ((newfh = dup_worker (fds[oldfd], flags)) == NULL)
    {
      res = -1;
      跳转 done;
    }

  debug_printf ("newfh->io_handle %p, oldfh->io_handle %p, new win32_name %p, old win32_name %p",
		newfh->get_handle (), fds[oldfd]->get_handle (), newfh->get_win32_name (), fds[oldfd]->get_win32_name ());

  如果 (!not_open (newfd))
    close (newfd);
  否则 如果 (((size_t) newfd >= size && find_unused_handle (newfd) < 0)
	   || reserved (newfd))
    /* couldn't extend fdtab */
    {
      newfh->close ();
      res = -1;
      set_errno (EBADF);
      跳转 done;
    }
  fds.set_fhandler (newfd, newfh);

  如果 ((res = newfd) <= 2)
    set_std_handle (res);
  do_unlock = unlock_on_return;

done:
  如果 (do_unlock)
    unlock ();
  syscall_printf ("%R = dup3(%d, %d, %y)", res, oldfd, newfd, flags);

  返回 res;
}

布尔类型
dtable::select_read (整数 fd, select_stuff *ss)
{
  如果 (not_open (fd))
    {
      set_errno (EBADF);
      返回 假;
    }
  fhandler_base *fh = fds[fd];
  select_record *s = fh->select_read (ss);
  s->fd = fd;
  如果 (!s->fh)
    s->fh = fh;
  s->thread_errno = 0;
  debug_printf ("%s fd %d", fh->get_name (), fd);
  返回 真;
}

布尔类型
dtable::select_write (整数 fd, select_stuff *ss)
{
  如果 (not_open (fd))
    {
      set_errno (EBADF);
      返回 NULL;
    }
  fhandler_base *fh = fds[fd];
  select_record *s = fh->select_write (ss);
  s->fd = fd;
  s->fh = fh;
  s->thread_errno = 0;
  debug_printf ("%s fd %d", fh->get_name (), fd);
  返回 真;
}

布尔类型
dtable::select_except (整数 fd, select_stuff *ss)
{
  如果 (not_open (fd))
    {
      set_errno (EBADF);
      返回 NULL;
    }
  fhandler_base *fh = fds[fd];
  select_record *s = fh->select_except (ss);
  s->fd = fd;
  s->fh = fh;
  s->thread_errno = 0;
  debug_printf ("%s fd %d", fh->get_name (), fd);
  返回 真;
}

空
dtable::move_fd (整数 from, 整数 to)
{
  // close (to); /* It is assumed that this is close-on-exec */
  fds.set_fhandler (to, fds[from]);
  fds.set_fhandler (from, NULL);
}

空
dtable::set_file_pointers_for_exec ()
{
/* This is not POSIX-compliant so the function is only called for
   non-Cygwin processes. */
  LARGE_INTEGER eof = { QuadPart: 0 };

  lock ();
  fhandler_base *fh;
  循环 (size_t i = 0; i < size; i++)
    如果 ((fh = fds[i]) != NULL && fh->get_flags () & O_APPEND)
      SetFilePointerEx (fh->get_handle (), eof, NULL, FILE_END);
  unlock ();
}

空
dtable::fixup_close (size_t i, fhandler_base *fh)
{
  如果 (fh->archetype)
    {
      debug_printf ("closing fd %d since it is an archetype", i);
      fh->close_with_arch ();
    }
  release (i);
}

空
dtable::fixup_after_exec ()
{
  first_fd_for_open = 0;
  fhandler_base *fh;
  循环 (size_t i = 0; i < size; i++)
    如果 ((fh = fds[i]) != NULL)
      {
	fh->clear_readahead ();
	fh->fixup_after_exec ();
	/* Close the handle if it's close-on-exec or if an error was detected
	   (typically with opening a console in a gui app) by fixup_after_exec.
	 */
	如果 (fh->close_on_exec () || (!fh->nohandle () && !fh->get_handle ()))
	  fixup_close (i, fh);
	否则 如果 (fh->get_popen_pid ())
	  close (i);
	否则 如果 (i == 0)
	  SetStdHandle (std_consts[i], fh->get_handle ());
	否则 如果 (i <= 2)
	  SetStdHandle (std_consts[i], fh->get_output_handle ());
      }
  如果 (cygheap->ctty)
    cygheap->ctty->fixup_after_exec ();
}

空
dtable::fixup_after_fork (HANDLE parent)
{
  fhandler_base *fh;
  循环 (size_t i = 0; i < size; i++)
    如果 ((fh = fds[i]) != NULL)
      {
	如果 (fh->close_on_exec () || fh->need_fork_fixup ())
	  {
	    debug_printf ("fd %d (%s)", i, fh->get_name ());
	    fh->fixup_after_fork (parent);
	    如果 (!fh->nohandle () && !fh->get_handle ())
	      {
		/* This should actually never happen but it's here to make sure
		   we don't crash due to access of an unopened file handle.  */
		fixup_close (i, fh);
		继续;
	      }
	  }
	如果 (i == 0)
	  SetStdHandle (std_consts[i], fh->get_handle ());
	否则 如果 (i <= 2)
	  SetStdHandle (std_consts[i], fh->get_output_handle ());
      }

  如果 (cygheap->ctty)
    cygheap->ctty->fixup_after_fork (parent);
}

静态 空
decode_tty (字符 *buf, WCHAR *w32)
{
  整数 ttyn = wcstol (w32, NULL, 10);
  __ptsname (buf, ttyn);
}

/* Try to derive posix filename from given handle.  Return true if
   the handle is associated with a cygwin tty. */
静态 布尔类型
handle_to_fn (HANDLE h, 字符 *posix_fn)
{
  tmp_pathbuf tp;
  ULONG len = 0;
  WCHAR *maxmatchdos = NULL;
  PWCHAR device = tp.w_get ();
  整数 maxmatchlen = 0;
  OBJECT_NAME_INFORMATION *ntfn = (OBJECT_NAME_INFORMATION *) tp.w_get ();

  NTSTATUS status = NtQueryObject (h, ObjectNameInformation, ntfn, 65536, &len);
  如果 (!NT_SUCCESS (status))
    debug_printf ("NtQueryObject failed, %y", status);
  // NT seems to do this on an unopened file
  否则 如果 (!ntfn->Name.Buffer)
    debug_printf ("nt->Name.Buffer == NULL");
  否则
    {
      WCHAR *w32 = ntfn->Name.Buffer;
      size_t w32len = ntfn->Name.Length / 大小 (WCHAR);
      w32[w32len] = L'\0';

      如果 (wcscasecmp (w32, DEV_NULL) == 0)
	{
	  strcpy (posix_fn, "/dev/null");
	  返回 假;
	}

      如果 (wcscasecmp (w32, DEV_SOCKET) == 0)
	{
	  strcpy (posix_fn, ":sock:");
	  返回 假;
	}

      如果 (wcsncasecmp (w32, DEV_NAMED_PIPE, DEV_NAMED_PIPE_LEN) == 0)
	{
	  w32 += DEV_NAMED_PIPE_LEN;
#ifdef __日月系统__
	  如果 (wcsncmp (w32, L"msys-", WCLEN (L"msys-")) != 0)
	    返回 假;
	  w32 += WCLEN (L"msys-");
#else
	  如果 (wcsncmp (w32, L"cygwin-", WCLEN (L"cygwin-")) != 0)
	    返回 假;
	  w32 += WCLEN (L"cygwin-");
#endif
	  /* Check for installation key and trailing dash. */
	  w32len = cygheap->installation_key.Length / 大小 (WCHAR);
	  如果 (w32len
	      && wcsncmp (w32, cygheap->installation_key.Buffer, w32len) != 0)
	    返回 假;
	  w32 += w32len;
	  如果 (*w32 != L'-')
	    返回 假;
	  ++w32;
	  布尔类型 istty = wcsncmp (w32, L"pty", WCLEN (L"pty")) == 0;
	  如果 (istty)
	    decode_tty (posix_fn, w32 + WCLEN (L"pty"));
	  否则 如果 (wcsncmp (w32, L"pipe", WCLEN (L"pipe")) == 0)
	    strcpy (posix_fn, "/dev/pipe");
	  返回 istty;
	}

      WCHAR fnbuf[64 * 1024];
      如果 (wcsncasecmp (w32, DEVICE_PREFIX, DEVICE_PREFIX_LEN) != 0
	  || !QueryDosDeviceW (NULL, fnbuf, 大小 (fnbuf) / 大小 (WCHAR)))
	{
	  sys_wcstombs (posix_fn, NT_MAX_PATH, w32, w32len);
	  返回 假;
	}

      循环 (WCHAR *s = fnbuf; *s; s = wcschr (s, '\0') + 1)
	{
	  如果 (!QueryDosDeviceW (s, device, NT_MAX_PATH))
	    继续;
	  如果 (wcschr (s, ':') == NULL)
	    继续;
	  WCHAR *q = wcsrchr (device, ';');
	  如果 (q)
	    {
	      WCHAR *r = wcschr (q, '\\');
	      如果 (r)
		wcscpy (q, r + 1);
	    }
	  整数 devlen = wcslen (device);
	  如果 (device[devlen - 1] == L'\\')
	    device[--devlen] = L'\0';
	  如果 (devlen < maxmatchlen)
	    继续;
	  如果 (wcsncmp (device, w32, devlen) != 0||
	      (w32[devlen] != L'\0' && w32[devlen] != L'\\'))
	    继续;
	  maxmatchlen = devlen;
	  maxmatchdos = s;
	  debug_printf ("current match '%W' = '%W'\n", s, device);
	}

      如果 (maxmatchlen)
	{
	  WCHAR *p = wcschr (w32 + DEVICE_PREFIX_LEN, L'\\');
	  size_t n = wcslen (maxmatchdos);
	  WCHAR ch;
	  如果 (!p)
	    ch = L'\0';
	  否则
	    {
	      如果 (maxmatchdos[n - 1] == L'\\')
		n--;
	      w32 += maxmatchlen - n;
	      ch = L'\\';
	    }
	  memcpy (w32, maxmatchdos, n * 大小 (WCHAR));
	  w32[n] = ch;
	}
      否则 如果 (wcsncmp (w32, DEV_REMOTE, DEV_REMOTE_LEN) == 0)
	{
	  w32 += DEV_REMOTE_LEN - 2;
	  *w32 = L'\\';
	  debug_printf ("remote drive");
	}
      否则 如果 (wcsncmp (w32, DEV_REMOTE1, DEV_REMOTE1_LEN) == 0)
	{
	  w32 += DEV_REMOTE1_LEN - 2;
	  *w32 = L'\\';
	  debug_printf ("remote drive");
	}

      rywin_conv_path (CCP_WIN_W_TO_POSIX | CCP_ABSOLUTE, w32, posix_fn,
			NT_MAX_PATH);

      debug_printf ("derived path '%W', posix '%s'", w32, posix_fn);
      返回 假;
    }

  strcpy (posix_fn,  unknown_file);
  返回 假;
}

空
dtable::fixup_before_fork (DWORD target_proc_id)
{
  lock ();
  fhandler_base *fh;
  循环 (size_t i = 0; i < size; i++)
    如果 ((fh = fds[i]) != NULL)
      {
	debug_printf ("fd %d (%s)", i, fh->get_name ());
	fh->fixup_before_fork_exec (target_proc_id);
      }
  unlock ();
}

空
dtable::fixup_before_exec (DWORD target_proc_id)
{
  lock ();
  fhandler_base *fh;
  循环 (size_t i = 0; i < size; i++)
    如果 ((fh = fds[i]) != NULL && !fh->close_on_exec ())
      {
	debug_printf ("fd %d (%s)", i, fh->get_name ());
	fh->fixup_before_fork_exec (target_proc_id);
      }
  unlock ();
}
