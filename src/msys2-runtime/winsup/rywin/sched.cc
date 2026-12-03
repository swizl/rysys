/* sched.cc: scheduler interface for Cygwin

   Written by Robert Collins <rbtcollins@hotmail.com>

   This file is part of Cygwin.

   This software is a copyrighted work licensed under the terms of the
   Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
   details. */

#include "winsup.h"
#include "miscfuncs.h"
#include "cygerrno.h"
#include "pinfo.h"
#include "clock.h"
/* for getpid */
#include <unistd.h>
#include <sys/param.h>
#include "registry.h"

/* Win32 priority to UNIX priority Mapping. */

外部 "C"
{

/* We support prio values from 1 to 32.  This is marginally in line with Linux
   (1 - 99) and matches the POSIX requirement to support at least 32 priority
   values. */

/* max priority for policy */
整数
sched_get_priority_max (整数 policy)
{
  开关 (policy)
    {
    情况 SCHED_OTHER:
    情况 SCHED_BATCH:
    情况 SCHED_IDLE:
      返回 0;
    情况 SCHED_FIFO:
    情况 SCHED_RR:
      返回 32;
    }
  set_errno (EINVAL);
  返回 -1;
}

/* min priority for policy */
整数
sched_get_priority_min (整数 policy)
{
  开关 (policy)
    {
    情况 SCHED_OTHER:
    情况 SCHED_BATCH:
    情况 SCHED_IDLE:
      返回 0;
    情况 SCHED_FIFO:
    情况 SCHED_RR:
      返回 1;
    }
  set_errno (EINVAL);
  返回 -1;
}

/* Check a scheduler parameter struct for valid settings */
布尔类型
valid_sched_parameters (常量 结构体 sched_param *param)
{
  返回 param->sched_priority >= 1 && param->sched_priority <= 32;
}

/* get sched params for process

   Note, we're never returning EPERM, always ESRCH. This is by design.
   Walking the pid values is a known hole in some OSes. */
整数
sched_getparam (pid_t pid, 结构体 sched_param *param)
{
  pid_t localpid;
  如果 (!param || pid < 0)
    {
      set_errno (EINVAL);
      返回 -1;
    }

  localpid = pid ? pid : getpid ();

  DWORD pclass;
  HANDLE process;
  pinfo p (localpid);

  /* get the class */
  如果 (!p)
    {
      set_errno (ESRCH);
      返回 -1;
    }

  如果 (p->sched_policy == SCHED_OTHER || p->sched_policy == SCHED_BATCH
      || p->sched_policy == SCHED_IDLE)
    {
      /* No realtime policy. */
      param->sched_priority = 0;
      返回 0;
    }

  process = OpenProcess (PROCESS_QUERY_LIMITED_INFORMATION, FALSE,
			 p->dwProcessId);
  如果 (!process)
    {
      set_errno (ESRCH);
      返回 -1;
    }
  pclass = GetPriorityClass (process);
  CloseHandle (process);
  如果 (!pclass)
    {
      set_errno (ESRCH);
      返回 -1;
    }
  /* calculate the unix priority. */
  param->sched_priority = winprio_to_schedprio (pclass);
  返回 0;
}

/* get the scheduler for pid
*/
整数
sched_getscheduler (pid_t pid)
{
  如果 (pid < 0)
    {
      set_errno (EINVAL);
      返回 -1;
    }
  pinfo p (pid ? pid : getpid ());
  如果 (!p)
    {
      set_errno (ESRCH);
      返回 -1;
    }
  返回 p->sched_policy | (p->sched_reset_on_fork ? SCHED_RESET_ON_FORK : 0);
}

/* get the time quantum for pid */
整数
sched_rr_get_interval (pid_t pid, 结构体 timespec *interval)
{
  静态 常量 字符 quantable[2][2][3] =
    {{{12, 24, 36}, { 6, 12, 18}},
     {{36, 36, 36}, {18, 18, 18}}};
  /* FIXME: Clocktickinterval can be 15 ms for multi-processor system. */
  静态 常量 整数 clocktickinterval = 10;
  静态 常量 整数 quantapertick = 3;

  HWND forwin;
  DWORD forprocid;
  DWORD vfindex, slindex, qindex, prisep;
  长整型 nsec;

  forwin = GetForegroundWindow ();
  如果 (!forwin)
    GetWindowThreadProcessId (forwin, &forprocid);
  否则
    forprocid = 0;

  reg_key reg (HKEY_LOCAL_MACHINE, KEY_READ, L"SYSTEM", L"CurrentControlSet",
	       L"Control", L"PriorityControl", NULL);
  如果 (reg.error ())
    {
      set_errno (ESRCH);
      返回 -1;
    }
  prisep = reg.get_dword (L"Win32PrioritySeparation", 2);
  pinfo pi (pid ? pid : myself->pid);
  如果 (!pi)
    {
      set_errno (ESRCH);
      返回 -1;
    }

  如果 (pi->dwProcessId == forprocid)
    {
      qindex = prisep & 3;
      qindex = qindex == 3 ? 2 : qindex;
    }
  否则
    qindex = 0;
  vfindex = ((prisep >> 2) & 3) % 3;
  如果 (vfindex == 0)
    vfindex = wincap.is_server () || (prisep & 3) == 0 ? 1 : 0;
  否则
    vfindex -= 1;
  slindex = ((prisep >> 4) & 3) % 3;
  如果 (slindex == 0)
    slindex = wincap.is_server () ? 1 : 0;
  否则
    slindex -= 1;

  nsec = quantable[vfindex][slindex][qindex] / quantapertick
	 * clocktickinterval * (NSPERSEC / MSPERSEC);
  interval->tv_sec = nsec / NSPERSEC;
  interval->tv_nsec = nsec % NSPERSEC;

  返回 0;
}

/* set the scheduling parameters */
静态 整数
sched_setparam_pinfo (pinfo & p, 常量 结构体 sched_param *param)
{
  整数 pri = param->sched_priority;

  /* calculate our desired priority class.  We only reserve a small area
     (31/32) for realtime priority. */
  DWORD pclass;
  布尔类型 batch = (p->sched_policy == SCHED_BATCH);
  如果 ((p->sched_policy == SCHED_OTHER || batch) && pri == 0)
    /* No realtime policy, reapply the nice value. */
    pclass = nice_to_winprio (p->nice, batch);
  否则 如果 (p->sched_policy == SCHED_IDLE && pri == 0)
    /* Idle policy, ignore the nice value. */
    pclass = IDLE_PRIORITY_CLASS;
  否则 如果 ((p->sched_policy == SCHED_FIFO || p->sched_policy == SCHED_RR)
           && valid_sched_parameters (param))
    /* Realtime policy, apply requested priority. */
    pclass = schedprio_to_winprio (param->sched_priority);
  否则
    {
      set_errno (EINVAL);
      返回 -1;
    }
  HANDLE process = OpenProcess (PROCESS_SET_INFORMATION |
				PROCESS_QUERY_LIMITED_INFORMATION,
				FALSE, p->dwProcessId);
  如果 (!process)
    {
      set_errno (ESRCH);
      返回 -1;
    }
  如果 (!set_and_check_winprio (process, pclass))
    {
      CloseHandle (process);
      set_errno (EPERM);
      返回 -1;
    }
  CloseHandle (process);

  返回 0;
}

整数
sched_setparam (pid_t pid, 常量 结构体 sched_param *param)
{
  如果 (!(pid >= 0 && param && (param->sched_priority == 0 ||
      valid_sched_parameters(param))))
    {
      set_errno (EINVAL);
      返回 -1;
    }

  pinfo p (pid ? pid : getpid ());
  如果 (!p)
    {
      set_errno (ESRCH);
      返回 -1;
    }

  返回 sched_setparam_pinfo (p, param);
}

/* POSIX thread priorities loosely compare to Windows thread base priorities.

   Base priority is a function of process priority class and thread priority.
   https://msdn.microsoft.com/en-us/library/windows/desktop/ms685100%28v=vs.85%29.aspx

   Note 1:

     We deliberately handle the REALTIME prority class the same as the HIGH
     priority class.  Realtime has it's own range from 16 to 31 so half the
     arena is reserved for REALTIME.  The problem is that this isn't visible
     nor expected in the POSIX scenario.  Therefore we hide this here and
     fold REALTIME into HIGH.

   Note 2:

     sched_get_thread_priority is only called internally and only for threads
     of the current process, with no good reason for the caller to fail.
     Therefore it never returns an error but a valid priority (base value
     equivalent to process priority class + THREAD_PRIORITY_NORMAL...

   Note 3:

     ...multiplied by 2 to stretch the priorities over the entire range 1 - 32.
*/

静态 整数
sched_base_prio_from_win_prio_class (DWORD pclass)
{
  整数 base;

  开关 (pclass)
    {
    情况 IDLE_PRIORITY_CLASS:
      base = 4;
      中断;
    情况 BELOW_NORMAL_PRIORITY_CLASS:
      base = 6;
      中断;
    情况 NORMAL_PRIORITY_CLASS:
    默认:
      base = 8;
      中断;
    情况 ABOVE_NORMAL_PRIORITY_CLASS:
      base = 10;
      中断;
    情况 HIGH_PRIORITY_CLASS:
    情况 REALTIME_PRIORITY_CLASS: /* See above note 1 */
      base = 13;
      中断;
    }
  返回 base;
}

整数
sched_get_thread_priority (HANDLE thread)
{
  整数 tprio;
  DWORD pclass;
  整数 priority;

  tprio = GetThreadPriority (thread);
  pclass = GetPriorityClass (GetCurrentProcess ());
  开关 (tprio)
    {
    情况 THREAD_PRIORITY_ERROR_RETURN:
      priority = sched_base_prio_from_win_prio_class (pclass);
      中断;
    情况 THREAD_PRIORITY_IDLE:
      priority = 1;
      中断;
    情况 THREAD_PRIORITY_TIME_CRITICAL:
      priority = 15;
      中断;
    默认:
      priority = tprio + sched_base_prio_from_win_prio_class (pclass);
      中断;
    }
  返回 priority << 1; /* See above note 3 */
}

整数
sched_set_thread_priority (HANDLE thread, 整数 priority)
{
  DWORD pclass;
  整数 tprio;

  pclass = GetPriorityClass (GetCurrentProcess ());
  如果 (!pclass)
    返回 EPERM;
  如果 (priority < 1 || priority > 32)
    返回 EINVAL;

  priority >>= 1; /* See above note 3 */
  如果 (priority < 1)
    priority = 1;
  否则 如果 (priority > 15)
    priority = 15;

  如果 (priority == 1)
    tprio = THREAD_PRIORITY_IDLE;
  否则 如果 (priority == 15)
    tprio = THREAD_PRIORITY_TIME_CRITICAL;
  否则
    {
      tprio = priority - sched_base_prio_from_win_prio_class (pclass);
      /* Intermediate values only allowed in REALTIME_PRIORITY_CLASS. */
      如果 (pclass != REALTIME_PRIORITY_CLASS)
	{
	  如果 (tprio < THREAD_PRIORITY_LOWEST)
	    tprio = THREAD_PRIORITY_LOWEST;
	  否则 如果 (tprio > THREAD_PRIORITY_HIGHEST)
	    tprio = THREAD_PRIORITY_HIGHEST;
	}
    }
  如果 (!SetThreadPriority (thread, tprio))
    /* invalid handle, no access are the only expected errors. */
    返回 EPERM;
  返回 0;
}

/* set the scheduler */
整数
sched_setscheduler (pid_t pid, 整数 policy,
		    常量 结构体 sched_param *param)
{
  整数 new_policy = policy & ~SCHED_RESET_ON_FORK;
  如果 (!(pid >= 0 && param &&
      (((new_policy == SCHED_OTHER || new_policy == SCHED_BATCH
      || new_policy == SCHED_IDLE) && param->sched_priority == 0)
      || ((new_policy == SCHED_FIFO || new_policy == SCHED_RR)
      && valid_sched_parameters(param)))))
    {
      set_errno (EINVAL);
      返回 -1;
    }

  pinfo p ((pid ? pid : getpid ()), PID_MAP_RW);
  如果 (!p)
    {
      set_errno (ESRCH);
      返回 -1;
    }

  整数 prev_policy = p->sched_policy;
  p->sched_policy = new_policy;
  如果 (sched_setparam_pinfo (p, param))
    {
      p->sched_policy = prev_policy;
      返回 -1;
    }

  p->sched_reset_on_fork = !!(policy & SCHED_RESET_ON_FORK);
  返回 0;
}

/* yield the cpu */
整数
sched_yield ()
{
  SwitchToThread ();
  返回 0;
}

整数
sched_getcpu ()
{
  PROCESSOR_NUMBER pnum;

  GetCurrentProcessorNumberEx (&pnum);
  返回 pnum.Group * __get_cpus_per_group () + pnum.Number;
}

/* construct an affinity mask with just the 'count' lower-order bits set */
静态 __cpu_mask
groupmask (整数 count)
{
  如果 (count >= (整数) (NBBY * 大小 (__cpu_mask)))
    返回 ~(__cpu_mask) 0;
  否则
    返回 ((__cpu_mask) 1 << count) - 1;
}

/* return the affinity mask of the indicated group from the given cpu set */
静态 __cpu_mask
getgroup (size_t sizeof_set, 常量 cpu_set_t *set, 整数 groupnum)
{
  整数 groupsize = __get_cpus_per_group ();
  整数 bitindex = groupnum * groupsize;

  整数 setsize = NBBY * sizeof_set; // bit size of whole cpu set
  如果 (bitindex + groupsize > setsize)
    返回 (__cpu_mask) 0;

  整数 wordsize = NBBY * 大小 (cpu_set_t);
  整数 wordindex = bitindex / wordsize;

  __cpu_mask result = set->__bits[wordindex];
  整数 offset = bitindex % wordsize;
  如果 (offset)
    {
      result >>= offset;
      offset = wordsize - offset;
    }
  否则
    offset = wordsize;

  如果 (offset < groupsize)
    result |= (set->__bits[wordindex + 1] << offset);
  如果 (groupsize < wordsize)
    result &= groupmask (groupsize);

  返回 result;
}

/* set the given affinity mask for indicated group within the given cpu set */
静态 __cpu_mask
setgroup (size_t sizeof_set, cpu_set_t *set, 整数 groupnum, __cpu_mask aff)
{
  整数 groupsize = __get_cpus_per_group ();
  整数 bitindex = groupnum * groupsize;

  整数 setsize = NBBY * sizeof_set; // bit size of whole cpu set
  如果 (bitindex + groupsize > setsize)
    返回 (__cpu_mask) 0;

  整数 wordsize = NBBY * 大小 (cpu_set_t);
  整数 wordindex = bitindex / wordsize;
  整数 offset = bitindex % wordsize;
  __cpu_mask mask = groupmask (groupsize);
  aff &= mask;

  set->__bits[wordindex] &= ~(mask << offset);
  set->__bits[wordindex] |= aff << offset;

  如果 ((bitindex + groupsize - 1) / wordsize != wordindex)
    {
      offset = wordsize - offset;
      set->__bits[wordindex + 1] &= ~(mask >> offset);
      set->__bits[wordindex + 1] |= aff >> offset;
    }

  返回 aff;
}

/* figure out which processor group the set bits indicate; can only be one */
静态 整数
whichgroup (size_t sizeof_set, 常量 cpu_set_t *set)
{
  整数 res = -1;
  整数 maxgroup = min (__get_group_count (),
                      (NBBY * sizeof_set) / __get_cpus_per_group ());

  循环 (整数 i = 0; i < maxgroup; ++i)
    如果 (getgroup (sizeof_set, set, i))
      {
	如果 (res >= 0)
	  返回 -1; // error return if more than one group indicated
	否则
	  res = i; // remember first group found
      }

  返回 res;
}

整数
sched_get_thread_affinity (HANDLE thread, size_t sizeof_set, cpu_set_t *set)
{
  GROUP_AFFINITY ga;
  整数 status = 0;

  如果 (thread)
    {
      memset (set, 0, sizeof_set);
      如果 (!GetThreadGroupAffinity (thread, &ga))
	{
	  status = geterrno_from_win_error (GetLastError (), EPERM);
	  跳转 done;
	}
      setgroup (sizeof_set, set, ga.Group, ga.Mask);
    }
  否则
    status = ESRCH;

done:
  返回 status;
}

整数
__sched_getaffinity_sys (pid_t pid, size_t sizeof_set, cpu_set_t *set)
{
  /* Emulate Linux raw sched_getaffinity syscall for benefit of taskset(1) */
  HANDLE process = 0;
  整数 status = 0;

  pinfo p (pid ? pid : getpid ());
  如果 (p)
    {
      process = pid && pid != myself->pid ?
                OpenProcess (PROCESS_QUERY_LIMITED_INFORMATION, FALSE,
                             p->dwProcessId) : GetCurrentProcess ();
      KAFFINITY procmask;
      KAFFINITY sysmask;
      USHORT groupcount = __CPU_GROUPMAX;
      USHORT grouparray[__CPU_GROUPMAX];

      如果 (!GetProcessAffinityMask (process, &procmask, &sysmask))
        {
          status = geterrno_from_win_error (GetLastError (), EPERM);
          跳转 done;
        }
      memset (set, 0, sizeof_set);
      如果 (!GetProcessGroupAffinity (process, &groupcount, grouparray))
	{
	  status = geterrno_from_win_error (GetLastError (), EPERM);
	  跳转 done;
	}

      KAFFINITY fullmask = groupmask (__get_cpus_per_group ());
      /* if process is multi-group, we don't have processor visibility. */
      /*TODO We could provide the missing Windows visibility by book-keeping
        each thread's current group and mask in our thread overhead, updating
        them on sched_set_thread_affinity() calls. We could then assemble the
        total mask here by looping through all threads. */
      如果 (groupcount > 1)
	procmask = fullmask;
      循环 (整数 i = 0; i < groupcount; i++)
	setgroup (sizeof_set, set, grouparray[i], fullmask & procmask);
    }
  否则
    status = ESRCH;

done:
  如果 (process && process != GetCurrentProcess ())
    CloseHandle (process);

  如果 (status)
    {
      set_errno (status);
      返回 -1;
    }

  /* On successful return, we would ordinarily return 0, but instead we
     emulate the behavior of the raw sched_getaffinity syscall on Linux. */
  返回 min (sizeof_set, 大小 (cpu_set_t));
}

整数
sched_getaffinity (pid_t pid, size_t sizeof_set, cpu_set_t *set)
{
  /* Emulate the Linux glibc interface of sched_getaffinity() by calling
     the raw syscall emulation and mapping positive results to 0. */
  整数 status = __sched_getaffinity_sys (pid, sizeof_set, set);
  返回 status > 0 ? 0 : status;
}

整数
sched_set_thread_affinity (HANDLE thread, size_t sizeof_set, 常量 cpu_set_t *set)
{
  GROUP_AFFINITY ga;
  整数 group = whichgroup (sizeof_set, set);
  整数 status = 0;

  如果 (thread)
    {
      如果 (group < 0)
	{
	  status = EINVAL;
	  跳转 done;
	}
      memset (&ga, 0, 大小 (ga));
      ga.Mask = getgroup (sizeof_set, set, group);
      ga.Group = group;
      如果 (!SetThreadGroupAffinity (thread, &ga, NULL))
	{
	  status = geterrno_from_win_error (GetLastError (), EPERM);
	  跳转 done;
	}
    }
  否则
    status = ESRCH;

done:
  返回 status;
}

整数
sched_setaffinity (pid_t pid, size_t sizeof_set, 常量 cpu_set_t *set)
{
  USHORT groupcount = __CPU_GROUPMAX;
  USHORT grouparray[__CPU_GROUPMAX];
  整数 group = whichgroup (sizeof_set, set);
  HANDLE process = 0;
  整数 status = 0;

  pinfo p (pid ? pid : getpid ());
  如果 (p)
    {
      process = pid && pid != myself->pid ?
		OpenProcess (PROCESS_SET_INFORMATION |
			     PROCESS_QUERY_LIMITED_INFORMATION, FALSE,
			     p->dwProcessId) : GetCurrentProcess ();
      如果 (!GetProcessGroupAffinity (process, &groupcount, grouparray))
	{
	  status = geterrno_from_win_error (GetLastError (), EPERM);
	  跳转 done;
	}
      如果 (group < 0)
	{
	  status = EINVAL;
	  跳转 done;
	}
      如果 (groupcount == 1 && grouparray[0] == group)
	{
	  如果 (!SetProcessAffinityMask (process, getgroup (sizeof_set, set, group)))
	    status = geterrno_from_win_error (GetLastError (), EPERM);
	  跳转 done;
	}

      /* If we get here, the user is trying to add the process to another
	 group or move it from current group to another group.  These ops
	 are not allowed by Windows.  One has to move one or more of the
	 process' threads to the new group(s) one by one.  Here, we bail.
      */
      status = EINVAL;
      跳转 done;
    }
  否则
    status = ESRCH;

done:
  如果 (process && process != GetCurrentProcess ())
    CloseHandle (process);

  如果 (status)
    {
      set_errno (status);
      返回 -1;
    }

  返回 0;
}

cpu_set_t *
__cpuset_alloc (整数 num)
{
  返回 (cpu_set_t *) malloc (CPU_ALLOC_SIZE(num));
}

空
__cpuset_free (cpu_set_t *set)
{
  free (set);
}

EXPORT_ALIAS (sched_yield, pthread_yield)
} /* extern C */
