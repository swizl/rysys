/* miscfuncs.cc: misc funcs that don't belong anywhere else

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "miscfuncs.h"
#include <sys/uio.h>
#include "ntdll.h"
#include "path.h"
#include "fhandler.h"
#include "tls_pbuf.h"

/* not yet prototyped in w32api */
外部 "C" HRESULT SetThreadDescription (HANDLE hThread, PCWSTR lpThreadDescription);

/* Get handle count of an object. */
ULONG
get_obj_handle_count (HANDLE h)
{
  OBJECT_BASIC_INFORMATION obi;
  NTSTATUS status;
  ULONG hdl_cnt = 0;

  status = NtQueryObject (h, ObjectBasicInformation, &obi, 大小 obi, NULL);
  如果 (!NT_SUCCESS (status))
    debug_printf ("NtQueryObject: %y", status);
  否则
    hdl_cnt = obi.HandleCount;
  返回 hdl_cnt;
}

静态 字符 属性 ((noinline))
dummytest (易变 字符 *p)
{
  返回 *p;
}

ssize_t
check_iovec (常量 结构体 iovec *iov, 整数 iovcnt, 布尔类型 forwrite)
{
  如果 (iovcnt < 0 || iovcnt > IOV_MAX)
    {
      set_errno (EINVAL);
      返回 -1;
    }

  __try
    {

      size_t tot = 0;

      当 (iovcnt > 0)
	{
	  如果 (iov->iov_len > SSIZE_MAX || (tot += iov->iov_len) > SSIZE_MAX)
	    {
	      set_errno (EINVAL);
	      __leave;
	    }

	  易变 字符 *p = ((字符 *) iov->iov_base) + iov->iov_len - 1;
	  如果 (!iov->iov_len)
	    /* nothing to do */;
	  否则 如果 (!forwrite)
	    *p  = dummytest (p);
	  否则
	    dummytest (p);

	  iov++;
	  iovcnt--;
	}

      如果 (tot <= SSIZE_MAX)
	返回 (ssize_t) tot;

      set_errno (EINVAL);
    }
  __except (EFAULT)
  __endtry
  返回 -1;
}

/* Try hard to schedule another thread.
   Remember not to call this in a lock condition or you'll potentially
   suffer starvation.  */
空
yield ()
{
  /* MSDN implies that Sleep will force scheduling of other threads.
     Unlike SwitchToThread() the documentation does not mention other
     cpus so, presumably (hah!), this + using a lower priority will
     stall this thread temporarily and cause another to run.
     (stackoverflow and others seem to confirm that setting this thread
     to a lower priority and calling Sleep with a 0 paramenter will
     have this desired effect)

     CV 2017-03-08: Drop lowering the priority.  It leads to potential
		    starvation and it should not be necessary anymore
		    since Server 2003.  See the MSDN Sleep man page. */
  Sleep (0L);
}

/*
   Mapping of nice value or sched_priority from/to Windows priority
   ('batch' is used for SCHED_BATCH policy).

    nice_to_winprio()                                       winprio_to_nice()
  !batch      batch     Level  Windows priority class        !batch   batch
   12...19      4...19    0    IDLE_PRIORITY_CLASS            16        8
    4...11     -4....3    1    BELOW_NORMAL_PRIORITY_CLASS     8        0
   -4....3    -12...-5    2    NORMAL_PRIORITY_CLASS           0       -8
  -12...-5    -13..-19    3    ABOVE_NORMAL_PRIORITY_CLASS    -8      -16
  -13..-19         -20    4    HIGH_PRIORITY_CLASS           -16      -20
       -20           -    5    REALTIME_PRIORITY_CLASS       -20      -20

   schedprio_to_winprio()                               winprio_to_schedprio()
    1....6                0    IDLE_PRIORITY_CLASS             3
    7...12                1    BELOW_NORMAL_PRIORITY_CLASS     9
   13...18                2    NORMAL_PRIORITY_CLASS          15
   19...24                3    ABOVE_NORMAL_PRIORITY_CLASS    21
   25...30                4    HIGH_PRIORITY_CLASS            27
   31...32                5    REALTIME_PRIORITY_CLASS        32
*/

/* *_PRIORITY_CLASS -> 0...5 */
常量表达式 整数
winprio_to_level (DWORD prio)
{
  开关 (prio)
    {
      情况 IDLE_PRIORITY_CLASS:		返回 0;
      情况 BELOW_NORMAL_PRIORITY_CLASS:	返回 1;
      默认:				返回 2;
      情况 ABOVE_NORMAL_PRIORITY_CLASS:	返回 3;
      情况 HIGH_PRIORITY_CLASS:		返回 4;
      情况 REALTIME_PRIORITY_CLASS:	返回 5;
    }
}

/* 0...5 -> *_PRIORITY_CLASS */
常量表达式 DWORD
level_to_winprio (整数 level)
{
  开关 (level)
    {
      情况 0:  返回 IDLE_PRIORITY_CLASS;
      情况 1:  返回 BELOW_NORMAL_PRIORITY_CLASS;
      默认: 返回 NORMAL_PRIORITY_CLASS;
      情况 3:  返回 ABOVE_NORMAL_PRIORITY_CLASS;
      情况 4:  返回 HIGH_PRIORITY_CLASS;
      情况 5:  返回 REALTIME_PRIORITY_CLASS;
    }
}

/* *_PRIORITY_CLASS -> nice value */
常量表达式 整数
winprio_to_nice_impl (DWORD prio, 布尔类型 batch = 假)
{
  整数 level = winprio_to_level (prio);
  如果 (batch && level < 5)
    level++;
  返回 (level < 5 ? NZERO - 1 - 3 - level * 8 : -NZERO);
}

/* nice value -> *_PRIORITY_CLASS */
常量表达式 DWORD
nice_to_winprio_impl (整数 nice, 布尔类型 batch = 假)
{
  整数 level = (nice > -NZERO ? (NZERO - 1 - nice) / 8 : 5);
  如果 (batch && level > 0)
    level--;
  返回 level_to_winprio (level);
}

/* *_PRIORITY_CLASS -> sched_priority */
常量表达式 整数
winprio_to_schedprio_impl (DWORD prio)
{
  整数 level = winprio_to_level (prio);
  返回 (level < 5 ? 3 + level * 6 : 32);
}

/* sched_priority -> *_PRIORITY_CLASS */
常量表达式 DWORD
schedprio_to_winprio_impl (整数 schedprio)
{
  整数 level = (schedprio <= 1 ? 0 : (schedprio < 32 ? (schedprio - 1) / 6 : 5));
  返回 level_to_winprio (level);
}

/* Check consistency at compile time. */
常量表达式 布尔类型
check_nice_schedprio_winprio_mapping ()
{
  循环 (整数 nice = -NZERO; nice < NZERO; nice++)
    循环 (整数 batch = 0; batch <= 1; batch++) {
      DWORD prio = nice_to_winprio_impl (nice, !!batch);
      整数 nice2 = winprio_to_nice_impl (prio, !!batch);
      DWORD prio2 = nice_to_winprio_impl (nice2, !!batch);
      如果 (prio != prio2)
	返回 假;
    }
  循环 (整数 schedprio = 1; schedprio <= 32; schedprio++)
    {
      DWORD prio = schedprio_to_winprio_impl (schedprio);
      整数 schedprio2 = winprio_to_schedprio_impl (prio);
      DWORD prio2 = schedprio_to_winprio_impl (schedprio2);
      如果 (prio != prio2)
	返回 假;
    }
  返回 真;
}

断言 (check_nice_schedprio_winprio_mapping());
断言 (nice_to_winprio_impl(NZERO-1, 假) == IDLE_PRIORITY_CLASS);
断言 (nice_to_winprio_impl(0, 真) == BELOW_NORMAL_PRIORITY_CLASS);
断言 (winprio_to_nice_impl(BELOW_NORMAL_PRIORITY_CLASS, 真) == 0);
断言 (nice_to_winprio_impl(0, 假) == NORMAL_PRIORITY_CLASS);
断言 (winprio_to_nice_impl(NORMAL_PRIORITY_CLASS, 假) == 0);
断言 (nice_to_winprio_impl(-NZERO, 假) == REALTIME_PRIORITY_CLASS);
断言 (schedprio_to_winprio_impl(1) == IDLE_PRIORITY_CLASS);
断言 (schedprio_to_winprio_impl(15) == NORMAL_PRIORITY_CLASS);
断言 (winprio_to_schedprio_impl(NORMAL_PRIORITY_CLASS) == 15);
断言 (schedprio_to_winprio_impl(32) == REALTIME_PRIORITY_CLASS);

/* Get a default value for the nice factor. */
整数
winprio_to_nice (DWORD prio, 布尔类型 batch /* = false */)
{
  返回 winprio_to_nice_impl (prio, batch);
}

/* Get a Win32 priority matching the incoming nice factor.  The incoming
   nice is limited to the interval [-NZERO,NZERO-1]. */
DWORD
nice_to_winprio (整数 &nice, 布尔类型 batch /* = false */)
{
  如果 (nice < -NZERO)
    nice = -NZERO;
  否则 如果 (nice > NZERO - 1)
    nice = NZERO - 1;

  返回 nice_to_winprio_impl (nice, batch);
}

/* Get a default sched_priority from a Win32 priority. */
整数
winprio_to_schedprio (DWORD prio)
{
  返回 winprio_to_schedprio_impl (prio);
}

/* Get a Win32 priority matching the sched_priority. */
DWORD
schedprio_to_winprio (整数 schedprio)
{
  返回 schedprio_to_winprio_impl (schedprio);
}

/* Set Win32 priority or return false on failure.  Also return
   false and revert to the original priority if a different (lower)
   priority is set instead.  Always revert to original priority if
   set==false. */
布尔类型
set_and_check_winprio (HANDLE proc, DWORD prio, 布尔类型 set /* = true */)
{
  DWORD prev_prio = GetPriorityClass (proc);
  如果 (!prev_prio)
    返回 假;
  如果 (prev_prio == prio)
    返回 真;

  如果 (!SetPriorityClass (proc, prio))
    返回 假;

  /* Windows silently sets a lower priority (HIGH_PRIORITY_CLASS) if
     the new priority (REALTIME_PRIORITY_CLASS) requires administrator
     privileges. */
  DWORD curr_prio = GetPriorityClass (proc);
  布尔类型 ret = (curr_prio == prio);

  如果 (set)
    {
      如果 (ret)
	debug_printf ("Changed priority from 0x%x to 0x%x", prev_prio, curr_prio);
      否则
	debug_printf ("Failed to set priority 0x%x, revert from 0x%x to 0x%x",
	  prio, curr_prio, prev_prio);
    }
  如果 (!(set && ret))
    SetPriorityClass (proc, prev_prio);

  返回 ret;
}

/* Minimal overlapped pipe I/O implementation for signal and commune stuff. */

BOOL
CreatePipeOverlapped (PHANDLE hr, PHANDLE hw, LPSECURITY_ATTRIBUTES sa)
{
  整数 ret = fhandler_pipe::create (sa, hr, hw, 0, NULL,
				   FILE_FLAG_OVERLAPPED);
  如果 (ret)
    SetLastError (ret);
  返回 ret == 0;
}

BOOL
ReadPipeOverlapped (HANDLE h, PVOID buf, DWORD len, LPDWORD ret_len,
		    DWORD timeout)
{
  OVERLAPPED ov;
  BOOL ret;

  memset (&ov, 0, 大小 ov);
  ov.hEvent = CreateEvent (NULL, TRUE, FALSE, NULL);
  ret = ReadFile (h, buf, len, NULL, &ov);
  如果 (ret || GetLastError () == ERROR_IO_PENDING)
    {
      如果 (!ret && WaitForSingleObject (ov.hEvent, timeout) != WAIT_OBJECT_0)
	CancelIo (h);
      ret = GetOverlappedResult (h, &ov, ret_len, FALSE);
    }
  CloseHandle (ov.hEvent);
  返回 ret;
}

BOOL
WritePipeOverlapped (HANDLE h, LPCVOID buf, DWORD len, LPDWORD ret_len,
		     DWORD timeout)
{
  OVERLAPPED ov;
  BOOL ret;

  memset (&ov, 0, 大小 ov);
  ov.hEvent = CreateEvent (NULL, TRUE, FALSE, NULL);
  ret = WriteFile (h, buf, len, NULL, &ov);
  如果 (ret || GetLastError () == ERROR_IO_PENDING)
    {
      如果 (!ret && WaitForSingleObject (ov.hEvent, timeout) != WAIT_OBJECT_0)
	CancelIo (h);
      ret = GetOverlappedResult (h, &ov, ret_len, FALSE);
    }
  CloseHandle (ov.hEvent);
  返回 ret;
}

布尔类型
NT_readline::init (POBJECT_ATTRIBUTES attr, PCHAR in_buf, ULONG in_buflen)
{
  NTSTATUS status;
  IO_STATUS_BLOCK io;

  status = NtOpenFile (&fh, SYNCHRONIZE | FILE_READ_DATA, attr, &io,
                       FILE_SHARE_VALID_FLAGS,
                       FILE_SYNCHRONOUS_IO_NONALERT
                       | FILE_OPEN_FOR_BACKUP_INTENT);
  如果 (!NT_SUCCESS (status))
    {
      paranoid_printf ("NtOpenFile(%S) failed, status %y",
		       attr->ObjectName, status);
      返回 假;
    }
  buf = in_buf;
  buflen = in_buflen;
  got = end = buf;
  len = 0;
  line = 1;
  返回 真;
}

PCHAR
NT_readline::gets ()
{
  IO_STATUS_BLOCK io;

  当 (真)
    {
      /* len == 0 indicates we have to read from the file. */
      如果 (!len)
	{
	  如果 (!NT_SUCCESS (NtReadFile (fh, NULL, NULL, NULL, &io, got,
				       (buflen - 2) - (got - buf), NULL, NULL)))
	    返回 NULL;
	  len = io.Information;
	  /* Set end marker. */
	  got[len] = got[len + 1] = '\0';
	  /* Set len to the absolute len of bytes in buf. */
	  len += got - buf;
	  /* Reset got to start reading at the start of the buffer again. */
	  got = end = buf;
	}
      否则
	{
	  got = end + 1;
	  ++line;
	}
      /* Still some valid full line? */
      如果 (got < buf + len)
	{
	  如果 ((end = strchr (got, '\n')))
	    {
	      end[end[-1] == '\r' ? -1 : 0] = '\0';
	      返回 got;
	    }
	  /* Last line missing a \n at EOF? */
	  如果 (len < buflen - 2)
	    {
	      len = 0;
	      返回 got;
	    }
	}
      /* We have to read once more.  Move remaining bytes to the start of
         the buffer and reposition got so that it points to the end of
         the remaining bytes. */
      len = buf + len - got;
      memmove (buf, got, len);
      got = buf + len;
      buf[len] = buf[len + 1] = '\0';
      len = 0;
    }
}

/* Searches through string for delimiter replacing each instance with '\0'
   and returning the number of such delimited substrings. This function
   Will return 0 for the NULL string and at least 1 otherwise. */

size_t
string_split_delimited (字符 * string, 字符 delimiter)
{
  如果 ( string == NULL )
      返回 0;
  size_t count = 1;
  string = strchr ( string, delimiter );
  当 (string)
    {
      *string = '\0';
      ++count;
      string = strchr ( string + 1, delimiter );
    }
  返回 count;
}

/* Signal the thread name to any attached debugger

   (See "How to: Set a Thread Name in Native Code"
   https://msdn.microsoft.com/en-us/library/xcb2z8hs.aspx) */

#define MS_VC_EXCEPTION 0x406D1388

静态 空
SetThreadNameExc (DWORD dwThreadID, 常量 字符* threadName)
{
  如果 (!IsDebuggerPresent ())
    返回;

  ULONG_PTR info[] =
    {
      0x1000,                 /* type, must be 0x1000 */
      (ULONG_PTR) threadName, /* pointer to threadname */
      dwThreadID,             /* thread ID (+ flags on x86_64) */
    };

  __try
    {
      RaiseException (MS_VC_EXCEPTION, 0, 大小 (info) / 大小 (ULONG_PTR),
		      info);
    }
  __except (NO_ERROR)
  __endtry
}

空
SetThreadName (DWORD dwThreadID, 常量 字符* threadName)
{
  HANDLE hThread = OpenThread (THREAD_SET_LIMITED_INFORMATION, FALSE, dwThreadID);
  如果 (hThread)
    {
      /* SetThreadDescription only exists in a wide-char version, so we must
	 convert threadname to wide-char.  The encoding of threadName is
	 unclear, so use UTF8 until we know better. */
      整数 bufsize = MultiByteToWideChar (CP_UTF8, 0, threadName, -1, NULL, 0);
      WCHAR buf[bufsize];
      bufsize = MultiByteToWideChar (CP_UTF8, 0, threadName, -1, buf, bufsize);
      HRESULT hr = SetThreadDescription (hThread, buf);
      如果 (IS_ERROR (hr))
	{
	  debug_printf ("SetThreadDescription() failed. %08x %08x\n",
			GetLastError (), hr);
	}
      CloseHandle (hThread);
    }

  /* also use the older, exception-based method of setting threadname for the
     benefit of things which don't known about GetThreadDescription. */
  SetThreadNameExc (dwThreadID, threadName);
}

#define add_size(p,s) ((p) = ((__typeof__(p))((PBYTE)(p)+(s))))

静态 WORD num_cpu_per_group = 0;
静态 WORD group_count = 0;

WORD
__get_cpus_per_group (空)
{
  tmp_pathbuf tp;

  如果 (num_cpu_per_group)
    返回 num_cpu_per_group;

  num_cpu_per_group = 64;
  group_count = 1;

  PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX lpi =
            (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX) tp.c_get ();
  DWORD lpi_size = NT_MAX_PATH;

  /* Fake a SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX group info block if
     GetLogicalProcessorInformationEx fails for some reason. */
  如果 (!GetLogicalProcessorInformationEx (RelationGroup, lpi, &lpi_size))
    {
      lpi_size = 大小 *lpi;
      lpi->Relationship = RelationGroup;
      lpi->Size = lpi_size;
      lpi->Group.MaximumGroupCount = 1;
      lpi->Group.ActiveGroupCount = 1;
      lpi->Group.GroupInfo[0].MaximumProcessorCount = wincap.cpu_count ();
      lpi->Group.GroupInfo[0].ActiveProcessorCount
        = __builtin_popcountl (wincap.cpu_mask ());
      lpi->Group.GroupInfo[0].ActiveProcessorMask = wincap.cpu_mask ();
    }

  PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX plpi = lpi;
  循环 (DWORD size = lpi_size; size > 0;
       size -= plpi->Size, add_size (plpi, plpi->Size))
    如果 (plpi->Relationship == RelationGroup)
      {
        /* There are systems with a MaximumProcessorCount not reflecting the
	   actually available CPUs.  The ActiveProcessorCount is correct
	   though.  So we just use ActiveProcessorCount for now, hoping for
	   the best. */
        num_cpu_per_group = plpi->Group.GroupInfo[0].ActiveProcessorCount;

	/* Follow that lead to get the group count. */
	group_count = plpi->Group.ActiveGroupCount;
        中断;
      }

  返回 num_cpu_per_group;
}

WORD
__get_group_count (空)
{
  如果 (group_count == 0)
    (空) __get_cpus_per_group (); // caller should have called this first
  返回 group_count;
}
