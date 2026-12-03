/* resource.cc: getrusage () and friends.

   Written by Steve Chamberlain (sac@cygnus.com), Doug Evans (dje@cygnus.com),
   Geoffrey Noer (noer@cygnus.com) of Cygnus Support.
   Rewritten by Sergey S. Okhapkin (sos@prospect.com.ru)

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <unistd.h>
#include <sys/param.h>
#include "pinfo.h"
#include "cygtls.h"
#include "path.h"
#include "fhandler.h"
#include "pinfo.h"
#include "dtable.h"
#include "cygheap.h"
#include "shared_info.h"
#include "ntdll.h"

/* add timeval values */
静态 空
add_timeval (结构体 timeval *tv1, 结构体 timeval *tv2)
{
  tv1->tv_sec += tv2->tv_sec;
  tv1->tv_usec += tv2->tv_usec;
  如果 (tv1->tv_usec >= USPERSEC)
    {
      tv1->tv_usec -= USPERSEC;
      tv1->tv_sec++;
    }
}

/* add rusage values of r2 to r1 */
空
add_rusage (结构体 rusage *r1, 结构体 rusage *r2)
{
  add_timeval (&r1->ru_utime, &r2->ru_utime);
  add_timeval (&r1->ru_stime, &r2->ru_stime);
  r1->ru_maxrss += r2->ru_maxrss;
  r1->ru_ixrss += r2->ru_ixrss;
  r1->ru_idrss += r2->ru_idrss;
  r1->ru_isrss += r2->ru_isrss;
  r1->ru_minflt += r2->ru_minflt;
  r1->ru_majflt += r2->ru_majflt;
  r1->ru_nswap += r2->ru_nswap;
  r1->ru_inblock += r2->ru_inblock;
  r1->ru_oublock += r2->ru_oublock;
  r1->ru_msgsnd += r2->ru_msgsnd;
  r1->ru_msgrcv += r2->ru_msgrcv;
  r1->ru_nsignals += r2->ru_nsignals;
  r1->ru_nvcsw += r2->ru_nvcsw;
  r1->ru_nivcsw += r2->ru_nivcsw;
}

/* FIXME: what about other fields? */
空
fill_rusage (结构体 rusage *r, HANDLE h)
{
  KERNEL_USER_TIMES kut;

  结构体 timeval tv;

  memset (&kut, 0, 大小 kut);
  memset (r, 0, 大小 *r);
  NtQueryInformationProcess (h, ProcessTimes, &kut, 大小 kut, NULL);
  totimeval (&tv, &kut.KernelTime, 0, 0);
  add_timeval (&r->ru_stime, &tv);
  totimeval (&tv, &kut.UserTime, 0, 0);
  add_timeval (&r->ru_utime, &tv);

  VM_COUNTERS vmc;
  NTSTATUS status = NtQueryInformationProcess (h, ProcessVmCounters, &vmc,
					       大小 vmc, NULL);
  如果 (NT_SUCCESS (status))
    {
      r->ru_maxrss += (长整型) (vmc.WorkingSetSize / 1024);
      r->ru_majflt += vmc.PageFaultCount;
    }
}

外部 "C" 整数
getrusage (整数 intwho, 结构体 rusage *rusage_in)
{
  整数 res = 0;
  结构体 rusage r;

  如果 (intwho == RUSAGE_SELF)
    {
      memset (&r, 0, 大小 (r));
      fill_rusage (&r, GetCurrentProcess ());
      *rusage_in = r;
    }
  否则 如果 (intwho == RUSAGE_CHILDREN)
    *rusage_in = myself->rusage_children;
  否则
    {
      set_errno (EINVAL);
      res = -1;
    }

  syscall_printf ("%R = getrusage(%d, %p)", res, intwho, rusage_in);
  返回 res;
}

/* Default stacksize in case RLIMIT_STACK is RLIM_INFINITY is 2 Megs with
   system-dependent number of guard pages.  The pthread stacksize does not
   include the guardpage size, so we have to subtract the default guardpage
   size.  Additionally the Windows stack handling disallows to commit the
   last page, so we subtract it, too. */
#define DEFAULT_STACKSIZE (2 * 1024 * 1024)
#define DEFAULT_STACKGUARD (wincap.def_guard_page_size() + wincap.page_size ())

muto NO_COPY rlimit_stack_guard;
静态 结构体 rlimit rlimit_stack = { 0, RLIM_INFINITY };

静态 空
__set_rlimit_stack (常量 结构体 rlimit *rlp)
{
  rlimit_stack_guard.init ("rlimit_stack_guard")->acquire ();
  rlimit_stack = *rlp;
  rlimit_stack_guard.release ();
}

静态 空
__get_rlimit_stack (结构体 rlimit *rlp)
{
  rlimit_stack_guard.init ("rlimit_stack_guard")->acquire ();
  如果 (!rlimit_stack.rlim_cur)
    {
      /* Fetch the default stacksize from the executable header... */
      PIMAGE_DOS_HEADER dosheader;
      PIMAGE_NT_HEADERS ntheader;

      dosheader = (PIMAGE_DOS_HEADER) GetModuleHandle (NULL);
      ntheader = (PIMAGE_NT_HEADERS) ((PBYTE) dosheader + dosheader->e_lfanew);
      rlimit_stack.rlim_cur = ntheader->OptionalHeader.SizeOfStackReserve;
      /* ...and subtract the guardpages. */
      rlimit_stack.rlim_cur -= DEFAULT_STACKGUARD;
    }
  *rlp = rlimit_stack;
  rlimit_stack_guard.release ();
}

/* Interface to stack limit called from pthread_create and
   pthread_attr_getstacksize. */
size_t
get_rlimit_stack (空)
{
  结构体 rlimit rl;

  __get_rlimit_stack (&rl);
  /* RLIM_INFINITY doesn't make much sense.  As in glibc, use an
     "architecture-specific default". */
  如果 (rl.rlim_cur == RLIM_INFINITY)
    rl.rlim_cur = DEFAULT_STACKSIZE - DEFAULT_STACKGUARD;
  /* Always return at least minimum stacksize. */
  否则 如果 (rl.rlim_cur < PTHREAD_STACK_MIN)
    rl.rlim_cur = PTHREAD_STACK_MIN;
  返回 (size_t) rl.rlim_cur;
}

静态 LONG job_serial_number 属性((section (".cygwin_dll_common"), shared));

静态 PWCHAR
job_shared_name (PWCHAR buf, LONG num)
{
  __small_swprintf (buf, L"rlimit.%d", num);
  返回 buf;
}

静态 空
__get_rlimit_as (结构体 rlimit *rlp)
{
  UNICODE_STRING uname;
  WCHAR jobname[32];
  OBJECT_ATTRIBUTES attr;
  HANDLE job = NULL;
  NTSTATUS status;
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION jobinfo;

  如果 (cygheap->rlim_as_id)
    {
      RtlInitUnicodeString (&uname,
			    job_shared_name (jobname,
					     cygheap->rlim_as_id));
      InitializeObjectAttributes (&attr, &uname, 0,
				  get_session_parent_dir (), NULL);
      /* May fail, just check NULL job in that case. */
      NtOpenJobObject (&job, JOB_OBJECT_QUERY, &attr);
    }
  status = NtQueryInformationJobObject (job,
			      JobObjectExtendedLimitInformation,
			      &jobinfo, 大小 jobinfo, NULL);
  如果 (NT_SUCCESS (status)
      && (jobinfo.BasicLimitInformation.LimitFlags
	  & JOB_OBJECT_LIMIT_PROCESS_MEMORY))
    rlp->rlim_cur = rlp->rlim_max = jobinfo.ProcessMemoryLimit;
  如果 (job)
    NtClose (job);
}

静态 整数
__set_rlimit_as (无符号 长整型 new_as_limit)
{
  LONG new_as_id = 0;
  UNICODE_STRING uname;
  WCHAR jobname[32];
  OBJECT_ATTRIBUTES attr;
  NTSTATUS status = STATUS_SUCCESS;
  HANDLE job = NULL;
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION jobinfo = { 0 };

  /* If we already have a limit, we must not change it because that
     would potentially influence already running child processes.
     Just try to create another, nested job. */
  当 (new_as_id == 0)
    new_as_id = InterlockedIncrement (&job_serial_number);
  RtlInitUnicodeString (&uname,
			job_shared_name (jobname, new_as_id));
  InitializeObjectAttributes (&attr, &uname, 0,
			      get_session_parent_dir (), NULL);
  status = NtCreateJobObject (&job, JOB_OBJECT_ALL_ACCESS, &attr);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      返回 -1;
    }
  jobinfo.BasicLimitInformation.LimitFlags
    = JOB_OBJECT_LIMIT_PROCESS_MEMORY;
  /* Per Linux man page, round down to system pagesize. */
  jobinfo.ProcessMemoryLimit
    = rounddown (new_as_limit, wincap.allocation_granularity ());
  status = NtSetInformationJobObject (job,
				JobObjectExtendedLimitInformation,
				&jobinfo, 大小 jobinfo);
  /* If creating the job and setting up the job limits succeeded,
     try to add the process to the job.  This must be the last step,
     otherwise we couldn't remove the job if anything failed. */
  如果 (NT_SUCCESS (status))
    status = NtAssignProcessToJobObject (job, NtCurrentProcess ());
  NtClose (job);
  如果 (!NT_SUCCESS (status))
    {
      __seterrno_from_nt_status (status);
      返回 -1;
    }
  cygheap->rlim_as_id = new_as_id;
  返回 0;
}

外部 "C" 整数
getrlimit (整数 resource, 结构体 rlimit *rlp)
{
  __try
    {
      rlp->rlim_cur = RLIM_INFINITY;
      rlp->rlim_max = RLIM_INFINITY;

      开关 (resource)
	{
	情况 RLIMIT_CPU:
	情况 RLIMIT_FSIZE:
	情况 RLIMIT_DATA:
	  中断;
	情况 RLIMIT_AS:
	  __get_rlimit_as (rlp);
	  中断;
	情况 RLIMIT_STACK:
	  __get_rlimit_stack (rlp);
	  中断;
	情况 RLIMIT_NOFILE:
	  rlp->rlim_cur = rlp->rlim_max = OPEN_MAX;
	  中断;
	情况 RLIMIT_CORE:
	  rlp->rlim_cur = cygheap->rlim_core;
	  中断;
	默认:
	  set_errno (EINVAL);
	  __leave;
	}
      返回 0;
    }
  __except (EFAULT) {}
  __endtry
  返回 -1;
}

外部 "C" 整数
setrlimit (整数 resource, 常量 结构体 rlimit *rlp)
{
  结构体 rlimit oldlimits;

  /* Check if the request is to actually change the resource settings.
     If it does not result in a change, take no action and do not fail. */
  如果 (getrlimit (resource, &oldlimits) < 0)
    返回 -1;

  __try
    {
      如果 (oldlimits.rlim_cur == rlp->rlim_cur &&
	  oldlimits.rlim_max == rlp->rlim_max)
	/* No change in resource requirements, succeed immediately */
	返回 0;

      如果 (rlp->rlim_cur > rlp->rlim_max)
	{
	  set_errno (EINVAL);
	  __leave;
	}

      如果 (rlp->rlim_cur > oldlimits.rlim_max)
	{
	  set_errno (EPERM);
	  __leave;
	}

      开关 (resource)
	{
	情况 RLIMIT_AS:
	  如果 (rlp->rlim_cur != RLIM_INFINITY)
	    返回 __set_rlimit_as (rlp->rlim_cur);
	  中断;
	情况 RLIMIT_CORE:
	  cygheap->rlim_core = rlp->rlim_cur;
	  中断;
	情况 RLIMIT_NOFILE:
	  如果 (rlp->rlim_cur != RLIM_INFINITY)
	    返回 setdtablesize (rlp->rlim_cur);
	  中断;
	情况 RLIMIT_STACK:
	  __set_rlimit_stack (rlp);
	  中断;
	默认:
	  set_errno (EINVAL);
	  __leave;
	}
      返回 0;
    }
  __except (EFAULT)
  __endtry
  返回 -1;
}
