/*
 *
 *     This program is free software; you can redistribute it and/or modify
 *     it under the terms of the GNU General Public License as published by
 *     the Free Software Foundation; either version 2 of the License, or
 *     (at your option) any later version.
 *
 *     A copy of the GNU General Public License can be found at
 *     http://www.gnu.org/
 *
 * Written by DJ Delorie <dj@redhat.com>
 *
 */

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <fcntl.h>
#include <time.h>
#include <ctype.h>
#include <windows.h>
#include <getopt.h>
#include <rywin/version.h>

静态 字符 *prog_name;

静态 结构体 option longopts[] =
{
  {"console-trace", no_argument, NULL, 'c' },
  {"disable", no_argument, NULL, 'd' },
  {"enable", no_argument, NULL, 'e' },
  {"help", no_argument, NULL, 'h' },
  {"dll", no_argument, NULL, 'l' },
  {"sub-threads", no_argument, NULL, 's' },
  {"trace-eip", no_argument, NULL, 't' },
  {"verbose", no_argument, NULL, 'v' },
  {"version", no_argument, NULL, 'V' },
  {NULL, 0, NULL, 0}
};

静态 字符 opts[] = "+cdehlstvV";

#ifdef __x86_64__
#define KERNEL_ADDR 0x00007FF000000000
#define CONTEXT_SP Rsp
#define CONTEXT_IP Rip
类型定义 DWORD64 CONTEXT_REG;
#define CONTEXT_REG_FMT "%016llx"
#define ADDR_SSCANF_FMT "%lli"
#else
#error unimplemented for this target
#endif

#define TRACE_SSP 0

#define VERBOSE	1
#define TIMES	1000

/* from winsup/cygwin/gmon.h */
结构体 gmonhdr {
	size_t	lpc;		/* base pc address of sample buffer */
	size_t	hpc;		/* max pc address of sampled buffer */
	整数	ncnt;		/* size of sample buffer (plus this header) */
	整数	version;	/* version number */
	整数	profrate;	/* profiling clock rate */
	整数	spare[3];	/* reserved */
};

结构体 rawarc {
	size_t from_pc;
	size_t to_pc;
	长整型 count;
};

#define GMONVERSION	0x00051879
#define HISTCOUNTER unsigned short

类型定义 结构体 {
  CONTEXT_REG base_address;
  整数 pcount;
  整数 scount;
  字符 *name;
} DllInfo;

类型定义 结构体 {
  CONTEXT_REG address;
  无符号 字符 real_byte;
} PendingBreakpoints;

CONTEXT_REG low_pc, high_pc=0;
CONTEXT_REG last_pc=0, pc, last_sp=0, sp;
整数 total_cycles, count;
HANDLE hProcess;
PROCESS_INFORMATION procinfo;
STARTUPINFO startup;
CONTEXT context;
HISTCOUNTER *hits=0;
结构体 gmonhdr hdr;
整数 running = 1, profiling = 1;
字符 dll_name[1024], *dll_ptr, *cp;
无符号 opcode_count = 0;

整数 stepping_enabled = 1;
整数 tracing_enabled = 0;
整数 trace_console = 0;
整数 trace_all_threads = 0;
整数 dll_counts = 0;
整数 verbose = 0;

#define MAXTHREADS 100
DWORD active_thread_ids[MAXTHREADS];
HANDLE active_threads[MAXTHREADS];
整数 thread_step_flags[MAXTHREADS];
CONTEXT_REG thread_return_address[MAXTHREADS];
整数 num_active_threads = 0;
整数 suspended_count=0;

#define MAXDLLS 100
DllInfo dll_info[MAXDLLS];
整数 num_dlls=0;

#define MAXPENDS 100
PendingBreakpoints pending_breakpoints[MAXPENDS];
整数 num_breakpoints=0;

静态 空
添加断点 (CONTEXT_REG address)
{
  整数 i;
  SIZE_T rv;
  静态 字符 int3[] = { 0xcc };
  循环 (i=0; i<num_breakpoints; i++)
    {
      如果 (pending_breakpoints[i].address == address)
	返回;
      如果 (pending_breakpoints[i].address == 0)
	中断;
    }
  如果 (i == MAXPENDS)
    返回;
  pending_breakpoints[i].address = address;
  ReadProcessMemory (hProcess,
		     (空 *)address,
		     &(pending_breakpoints[i].real_byte),
		     1, &rv);

  WriteProcessMemory (hProcess,
		      (空 *)address,
		      (LPVOID)int3, 1, &rv);
  如果 (i >= num_breakpoints)
    num_breakpoints = i+1;
}

静态 整数
移除断点 (CONTEXT_REG address)
{
  整数 i;
  SIZE_T rv;
  循环 (i=0; i<num_breakpoints; i++)
    {
      如果 (pending_breakpoints[i].address == address)
	{
	  pending_breakpoints[i].address = 0;
	  WriteProcessMemory (hProcess,
			      (空 *)address,
			      &(pending_breakpoints[i].real_byte),
			      1, &rv);
	  返回 1;
	}
    }
  返回 0;
}

静态 HANDLE
查找线程编号 (DWORD threadId, 整数 *tix)
{
  整数 i;

  如果 (tix)
    *tix = 0;

  循环 (i=0; i<num_active_threads; i++)
    如果 (active_thread_ids[i] == threadId)
      {
	如果 (tix)
	  *tix = i;
	返回 active_threads[i];
      }
  返回 0;
}

静态 空
设置单步线程 (整数 threadId, 整数 trace)
{
  整数 rv, tix;
  HANDLE thread = 查找线程编号 (threadId, &tix);

  rv = GetThreadContext (thread, &context);
  如果 (rv != -1)
    {
      thread_step_flags[tix] = trace;
      如果 (trace)
	context.EFlags |= 0x100; /* TRAP (single step) flag */
      否则
	context.EFlags &= ~0x100; /* TRAP (single step) flag */
      SetThreadContext (thread, &context);
    }
}

静态 空
设置单步 ()
{
  整数 i, s;
  循环 (i=0; i<num_active_threads; i++)
    {
      GetThreadContext (active_threads[i], &context);
      s = context.EFlags & 0x0100;
      如果 (!s && thread_step_flags[i])
	{
	  设置单步线程 (active_thread_ids[i], 1);
	}
    }
}

静态 整数
动态库排序 (常量 空 *va, 常量 空 *vb)
{
  DllInfo *a = (DllInfo *)va;
  DllInfo *b = (DllInfo *)vb;
  如果 (a->base_address < b->base_address)
    返回 -1;
  返回 1;
}

静态 字符 *
地址转库名 (CONTEXT_REG addr)
{
  整数 i;
  循环 (i=num_dlls-1; i>=0; i--)
    {
      如果 (dll_info[i].base_address < addr)
	{
	  返回 dll_info[i].name;
	}
    }
  返回 (字符 *)"";
}

静态 空
转储寄存器 (HANDLE thread)
{
  context.ContextFlags = CONTEXT_FULL;
  GetThreadContext (thread, &context);
#ifdef __x86_64__
  printf ("eax %016llx ebx %016llx ecx %016llx edx %016llx eip\n",
	  context.Rax, context.Rbx, context.Rcx, context.Rdx);
  printf ("esi %016llx edi %016llx ebp %016llx esp %016llx %016llx\n",
	  context.Rsi, context.Rdi, context.Rbp, context.Rsp, context.Rip);
#else
#error unimplemented for this target
#endif
}

类型定义 结构体 Edge {
  结构体 Edge *next;
  结构体 rawarc rawarc;
} Edge;

Edge *edges[4096];

空
记录调用边 (CONTEXT_REG from_pc, CONTEXT_REG to_pc)
{
  Edge *e;
  无符号 整数 h = ((from_pc + to_pc)>>4) & 4095;
  循环 (e=edges[h]; e; e=e->next)
    如果 (e->rawarc.from_pc == from_pc && e->rawarc.to_pc == to_pc)
      中断;
  如果 (!e)
    {
      e = (Edge *)malloc (大小 (Edge));
      e->next = edges[h];
      edges[h] = e;
      e->rawarc.from_pc = from_pc;
      e->rawarc.to_pc = to_pc;
      e->rawarc.count = 0;
    }
  e->rawarc.count++;
}

空
写出调用边 (FILE *f)
{
  整数 h;
  Edge *e;
  循环 (h=0; h<4096; h++)
    循环 (e=edges[h]; e; e=e->next)
      fwrite (&(e->rawarc), 1, 大小 (结构体 rawarc), f);
}

字符 *
宽串复制 (字符 *cp)
{
  无符号 短整型 *s = (无符号 短整型 *)cp;
  整数 len;
  字符 *rv;
  循环 (len=0; s[len]; len++);
  rv = (字符 *)malloc (len+1);
  循环 (len=0; s[len]; len++)
    rv[len] = s[len];
  rv[len] = 0;
  返回 rv;
}

空
运行程序 (字符 *cmdline)
{
  FILE *tracefile = 0;
  整数 tix, i;
  HANDLE hThread;
  字符 *string;

  memset (&startup, 0, 大小 (startup));
  startup.cb = 大小 (startup);

  如果 (!CreateProcess (0, cmdline, 0, 0, 0,
		     CREATE_NEW_PROCESS_GROUP
		     | CREATE_SUSPENDED
		     | DEBUG_PROCESS
		     | DEBUG_ONLY_THIS_PROCESS,
		     0, 0, &startup, &procinfo))
    {
      fprintf (stderr, "Can't create process: error %u\n", (无符号 整数)GetLastError ());
      exit (1);
    }

  hProcess = procinfo.hProcess;
#if 0
  printf ("procinfo: %p %p %08x %08x\n",
	  hProcess, procinfo.hThread, (整数)procinfo.dwProcessId, (整数)procinfo.dwThreadId);
#endif

  active_threads[0] = procinfo.hThread;
  active_thread_ids[0] = procinfo.dwThreadId;
  thread_step_flags[0] = stepping_enabled;
  num_active_threads = 1;

  dll_info[0].base_address = 0;
  dll_info[0].pcount = 0;
  dll_info[0].scount = 0;
  dll_info[0].name = cmdline;
  num_dlls = 1;

  SetThreadPriority (procinfo.hThread, THREAD_PRIORITY_IDLE);

  context.ContextFlags = CONTEXT_FULL;

  ResumeThread (procinfo.hThread);

  total_cycles = 0;

  如果 (tracing_enabled)
    {
      tracefile = fopen ("trace.ssp", "w");
      如果 (!tracefile)
	{
	  tracing_enabled = 0;
	  perror ("trace.ssp");
	}
    }

  running = 1;
  当 (running)
    {
      整数 src, dest;
      SIZE_T rv;
      DEBUG_EVENT event;
      整数 contv = DBG_CONTINUE;

      event.dwDebugEventCode = -1;
      如果 (!WaitForDebugEvent (&event, INFINITE))
	{
	  printf ("idle...\n");
	}

      hThread = 查找线程编号 (event.dwThreadId, &tix);

#if 0
      printf ("DE: %p/%d %d %d ",
	      hThread, tix,
	      (整数)event.dwDebugEventCode, num_active_threads);
      循环 (src=0; src<num_active_threads; src++)
	{
	  整数 sc = SuspendThread (active_threads[src]);
	  整数 rv = GetThreadContext (active_threads[src], &context);
	  ResumeThread (active_threads[src]);
	  printf (" [%p," CONTEXT_REG_FMT ",%x]",
		  active_threads[src], context.CONTEXT_IP, (整数)active_thread_ids[src]);
	}
      printf ("\n");
#endif

      开关 (event.dwDebugEventCode)
	{

	情况 CREATE_PROCESS_DEBUG_EVENT:
	  中断;

	情况 CREATE_THREAD_DEBUG_EVENT:
	  如果 (verbose)
	    printf ("create thread %08x at " CONTEXT_REG_FMT " %s\n",
		    (整数)event.dwThreadId,
		    (CONTEXT_REG)event.u.CreateThread.lpStartAddress,
		    地址转库名 ((CONTEXT_REG)event.u.CreateThread.lpStartAddress));

	  active_thread_ids[num_active_threads] = event.dwThreadId;
	  active_threads[num_active_threads] = event.u.CreateThread.hThread;
	  thread_return_address[num_active_threads] = 0;
	  num_active_threads++;

	  如果 (trace_all_threads && stepping_enabled)
	    {
	      thread_step_flags[num_active_threads-1] = stepping_enabled;
	      添加断点 ((CONTEXT_REG)event.u.CreateThread.lpStartAddress);
	    }

	  中断;

	情况 EXIT_THREAD_DEBUG_EVENT:
	  如果 (verbose)
	    printf ("exit thread %08x, code=%d\n",
		    (整数)event.dwThreadId,
		    (整数)event.u.ExitThread.dwExitCode);

	  循环 (src=0, dest=0; src<num_active_threads; src++)
	    如果 (active_thread_ids[src] != event.dwThreadId)
	      {
		active_thread_ids[dest] = active_thread_ids[src];
		active_threads[dest] = active_threads[src];
		dest++;
	      }
	  num_active_threads = dest;
	  中断;

	情况 EXCEPTION_DEBUG_EVENT:
	  rv = GetThreadContext (hThread, &context);
	  开关 (event.u.Exception.ExceptionRecord.ExceptionCode)
	    {
	    情况 STATUS_BREAKPOINT:
	      如果 (移除断点 ((CONTEXT_REG)event.u.Exception.ExceptionRecord.ExceptionAddress))
		{
		  context.CONTEXT_IP --;
		  如果 (!rv)
		    SetThreadContext (hThread, &context);
		  如果 (ReadProcessMemory (hProcess, (空 *)context.CONTEXT_SP, &rv, 大小(rv), &rv))
		      thread_return_address[tix] = rv;
		}
	      设置单步线程 (event.dwThreadId, stepping_enabled);
	      属性 ((fallthrough));
	    情况 STATUS_SINGLE_STEP:
	      opcode_count++;
	      pc = (CONTEXT_REG)event.u.Exception.ExceptionRecord.ExceptionAddress;
	      sp = context.CONTEXT_SP;
	      如果 (tracing_enabled)
		fprintf (tracefile, CONTEXT_REG_FMT " %08x\n", pc, (整数)event.dwThreadId);
	      如果 (trace_console)
		{
		  printf ("%d " CONTEXT_REG_FMT "\n", tix, pc);
		  fflush (stdout);
		}

	      如果 (dll_counts)
		{
		  整数 i;
		  循环 (i=num_dlls-1; i>=0; i--)
		    {
		      如果 (dll_info[i].base_address < context.CONTEXT_IP)
			{
			  如果 (hThread == procinfo.hThread)
			    dll_info[i].pcount++;
			  否则
			    dll_info[i].scount++;
			  中断;
			}
		    }
		}

	      如果 (pc < last_pc || pc > last_pc+10)
		{
		  静态 整数 ncalls=0;
		  静态 整数 qq=0;
		  如果 (++qq % 100 == 0)
		    fprintf (stderr, " " CONTEXT_REG_FMT " %d %d \r",
			    pc, ncalls, opcode_count);

		  如果 (sp == last_sp-大小(CONTEXT_REG))
		    {
		      ncalls++;
		      记录调用边 (last_pc, pc);
		      如果 (last_pc < KERNEL_ADDR && pc > KERNEL_ADDR)
			{
#if 0
			  CONTEXT_REG retaddr;
			  SIZE_T rv;
			  ReadProcessMemory (hProcess,
					    (空 *)sp,
					    (LPVOID)&(retaddr),
					     大小(retaddr), &rv);
			  printf ("call last_pc = " CONTEXT_REG_FMT " pc = " CONTEXT_REG_FMT " rv = " CONTEXT_REG_FMT "\n",
				 last_pc, pc, retaddr);
			  /* experimental - try to skip kernel calls for speed */
			  添加断点 (retaddr);
			  设置单步线程 (event.dwThreadId, 0);
#endif
			}
		    }
		}

	      total_cycles++;
	      last_sp = sp;
	      last_pc = pc;
	      如果 (pc >= low_pc && pc < high_pc)
		hits[(pc - low_pc)/2] ++;
	      中断;
	    默认:
	      如果 (verbose)
		{
		  printf ("exception %d, ", (整数)event.u.Exception.dwFirstChance);
		  printf ("code: %x flags: %x\n",
			  (整数)event.u.Exception.ExceptionRecord.ExceptionCode,
			  (整数)event.u.Exception.ExceptionRecord.ExceptionFlags);
		  如果 (event.u.Exception.dwFirstChance == 1)
		    转储寄存器 (hThread);
		}
	      contv = DBG_EXCEPTION_NOT_HANDLED;
	      running = 0;
	      中断;
	    }

	  如果 (!rv)
	    {
	      如果 (pc == thread_return_address[tix])
		{
		  如果 (context.EFlags & 0x100)
		    {
		      context.EFlags &= ~0x100; /* TRAP (single step) flag */
		      SetThreadContext (hThread, &context);
		    }
		}
	      否则 如果 (stepping_enabled)
		{
		  如果 (!(context.EFlags & 0x100))
		    {
		      context.EFlags |= 0x100; /* TRAP (single step) flag */
		      SetThreadContext (hThread, &context);
		    }
		}
	    }
	  中断;

	情况 OUTPUT_DEBUG_STRING_EVENT:
	  string = (字符 *)malloc (event.u.DebugString.nDebugStringLength+1);
	  i = ReadProcessMemory (hProcess,
			    event.u.DebugString.lpDebugStringData,
			    (LPVOID)string,
			    event.u.DebugString.nDebugStringLength,
			    &rv);
	  如果 (!i)
	    {
	      printf ("error reading memory: %zu %u\n", (size_t)rv, (无符号 整数)GetLastError ());
	    }
	  如果 (verbose)
	    printf ("ODS: %p/%d \"%s\"\n",
		    hThread, tix, string);

	  如果 (strcmp (string, "ssp on") == 0)
	    {
	      stepping_enabled = 1;
	      设置单步线程 (event.dwThreadId, 1);
	    }

	  如果 (strcmp (string, "ssp off") == 0)
	    {
	      stepping_enabled = 0;
	      设置单步线程 (event.dwThreadId, 0);
	    }

	  中断;


	情况 LOAD_DLL_DEBUG_EVENT:
	  如果 (verbose)
	    printf ("load dll " CONTEXT_REG_FMT ":",
		    (CONTEXT_REG)event.u.LoadDll.lpBaseOfDll);

	  dll_ptr = (字符 *)"( u n k n o w n ) \0\0";
	  如果 (event.u.LoadDll.lpImageName)
	    {
	      空 *buf;
	      ReadProcessMemory (hProcess,
				event.u.LoadDll.lpImageName,
				(LPVOID)&buf,
				大小 (buf),
				&rv);
	      如果 (buf)
		{
		  ReadProcessMemory (hProcess,
				    buf,
				    (LPVOID)dll_name,
				    大小 (dll_name),
				    &rv);
		  dll_name[rv] = 0;
		  dll_ptr = dll_name;
		  循环 (cp=dll_name; *cp; cp++)
		    {
		      如果 (*cp == '\\' || *cp == '/')
			{
			  dll_ptr = cp+1;
			}
		      *cp = tolower ((无符号 字符) *cp);
		    }
		}
	    }


	  dll_info[num_dlls].base_address = (CONTEXT_REG)event.u.LoadDll.lpBaseOfDll;
	  dll_info[num_dlls].pcount = 0;
	  dll_info[num_dlls].scount = 0;
	  dll_info[num_dlls].name = 宽串复制 (dll_ptr);
	  如果 (verbose)
	    printf (" %s\n", dll_info[num_dlls].name);
	  num_dlls++;
	  qsort (dll_info, num_dlls, 大小 (DllInfo), 动态库排序);

	  中断;

	情况 UNLOAD_DLL_DEBUG_EVENT:
	  如果 (verbose)
	    printf ("unload dll\n");
	  中断;

	情况 EXIT_PROCESS_DEBUG_EVENT:
	  如果 (verbose)
	    printf ("process %08x %08x exit %d\n",
		    (整数)event.dwProcessId, (整数)event.dwThreadId,
		    (整数)event.u.ExitProcess.dwExitCode);

	  running = 0;
	  中断;
	}

      设置单步 ();
      ContinueDebugEvent (event.dwProcessId, event.dwThreadId, contv);
    }

  count = 0;
  循环 (pc=low_pc; pc<high_pc; pc+=2)
    {
      count += hits[(pc - low_pc)/2];
    }
  printf ("total cycles: %d, counted cycles: %d\n", total_cycles, count);

  如果 (tracing_enabled)
    fclose (tracefile);

}

静态 空 属性 ((不返回))
用法 (FILE * stream)
{
  fprintf (stream , ""
  "Usage: %s [options] low_pc high_pc command...\n"
  "\n"
  "Single-step profile COMMAND\n"
  "\n"
  " -c, --console-trace  trace every EIP value to the console. *Lots* slower.\n"
  " -d, --disable        disable single-stepping by default; use\n"
  "                      OutputDebugString (\"ssp on\") to enable stepping\n"
  " -e, --enable         enable single-stepping by default; use\n"
  "                      OutputDebugString (\"ssp off\") to disable stepping\n"
  " -h, --help           output usage information and exit\n"
  " -l, --dll            enable dll profiling.  A chart of relative DLL usage\n"
  "                      is produced after the run.\n"
  " -s, --sub-threads    trace sub-threads too.  Dangerous if you have\n"
  "                      race conditions.\n"
  " -t, --trace-eip      trace every EIP value to a file TRACE.SSP.  This\n"
  "                      gets big *fast*.\n"
  " -v, --verbose        output verbose messages about debug events.\n"
  " -V, --version        output version information and exit\n"
  "\n"
  "Example: %s 0x401000 0x403000 hello.exe\n"
  "\n"
  "", prog_name, prog_name);
  如果 (stream == stdout)
    fprintf (stream , ""
    "SSP - The Single Step Profiler\n"
    "\n"
    "Original Author:  DJ Delorie <dj@redhat.com>\n"
    "\n"
    "The SSP is a program that uses the Win32 debug API to run a program\n"
    "one ASM instruction at a time.  It records the location of each\n"
    "instruction used, how many times that instruction is used, and all\n"
    "function calls.  The results are saved in a format that is usable by\n"
    "the profiling program \"gprof\", although gprof will claim the values\n"
    "are seconds, they really are instruction counts.  More on that later.\n"
    "\n"
    "Because the SSP was originally designed to profile the cygwin DLL, it\n"
    "does not automatically select a block of code to report statistics on.\n"
    "You must specify the range of memory addresses to keep track of\n"
    "manually, but it's not hard to figure out what to specify.  Use the\n"
    "\"objdump\" program to determine the bounds of the target's \".text\"\n"
    "section.  Let's say we're profiling msys-2.0.dll.  Make sure you've\n"
    "built it with debug symbols (else gprof won't run) and run objdump\n"
    "like this:\n"
    "\n"
    "	objdump -h msys-2.0.dll\n"
    "\n"
    "It will print a report like this:\n"
    "\n"
    "msys-2.0.dll:     file format pei-i386\n"
    "\n"
    "Sections:\n"
    "Idx Name          Size      VMA       LMA       File off  Algn\n"
    "  0 .text         0007ea00  61001000  61001000  00000400  2**2\n"
    "                  CONTENTS, ALLOC, LOAD, READONLY, CODE, DATA\n"
    "  1 .data         00008000  61080000  61080000  0007ee00  2**2\n"
    "                  CONTENTS, ALLOC, LOAD, DATA\n"
    "  . . .\n"
    "\n"
    "The only information we're concerned with are the VMA of the .text\n"
    "section and the VMA of the section after it (sections are usually\n"
    "contiguous; you can also add the Size to the VMA to get the end\n"
    "address).  In this case, the VMA is 0x61001000 and the ending address\n"
    "is either 0x61080000 (start of .data method) or 0x0x6107fa00 (VMA+Size\n"
    "method).\n"
    "\n"
    "There are two basic ways to use SSP - either profiling a whole\n"
    "program, or selectively profiling parts of the program.\n"
    "\n"
    "To profile a whole program, just run ssp without options.  By default,\n"
    "it will step the whole program.  Here's a simple example, using the\n"
    "numbers above:\n"
    "\n"
    "	ssp 0x61001000 0x61080000 hello.exe\n"
    "\n"
    "This will step the whole program.  It will take at least 8 minutes on\n"
    "a PII/300 (yes, really).  When it's done, it will create a file called\n"
    "\"gmon.out\".  You can turn this data file into a readable report with\n"
    "gprof:\n"
    "\n"
    "	gprof -b msys-2.0.dll\n"
    "\n"
    "The \"-b\" means 'skip the help pages'.  You can omit this until you're\n"
    "familiar with the report layout.  The gprof documentation explains\n"
    "a lot about this report, but ssp changes a few things.  For example,\n"
    "the first part of the report reports the amount of time spent in each\n"
    "function, like this:\n"
    "\n"
    "Each sample counts as 0.01 seconds.\n"
    "  %%   cumulative   self              self     total\n"
    " time   seconds   seconds    calls  ms/call  ms/call  name\n"
    " 10.02    231.22    72.43       46  1574.57  1574.57  strcspn\n"
    "  7.95    288.70    57.48      130   442.15   442.15  strncasematch\n"
    "\n"
    "The \"seconds\" columns are really CPU opcodes, 1/100 second per opcode.\n"
    "So, \"231.22\" above means 23,122 opcodes.  The ms/call values are 10x\n"
    "too big; 1574.57 means 157.457 opcodes per call.  Similar adjustments\n"
    "need to be made for the \"self\" and \"children\" columns in the second\n"
    "part of the report.\n"
    "\n"
    "OK, so now we've got a huge report that took a long time to generate,\n"
    "and we've identified a spot we want to work on optimizing.  Let's say\n"
    "it's the time() function.  We can use SSP to selectively profile this\n"
    "function by using OutputDebugString() to control SSP from within the\n"
    "program.  Here's a sample program:\n"
    "\n"
    "	#include <windows.h>\n"
    "	main()\n"
    "	{\n"
    "	  time_t t;\n"
    "	  OutputDebugString(\"ssp on\");\n"
    "	  time(&t);\n"
    "	  OutputDebugString(\"ssp off\");\n"
    "	}\n"
    "\n"
    "Then, add the \"-d\" option to ssp to default to *disabling* profiling.\n"
    "The program will run at full speed until the first OutputDebugString,\n"
    "then step until the second.\n"
    "\n"
    "	ssp -d 0x61001000 0x61080000 hello.exe\n"
    "\n"
    "You can then use gprof (as usual) to see the performance profile for\n"
    "just that portion of the program's execution.\n"
    "\n"
    "There are many options to ssp.  Since step-profiling makes your\n"
    "program run about 1,000 times slower than normal, it's best to\n"
    "understand all the options so that you can narrow down the parts\n"
    "of your program you need to single-step.\n"
    "\n"
    "\"-v\" - verbose.  This prints messages about threads starting and\n"
    "stopping, OutputDebugString calls, DLLs loading, etc.\n"
    "\n"
    "\"-t\" and \"-c\" - tracing.  With -t, *every* step's address is written\n"
    "to the file \"trace.ssp\".  This can be used to help debug functions,\n"
    "since it can trace multiple threads.  Clever use of scripts can match\n"
    "addresses with disassembled opcodes if needed.  Warning: creates\n"
    "*huge* files, very quickly.  \"-c\" prints each address to the console,\n"
    "useful for debugging key chunks of assembler.\n"
    "Use \"addr2line -C -f -s -e foo.exe < trace.ssp > lines.ssp\" and then\n"
    "\"perl cvttrace\" to convert to symbolic traces.\n"
    "\n"
    "\"-s\" - subthreads.  Usually, you only need to trace the main thread,\n"
    "but sometimes you need to trace all threads, so this enables that.\n"
    "It's also needed when you want to profile a function that only a\n"
    "subthread calls.  However, using OutputDebugString automatically\n"
    "enables profiling on the thread that called it, not the main thread.\n"
    "\n"
    "\"-l\" - dll profiling.  Generates a pretty table of how much time was\n"
    "spent in each dll the program used.  No sense optimizing a function in\n"
    "your program if most of the time is spent in the DLL.\n"
    "\n"
    "Typically use the -v, -s, and -l options:\n"
    "\n"
    "	ssp -v -s -l -d 0x61001000 0x61080000 hello.exe\n"
    "\n");
  如果 (stream == stderr)
    fprintf (stream, "Try '%s --help' for more information.\n", prog_name);
  exit (stream == stderr ? 1 : 0);
}

静态 空
打印版本 ()
{
  printf ("ssp (cygwin) %d.%d.%d\n"
	  "Single-Step Profiler\n"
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
  整数 c, i;
  整数 total_pcount = 0, total_scount = 0;
  FILE *gmon;
  ssize_t range;

  setbuf (stdout, 0);

  prog_name = program_invocation_short_name;

  当 ((c = getopt_long (argc, argv, opts, longopts, NULL)) != EOF)
    开关 (c)
    {
      情况 'c':
	printf ("tracing *all* $eip to the console\n");
	trace_console = 1;
	中断;
      情况 'd':
	printf ("stepping disabled; enable via OutputDebugString (\"ssp on\")\n");
	stepping_enabled = 0;
	中断;
      情况 'e':
	printf ("stepping enabled; disable via OutputDebugString (\"ssp off\")\n");
	stepping_enabled = 1;
	中断;
      情况 'h':
	用法 (stdout);
      情况 'l':
	printf ("profiling dll usage\n");
	dll_counts = 1;
	中断;
      情况 's':
	printf ("tracing all sub-threads too, not just the main one\n");
	trace_all_threads = 1;
	中断;
      情况 't':
	printf ("tracing all $eip to trace.ssp\n");
	tracing_enabled = 1;
	中断;
      情况 'v':
	printf ("verbose messages enabled\n");
	verbose = 1;
	中断;
      情况 'V':
	打印版本 ();
	exit (0);
      默认:
	fprintf (stderr, "Try `%s --help' for more information.\n", prog_name);
	exit (1);
    }

  如果 ( (argc - optind) < 3 )
    用法 (stderr);
  sscanf (argv[optind++], ADDR_SSCANF_FMT, &low_pc);
  sscanf (argv[optind++], ADDR_SSCANF_FMT, &high_pc);

  range = high_pc - low_pc;
  如果 (range <= 0)
    {
      fprintf (stderr, "Hey, low_pc must be lower than high_pc\n");
      exit (1);
    }

  hits = (HISTCOUNTER *)malloc (range+4);
  如果 (!hits)
    {
      fprintf (stderr, "Ouch, malloc failed\n");
      exit (1);
    }
  memset (hits, 0, range+4);

  fprintf (stderr, "prun: [" CONTEXT_REG_FMT "," CONTEXT_REG_FMT "] Running '%s'\n",
	  low_pc, high_pc, argv[optind]);

  运行程序 (argv[optind]);

  hdr.lpc = low_pc;
  hdr.hpc = high_pc;
  hdr.ncnt = range + 大小 (hdr);
  hdr.version = GMONVERSION;
  hdr.profrate = 100;

  gmon = fopen ("gmon.out", "wb");
  fwrite (&hdr, 1, 大小 (hdr), gmon);
  fwrite (hits, 1, range, gmon);
  写出调用边 (gmon);
  fclose (gmon);

  如果 (dll_counts)
    {
#ifdef __x86_64__
      /*       1234567 123% 1234567 123% 1234567812345678 xxxxxxxxxxx */
      printf (" Main-Thread Other-Thread BaseAddr         DLL Name\n");
#else
#error unimplemented for this target
#endif

      total_pcount = 0;
      total_scount = 0;
      循环 (i=0; i<num_dlls; i++)
	{
	  total_pcount += dll_info[i].pcount;
	  total_scount += dll_info[i].scount;
	}

      如果 (total_pcount == 0) total_pcount++;
      如果 (total_scount == 0) total_scount++;

      循环 (i=0; i<num_dlls; i++)
	如果 (dll_info[i].pcount || dll_info[i].scount)
	  {
	    printf ("%7d %3d%% %7d %3d%% " CONTEXT_REG_FMT " %s\n",
		   dll_info[i].pcount,
		   (dll_info[i].pcount*100)/opcode_count,
		   dll_info[i].scount,
		   (dll_info[i].scount*100)/opcode_count,
		   dll_info[i].base_address,
		   dll_info[i].name);
	  }
    }

  exit (0);
}
