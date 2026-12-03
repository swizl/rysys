/*
    profiler.cc
    Periodically samples IP of a process and its DLLs; writes gprof data files.

    Written by Mark Geisert <mark@maxrnd.com>, who admits to
    copying pretty liberally from strace.cc.  h/t to cgf for strace!

    This file is part of Cygwin.

    This software is a copyrighted work licensed under the terms of the
    Cygwin license.  Please consult the file "CYGWIN_LICENSE" for details.
*/

#define WIN32_LEAN_AND_MEAN
#include <winternl.h>

#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <io.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/cygwin.h>
#include "rywin/version.h"
#include "gcc_seh.h"
类型定义 无符号 长整型 ulong;
类型定义 无符号 短整型 ushort;
类型定义 uint16_t u_int16_t; // Non-standard sized type needed by ancient gmon.h
#define NO_GLOBALS_H
#include "gmon.h"
#include "path.h"

/* Undo this #define from winsup.h. */
#ifdef ExitThread
#undef ExitThread
#endif

/* Undo this #define from debug.h. */
#ifdef CloseHandle
#undef CloseHandle
#endif

#define SCALE_SHIFT 2 // == 4 bytes of address space per bucket
#define MS_VC_EXCEPTION 0x406D1388 // thread name notification from child

DWORD       child_pid;
整数         debugging = 0;
空       *drive_map;
整数         events = 0;
整数         forkprofile = 0;
整数         new_window;
整数         numprocesses;
FILE       *ofile = stdout;
常量 字符 *pgm;
字符       *prefix = (字符 *) "gmon.out";
整数         samplerate = 100; // in Hz; up to 1000 might work
整数         verbose = 0;

空 属性 ((不返回))
用法 (FILE *where = stderr)
{
  fprintf (where, "\
Usage: %s [OPTIONS] <command-line>\n\
   or: %s [OPTIONS] -p <pid>\n\
\n\
Profiles a command or process by sampling its IP (instruction pointer).\n\
OPTIONS are:\n\
\n\
  -d, --debug            Display debugging messages (toggle: default false)\n\
  -e, --events           Display Windows DEBUG_EVENTS (toggle: default false)\n\
  -f, --fork-profile     Profile child processes (toggle: default false)\n\
  -h, --help             Display usage information and exit\n\
  -o, --output=FILENAME  Write output to file FILENAME rather than stdout\n\
  -p, --pid=N            Attach to running program with Cygwin pid N\n\
                         ...                    or with Windows pid -N\n\
  -s, --sample-rate=N    Set IP sampling rate to N Hz (default 100)\n\
  -v, --verbose          Display more status messages (toggle: default false)\n\
  -V, --version          Display version information and exit\n\
  -w, --new-window       Launch given command in a new window\n\
\n", pgm, pgm);

  exit (where == stderr ? 1 : 0 );
}

/* A span is a memory address range covering an EXE's or DLL's .text segment. */
结构体 span_list
{
  WCHAR  *name;
  LPVOID  base;
  size_t  textlo;
  size_t  texthi;
  整数     hitcount;
  整数     hitbuckets;
  整数     numbuckets;
  整数    *buckets;
  结构体 span_list *next;
};

/* A thread. */
结构体 thread_list
{
  DWORD   tid;
  HANDLE  hthread;
  WCHAR  *name;
  结构体 thread_list *next;
};

/* A child is any process being sampled in this profiler run. */
结构体 child_list
{
  DWORD  pid;
  易变 整数 profiling;
  HANDLE hproc;
  HANDLE hquitevt;
  HANDLE hprofthr;
  CONTEXT            *context;
  结构体 thread_list *threads;
  结构体 span_list   *spans;
  结构体 child_list  *next;
};

child_list children;
类型定义 结构体 child_list child;

空
记录 (常量 字符 *fmt, ...)
{
  va_list args;
  字符    buf[BUFSIZ];

  va_start (args, fmt);
  vsprintf (buf, fmt, args);
  va_end (args);

  fputs (buf, ofile);
  fflush (ofile);
}

空
警告 (整数 geterrno, 常量 字符 *fmt, ...)
{
  va_list args;
  字符    buf[BUFSIZ];

  va_start (args, fmt);
  sprintf (buf, "%s: ", pgm);
  vsprintf (strchr (buf, '\0'), fmt, args);
  va_end (args);
  如果 (geterrno)
    perror (buf);
  否则
    {
      fputs (buf, ofile);
      fputs ("\n", ofile);
      fflush (ofile);
    }
}

空 属性 ((noreturn))
报错 (整数 geterrno, 常量 字符 *fmt, ...)
{
  va_list args;
  字符    buf[BUFSIZ];

  va_start (args, fmt);
  vsprintf (buf, fmt, args);
  va_end (args);
  警告 (geterrno, "%s", buf);

  exit (1);
}

size_t
采样 (CONTEXT *context, HANDLE h)
{
  size_t status;

  如果 (-1U == SuspendThread (h))
    返回 0ULL;
  status = GetThreadContext (h, context);
  如果 (-1U == ResumeThread (h))
    如果 (verbose)
      记录 ("*** unable to resume thread %d; continuing anyway\n", h);

  如果 (0 == status)
    {
      如果 (verbose)
        记录 ("*** unable to get context for thread %d\n", h);
      返回 0ULL;
    }
  否则
#ifdef __x86_64__
    返回 context->Rip;
#else
#error unimplemented for this target
#endif
}

空
累计桶 (child *c, size_t pc)
{
  span_list *s = c->spans;

//note ("%lu %p\n", (ulong) c->pid, pc);
  如果 (pc == 0ULL)
    返回;
  当 (s)
    {
      如果 (pc >= s->textlo && pc < s->texthi)
        {
          如果 (0 == s->buckets[(pc - s->textlo) >> SCALE_SHIFT]++)
            ++s->hitbuckets;
          ++s->hitcount;
          返回;
        }
      s = s->next;
    }

  /*TODO If the child has dynamically created an executable memory region, we
   *     won't notice it until the profiler thread happens to sample an
   *     instruction in that region.  We could then add a new span to record
   *     hits on this new region. (QueryVirtualMemory to obtain limits?)
   *
   *     Note that if the app dynamically adds and deletes such regions, the
   *     profiling info on them will be confusing if their addresses overlap.
   */
  如果 (verbose)
    记录 ("*** pc %p out of range for pid %lu\n", pc, (ulong) c->pid);
}

/* profiler runs on its own thread; each child has a separate profiler. */
DWORD WINAPI
分析器 (空 *vp)
{
  child *c = (child *) vp;

  当 (c->profiling)
    {
      thread_list *t = c->threads;

      当 (t)
        {
          如果 (t->hthread)
            累计桶 (c, 采样 (c->context, t->hthread));
          t = t->next;
        }

      如果 (WaitForSingleObject (c->hquitevt, 1000 / samplerate) == WAIT_OBJECT_0)
        中断;
    }

  返回 0;
}

空
启动分析器 (child *c)
{
  DWORD  tid;

  如果 (verbose)
    记录 ("*** start profiler thread on pid %lu\n", (ulong) c->pid);
  c->context = (CONTEXT *) calloc (1, 大小 (CONTEXT));
  如果 (!c->context)
    报错 (0, "unable to allocate CONTEXT buffer");
  c->context->ContextFlags = CONTEXT_CONTROL;
  c->hquitevt = CreateEvent (NULL, TRUE, FALSE, NULL);
  如果 (!c->hquitevt)
    报错 (0, "unable to create quit event");
  c->profiling = 1;
  c->hprofthr = CreateThread (NULL, 0, 分析器, (空 *) c, 0, &tid);
  如果 (!c->hprofthr)
    报错 (0, "unable to create profiling thread");

  /* There is a temptation to raise the execution priority of the profiling
   * threads.  Don't do this, or at least don't do it this way.  Testing
   * showed that it was possible to starve system processes which makes the
   * system unresponsive.  Raising prio doesn't seem to be needed at all.
   *
  SetThreadPriority (c->hprofthr, THREAD_PRIORITY_TIME_CRITICAL);
   */
}

空
停止分析器 (child *c)
{
  如果 (verbose)
    记录 ("*** stop profiler thread on pid %lu\n", (ulong) c->pid);
  c->profiling = 0;
  SignalObjectAndWait (c->hquitevt, c->hprofthr, INFINITE, FALSE);
  CloseHandle (c->hquitevt);
  CloseHandle (c->hprofthr);
  c->hquitevt = c->hprofthr = 0;
}

/* Create a gmon.out file for each EXE or DLL that has at least one sample. */
空
导出剖析数据 (child *c)
{
  整数        fd;
  字符       filename[MAX_PATH + 1];
  结构体 gmonhdr hdr;
  span_list *s = c->spans;

  当 (s)
    {
      如果 (s->hitbuckets == 0)
        {
          s = s->next;
          继续;
        }

      如果 (s->name)
        {
          WCHAR *name = 1 + wcsrchr (s->name, L'\\');
          sprintf (filename, "%s.%lu.%ls", prefix, (ulong) c->pid, name);
        }
      否则
        sprintf (filename, "%s.%lu", prefix, (ulong) c->pid);

      fd = open (filename, O_CREAT | O_TRUNC | O_WRONLY | O_BINARY);
      如果 (fd < 0)
        报错 (0, "dump_profile_data: unable to create %s", filename);

      memset (&hdr, 0, 大小 (hdr));
      hdr.lpc = s->textlo;
      hdr.hpc = s->texthi;
      hdr.ncnt = s->numbuckets * 大小 (短整型) + 大小 (hdr);
      hdr.version = GMONVERSION;
      hdr.profrate = samplerate;

      /* Our buckets hold more than gmon standard buckets, so truncate here. */
      ushort *gmonbuckets = (ushort *) calloc (s->numbuckets, 大小 (ushort));
      循环 (整数 i = 0; i < s->numbuckets; i++)
        {
          如果 (s->buckets[i])
            {
              如果 (s->buckets[i] > 65535)
                {
                  记录 ("  WARNING: bucket %d: value %d truncated to %d\n",
                        i, s->buckets[i], 65535);
                  gmonbuckets[i] = 65535;
                }
              否则
                gmonbuckets[i] = s->buckets[i];
            }
        }

      write (fd, &hdr, 大小 (hdr));
      write (fd, gmonbuckets, hdr.ncnt - 大小 (hdr));
      记录 ("%d %s across %d %s written to %s\n", s->hitcount,
            s->hitcount == 1 ? "sample" : "samples", s->hitbuckets,
            s->hitbuckets == 1 ? "bucket" : "buckets", filename);
      close (fd);
      chmod (filename, S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH);
      free (gmonbuckets);

      s = s->next;
    }
}

HANDLE lasth;
DWORD  lastpid = 0;

child *
取子进程 (DWORD pid)
{
  child *c;

  循环 (c = &children; (c = c->next) != NULL;)
    如果 (c->pid == pid)
      返回 (child *) c;

  返回 NULL;
}

空 添加区间 (DWORD, WCHAR *, LPVOID, HANDLE);

空
添加子进程 (DWORD pid, WCHAR *name, LPVOID base, HANDLE hproc)
{
  如果 (!取子进程 (pid))
    {
      child *c = children.next;
      children.next = (child *) calloc (1, 大小 (child));
      children.next->next = c;
      lastpid = children.next->pid = pid;
      lasth = children.next->hproc = hproc;
      添加区间 (pid, name, base, hproc);
      启动分析器 (children.next);
      numprocesses++;
      如果 (verbose)
        记录 ("*** Windows process %lu attached\n", (ulong) pid);
    }
}

空
移除子进程 (DWORD pid)
{
  child *c;

  如果 (pid == lastpid)
    lastpid = 0;
  循环 (c = &children; c->next != NULL; c = c->next)
    如果 (c->next->pid == pid)
      {
        child *c1 = c->next;
        c->next = c1->next;
        停止分析器 (c1);
        导出剖析数据 (c1);
        CloseHandle (c1->hproc);
        c1->hproc = 0;
        free (c1);
        如果 (verbose)
          记录 ("*** Windows process %lu detached\n", (ulong) pid);
        numprocesses--;
        返回;
      }

  报错 (0, "no process id %d found", pid);
}

空
添加线程 (DWORD pid, DWORD tid, HANDLE h, WCHAR *name)
{
  child *c = 取子进程 (pid);

  如果 (!c)
    报错 (0, "add_thread: pid %lu not found", (ulong) pid);

  thread_list *t = (thread_list *) calloc (1, 大小 (thread_list));
  t->tid = tid;
  t->hthread = h;
  t->name = name;

  t->next = c->threads;
  c->threads = t;
}

空
移除线程 (DWORD pid, DWORD tid)
{
  child *c = 取子进程 (pid);

  如果 (!c)
    报错 (0, "remove_thread: pid %lu not found", (ulong) pid);

  thread_list *t = c->threads;
  当 (t)
    {
      如果 (t->tid == tid)
        {
          /*TODO We don't free(t), we just zero it out.  Maybe revisit this. */
          t->tid = 0;
          CloseHandle (t->hthread);
          t->hthread = 0;
          如果 (t->name)
            free (t->name);
          t->name = NULL;
          返回;
        }
      t = t->next;
    }

  报错 (0, "remove_thread: pid %lu tid %lu not found",
             (ulong) pid, (ulong) tid);
}

空
读取子进程 (空 *buf, SIZE_T size, 空 *addr, HANDLE h)
{
  SIZE_T len;

  如果 (debugging)
    记录 ("read %d bytes at %p from handle %d\n", size, addr, h);
  如果 (0 == ReadProcessMemory (h, addr, buf, size, &len))
    报错 (0, "read_child: failed");
  如果 (len != size)
    报错 (0, "read_child: asked for %d bytes but got %d", size, len);
}

IMAGE_SECTION_HEADER *
查找文本段 (LPVOID base, HANDLE h)
{
  静态 IMAGE_SECTION_HEADER asect;
  DWORD  lfanew;
  WORD   machine;
  WORD   nsects;
  DWORD  ntsig;
  字符  *ptr = (字符 *) base;

  IMAGE_DOS_HEADER *idh = (IMAGE_DOS_HEADER *) ptr;
  读取子进程 ((空 *) &lfanew, 大小 (lfanew), &idh->e_lfanew, h);
  ptr += lfanew;

  IMAGE_NT_HEADERS *inth = (IMAGE_NT_HEADERS *) ptr;
  读取子进程 ((空 *) &ntsig, 大小 (ntsig), &inth->Signature, h);
  如果 (ntsig != IMAGE_NT_SIGNATURE)
    报错 (0, "find_text_section: NT signature not found");

  读取子进程 ((空 *) &machine, 大小 (machine),
              &inth->FileHeader.Machine, h);
#ifdef __x86_64__
  如果 (machine != IMAGE_FILE_MACHINE_AMD64)
#else
#error unimplemented for this target
#endif
    报错 (0, "target program was built for different machine architecture");

  读取子进程 ((空 *) &nsects, 大小 (nsects),
              &inth->FileHeader.NumberOfSections, h);
  ptr += 大小 (*inth);

  IMAGE_SECTION_HEADER *ish = (IMAGE_SECTION_HEADER *) ptr;
  循环 (整数 i = 0; i < nsects; i++)
    {
      读取子进程 ((空 *) &asect, 大小 (asect), ish, h);
      如果 (0 == memcmp (".text\0\0\0", &asect.Name, 8))
        返回 &asect;
      ish++;
    }

  报错 (0, ".text section not found");
}

//TODO Extend add_span to add all executable sections of this exe/dll
空
添加区间 (DWORD pid, WCHAR *name, LPVOID base, HANDLE h)
{
  child *c = 取子进程 (pid);

  如果 (!c)
    报错 (0, "add_span: pid %lu not found", (ulong) pid);

  IMAGE_SECTION_HEADER *sect = 查找文本段 (base, c->hproc);
  span_list *s = (span_list *) calloc (1, 大小 (span_list));
  s->name = name;
  s->base = base;
  s->textlo = sect->VirtualAddress + (size_t) base;
  s->texthi = s->textlo + sect->Misc.VirtualSize;
  s->numbuckets = (s->texthi - s->textlo) >> SCALE_SHIFT;
  s->buckets = (整数 *) calloc (s->numbuckets, 大小 (整数));
  如果 (debugging)
    记录 ("    span %p - %p, size %X, numbuckets %d\n",
          s->textlo, s->texthi, s->texthi - s->textlo, s->numbuckets);

  s->next = c->spans;
  c->spans = s;
}

#define LINE_BUF_CHUNK 128

类 linebuf
{
  size_t  alloc;
公开:
  size_t  ix;
  字符   *buf;
  linebuf ()
  {
    ix = 0;
    alloc = 0;
    buf = NULL;
  }
 ~linebuf ()
  {
    如果 (buf)
      free (buf);
  }
  空 添加 (常量 字符 *what, 整数 len);
  空 添加 (常量 字符 *what)
  {
    添加 (what, strlen (what));
  }
  空 前置添加 (常量 字符 *what, 整数 len);
};

空
linebuf::添加 (常量 字符 *what, 整数 len)
{
  size_t newix;

  如果 ((newix = ix + len) >= alloc)
    {
      alloc += LINE_BUF_CHUNK + len;
      buf = (字符 *) realloc (buf, alloc + 1);
    }
  memcpy (buf + ix, what, len);
  ix = newix;
  buf[ix] = '\0';
}

空
linebuf::前置添加 (常量 字符 *what, 整数 len)
{
  整数    buflen;
  size_t newix;

  如果 ((newix = ix + len) >= alloc)
    {
      alloc += LINE_BUF_CHUNK + len;
      buf = (字符 *) realloc (buf, alloc + 1);
      buf[ix] = '\0';
    }
  如果 ((buflen = strlen (buf)))
    memmove (buf + len, buf, buflen + 1);
  否则
    buf[newix] = '\0';
  memcpy (buf, what, len);
  ix = newix;
}

空
生成命令行 (linebuf & one_line, 字符 **argv)
{
  循环 (; *argv; argv++)
    {
      字符 *p = NULL;
      常量 字符 *a = *argv;

      整数 len = strlen (a);
      如果 (len != 0 && !(p = strpbrk (a, " \t\n\r\"")))
        one_line.添加 (a, len);
      否则
        {
          one_line.添加 ("\"", 1);
          循环 (; p; a = p, p = strchr (p, '"'))
            {
              one_line.添加 (a, ++p - a);
              如果 (p[-1] == '"')
                one_line.添加 ("\"", 1);
            }
          如果 (*a)
            one_line.添加 (a);
          one_line.添加 ("\"", 1);
        }
      one_line.添加 (" ", 1);
    }

  如果 (one_line.ix)
    one_line.buf[one_line.ix - 1] = '\0';
  否则
    one_line.添加 ("", 1);
}

BOOL WINAPI
中断处理 (DWORD)
{
  静态 整数 tic = 1;

  如果 ((tic ^= 1) && !GenerateConsoleCtrlEvent (CTRL_C_EVENT, 0))
    报错 (0, "couldn't send CTRL-C to child, Windows error %u",
           GetLastError ());
  返回 TRUE;
}

WCHAR cygwin_dll_path[32768]; // required by path.cc helper funcs used herein

#define DEBUG_PROCESS_DETACH_ON_EXIT    0x00000001
#define DEBUG_PROCESS_ONLY_THIS_PROCESS 0x00000002

空
附加进程 (pid_t pid)
{
  child_pid = pid < 0 ? (DWORD) -pid :
        (DWORD) rywin_internal (CW_CYGWIN_PID_TO_WINPID, pid);

  如果 (!DebugActiveProcess (child_pid))
    报错 (0, "couldn't attach to pid %d for debugging", child_pid);

  如果 (forkprofile)
    {
      HANDLE h = OpenProcess (PROCESS_ALL_ACCESS, FALSE, child_pid);

      如果 (h)
        {
          /* Try to turn off DEBUG_ONLY_THIS_PROCESS so we can follow forks. */
          ULONG DebugFlags = DEBUG_PROCESS_DETACH_ON_EXIT;
          NTSTATUS status = NtSetInformationProcess (h, ProcessDebugFlags,
                                        &DebugFlags, 大小 (DebugFlags));
          如果 (!NT_SUCCESS (status))
            警告 (0, "Could not clear DEBUG_ONLY_THIS_PROCESS (%x), "
                  "will not trace child processes", status);

          CloseHandle (h);
        }
    }

  返回;
}

空
创建子进程 (字符 **argv)
{
  DWORD               flags;
  linebuf             one_line;
  PROCESS_INFORMATION pi;
  BOOL                ret;
  STARTUPINFO         si;

  如果 (strchr (*argv, '/'))
      *argv = 转换路径 (*argv, NULL);
  memset (&si, 0, 大小 (si));
  si.cb = 大小 (si);

  flags = CREATE_DEFAULT_ERROR_MODE
          | (forkprofile ? DEBUG_PROCESS : DEBUG_ONLY_THIS_PROCESS);
  如果 (new_window)
    flags |= CREATE_NEW_CONSOLE | CREATE_NEW_PROCESS_GROUP;

  生成命令行 (one_line, argv);

  SetConsoleCtrlHandler (NULL, 0);

  常量 字符 *cygwin_env = getenv ("CYGWIN");
  常量 字符 *space;

  如果 (cygwin_env && strlen (cygwin_env) <= 256) /* sanity check */
    space = " ";
  否则
    space = cygwin_env = "";

  字符 *newenv = (字符 *) malloc (大小 ("CYGWIN=noglob") +
                                  strlen (space) + strlen (cygwin_env));
  sprintf (newenv, "CYGWIN=noglob%s%s", space, cygwin_env);
  putenv (newenv);
  ret = CreateProcess (0, one_line.buf, /* command line */
                       NULL,    /* Security */
                       NULL,    /* thread */
                       TRUE,    /* inherit handles */
                       flags,   /* start flags */
                       NULL,    /* default environment */
                       NULL,    /* current directory */
                       &si, &pi);
  如果 (!ret)
    报错 (0, "error creating process %s, Windows error %u", *argv,
           GetLastError ());

  CloseHandle (pi.hThread);
  CloseHandle (pi.hProcess);
  child_pid = pi.dwProcessId;
  SetConsoleCtrlHandler (中断处理, 1);
}

空
处理输出调试字符串 (DWORD pid, OUTPUT_DEBUG_STRING_INFO *ev)
{
  字符  *buf = (字符 *) alloca (ev->nDebugStringLength);
  child *c = 取子进程 (pid);

  如果 (!c)
    报错 (0, "handle_output_debug_string: pid %lu not found", (ulong) pid);

  读取子进程 (buf, ev->nDebugStringLength, ev->lpDebugStringData, c->hproc);
  如果 (strncmp (buf, "cYg", 3))
    { // string is not from Cygwin, it's from the target app; just display it
      如果 (ev->fUnicode)
        记录 ("%ls\n", buf);
      否则
        记录 ("%s\n", buf);
    }
  //else TODO Possibly decode and display Cygwin-internal debug string
}

BOOL
从句柄取文件名 (HANDLE hFile, WCHAR pszFilename[MAX_PATH+1])
{
  BOOL     result = FALSE;
  ULONG    len = 0;
  OBJECT_NAME_INFORMATION *ntfn = (OBJECT_NAME_INFORMATION *) alloca (65536);
  NTSTATUS status = NtQueryObject (hFile, ObjectNameInformation,
                                   ntfn, 65536, &len);
  如果 (NT_SUCCESS (status))
    {
      PWCHAR win32path = ntfn->Name.Buffer;
      win32path[ntfn->Name.Length / 大小 (WCHAR)] = L'\0';

      /* NtQueryObject returns a native NT path.  (Try to) convert to Win32. */
      如果 (drive_map)
        win32path = (PWCHAR) rywin_internal (CW_MAP_DRIVE_MAP, drive_map,
                                              win32path);
      pszFilename[0] = L'\0';
      wcsncat (pszFilename, win32path, MAX_PATH);
      result = TRUE;
    }

  返回 result;
}

字符 *
进程号文本 (DWORD winpid)
{
  静态 字符  buf[48];
  DWORD        cygpid;
  静态 DWORD max_cygpid = 0;

  如果 (!max_cygpid)
    max_cygpid = (DWORD) rywin_internal (CW_MAX_CYGWIN_PID);

  cygpid = (DWORD) rywin_internal (CW_WINPID_TO_CYGWIN_PID, winpid);

  如果 (cygpid >= max_cygpid)
    snprintf (buf, 大小 (buf), "%lu", (ulong) winpid);
  否则
    snprintf (buf, 大小 (buf), "%lu (pid: %lu)",
              (ulong) winpid, (ulong) cygpid);
  返回 buf;
}

DWORD
剖析主循环 (FILE *ofile, pid_t pid)
{
  DEBUG_EVENT ev;
  DWORD       res = 0;

  SetThreadPriority (GetCurrentThread (), THREAD_PRIORITY_HIGHEST);
  当 (1)
    {
      BOOL debug_event = WaitForDebugEvent (&ev, INFINITE);
      DWORD status = DBG_CONTINUE;

      如果 (!debug_event)
        继续;

      /* Usually continue event here so child resumes while we process event. */
      如果 (ev.dwDebugEventCode != EXCEPTION_DEBUG_EVENT &&
          ev.dwDebugEventCode != OUTPUT_DEBUG_STRING_EVENT)
        debug_event = ContinueDebugEvent (ev.dwProcessId, ev.dwThreadId, status);

      开关 (ev.dwDebugEventCode)
        {
        情况 CREATE_PROCESS_DEBUG_EVENT:
          WCHAR exename[MAX_PATH+1];

          如果 (!从句柄取文件名 (ev.u.CreateProcessInfo.hFile, exename))
            wcscpy (exename, L"(unknown)");
          如果 (events)
            {
              记录 ("--- Process %s created from %ls\n",
                    进程号文本 (ev.dwProcessId), exename);
              记录 ("--- Process %s thread %lu created at %p\n",
                    进程号文本 (ev.dwProcessId), ev.dwThreadId,
                    ev.u.CreateProcessInfo.lpStartAddress);
            }
          如果 (ev.u.CreateProcessInfo.hFile)
            CloseHandle (ev.u.CreateProcessInfo.hFile);
          添加子进程 (ev.dwProcessId, wcsdup (exename),
                     ev.u.CreateProcessInfo.lpBaseOfImage,
                     ev.u.CreateProcessInfo.hProcess);
          添加线程 (ev.dwProcessId, ev.dwThreadId,
                      ev.u.CreateProcessInfo.hThread, wcsdup (exename));
          中断;

        情况 CREATE_THREAD_DEBUG_EVENT:
          如果 (events)
            记录 ("--- Process %s thread %lu created at %p\n",
                  进程号文本 (ev.dwProcessId), ev.dwThreadId,
                  ev.u.CreateThread.lpStartAddress);
          添加线程 (ev.dwProcessId, ev.dwThreadId,
                      ev.u.CreateThread.hThread, NULL);
          中断;

        情况 LOAD_DLL_DEBUG_EVENT:
          WCHAR dllname[MAX_PATH+1];

          /* lpImageName is not always populated, so find the filename for
             hFile instead. */
          如果 (!从句柄取文件名 (ev.u.LoadDll.hFile, dllname))
            wcscpy (dllname, L"(unknown)");

          如果 (events)
              记录 ("--- Process %s loaded %ls at %p\n",
                    进程号文本 (ev.dwProcessId), dllname,
                    ev.u.LoadDll.lpBaseOfDll);
          添加区间 (ev.dwProcessId, wcsdup (dllname),
                    ev.u.LoadDll.lpBaseOfDll, ev.u.LoadDll.hFile);

          如果 (ev.u.LoadDll.hFile)
            CloseHandle (ev.u.LoadDll.hFile);
          中断;

        情况 UNLOAD_DLL_DEBUG_EVENT:
          如果 (events)
            记录 ("--- Process %s unloaded DLL at %p\n",
                  进程号文本 (ev.dwProcessId), ev.u.UnloadDll.lpBaseOfDll);
          中断;

        情况 OUTPUT_DEBUG_STRING_EVENT:
          处理输出调试字符串 (ev.dwProcessId, &ev.u.DebugString);
          status = DBG_EXCEPTION_HANDLED;
          debug_event = ContinueDebugEvent (ev.dwProcessId,
                                            ev.dwThreadId, status);
          中断;

        情况 EXIT_PROCESS_DEBUG_EVENT:
          如果 (events)
            记录 ("--- Process %s exited with status 0x%lx\n",
                  进程号文本 (ev.dwProcessId), ev.u.ExitProcess.dwExitCode);
          res = ev.u.ExitProcess.dwExitCode;
          移除子进程 (ev.dwProcessId);
          中断;

        情况 EXIT_THREAD_DEBUG_EVENT:
          如果 (events)
            记录 ("--- Process %s thread %lu exited with status 0x%lx\n",
                  进程号文本 (ev.dwProcessId), ev.dwThreadId,
                  ev.u.ExitThread.dwExitCode);
          移除线程 (ev.dwProcessId, ev.dwThreadId);
          中断;

        情况 EXCEPTION_DEBUG_EVENT:
          status = DBG_EXCEPTION_HANDLED;
          开关 (ev.u.Exception.ExceptionRecord.ExceptionCode)
            {
            情况 MS_VC_EXCEPTION:
              //TODO Decode exception info to get thread name; set it internally
              // fall thru

            情况 STATUS_BREAKPOINT:
              中断;

            情况 STATUS_GCC_THROW:
            情况 STATUS_GCC_UNWIND:
            情况 STATUS_GCC_FORCED:
              status = DBG_EXCEPTION_NOT_HANDLED;
              中断;

            默认:
              status = DBG_EXCEPTION_NOT_HANDLED;
              如果 (ev.u.Exception.dwFirstChance)
                记录 ("--- Process %s thread %lu exception %08x at %p\n",
                      进程号文本 (ev.dwProcessId), ev.dwThreadId,
                      ev.u.Exception.ExceptionRecord.ExceptionCode,
                      ev.u.Exception.ExceptionRecord.ExceptionAddress);
              中断;
            }
          debug_event = ContinueDebugEvent (ev.dwProcessId,
                                            ev.dwThreadId, status);
          中断;
        }

      如果 (!debug_event)
        报错 (0, "couldn't continue debug event, Windows error %u",
               GetLastError ());
      如果 (!numprocesses)
        中断;
    }

  返回 res;
}

DWORD
执行剖析 (FILE *ofile, pid_t pid, 字符 **argv)
{
  如果 (pid)
    附加进程 (pid);
  否则
    创建子进程 (argv);

  返回 剖析主循环 (ofile, pid);
}

结构体 option longopts[] = {
  {"debug",       no_argument,       NULL, 'd'},
  {"events",      no_argument,       NULL, 'e'},
  {"help",        no_argument,       NULL, 'h'},
  {"new-window",  no_argument,       NULL, 'w'},
  {"output",      required_argument, NULL, 'o'},
  {"pid",         required_argument, NULL, 'p'},
  {"fork-profile",no_argument,       NULL, 'f'},
  {"sample-rate", required_argument, NULL, 's'},
  {"verbose",     no_argument,       NULL, 'v'},
  {"version",     no_argument,       NULL, 'V'},
  {NULL,          0,                 NULL, 0  }
};

常量 字符 *常量 opts = "+dehfo:p:s:vVw";

空 属性 ((不返回))
打印版本 ()
{
  字符 *year_of_build = strrchr (__DATE__, ' ') + 1;
  printf ("profiler (cygwin) %d.%d.%d\n"
          "IP-Sampling Profiler\n"
          "Copyright (C) %s%s Cygwin Authors\n"
          "This is free software; see the source for copying conditions.  "
          "There is NO\nwarranty; not even for MERCHANTABILITY or FITNESS "
          "FOR A PARTICULAR PURPOSE.\n",
          CYGWIN_VERSION_DLL_MAJOR / 1000,
          CYGWIN_VERSION_DLL_MAJOR % 1000,
          CYGWIN_VERSION_DLL_MINOR,
          strncmp (year_of_build, "2021", 4) ? "2021 - " : "",
          year_of_build);
  exit (0);
}

整数
main (整数 argc, 字符 **argv)
{
  整数    opt;
  pid_t  pid = 0;
  字符  *ptr;
  DWORD  ret = 0;

  _setmode (1, O_BINARY);
  _setmode (2, O_BINARY);

  如果 (!(pgm = strrchr (*argv, '\\')) && !(pgm = strrchr (*argv, '/')))
    pgm = *argv;
  否则
    pgm++;

  当 ((opt = getopt_long (argc, argv, opts, longopts, NULL)) != EOF)
    开关 (opt)
      {
      情况 'd':
        debugging ^= 1;
        如果 (debugging)
          verbose = events = 1; // debugging turns these on too
        中断;

      情况 'e':
        events ^= 1;
        events |= debugging; // debugging turns on events too
        中断;

      情况 'f':
        forkprofile ^= 1;
        中断;

      情况 'h':
        /* Print help and exit. */
        用法 (ofile);

      情况 'o':
        如果 ((ofile = fopen (转换路径 (optarg, NULL), "wb")) == NULL)
          报错 (1, "can't open %s", optarg);
#ifdef F_SETFD
        (空) fcntl (fileno (ofile), F_SETFD, 0);
#endif
        中断;

      情况 'p':
        pid = strtoul (optarg, NULL, 10);
        中断;

      情况 's':
        samplerate = strtoul (optarg, NULL, 10);
        如果 (samplerate < 1 || samplerate > 1000)
          报错 (0, "sample rate must be between 1 and 1000 inclusive");
        中断;

      情况 'v':
        verbose ^= 1;
        verbose |= debugging; // debugging turns on verbose too
        中断;

      情况 'V':
        /* Print version info and exit. */
        打印版本 ();

      情况 'w':
        new_window ^= 1;
        中断;

      默认:
        记录 ("Try `%s --help' for more information.\n", pgm);
        exit (1);
      }

  如果 (pid && argv[optind])
    报错 (0, "cannot provide both a command line and a process id");

  如果 (!pid && !argv[optind])
    报错 (0, "must provide either a command line or a process id");

  /* Honor user-supplied gmon file name prefix, if available. */
  ptr = getenv ("GMON_OUT_PREFIX");
  如果 (ptr && strlen (ptr) > 0)
    prefix = ptr;

  drive_map = (空 *) rywin_internal (CW_ALLOC_DRIVE_MAP);
  ret = 执行剖析 (ofile, pid, argv + optind);
  如果 (drive_map)
    rywin_internal (CW_FREE_DRIVE_MAP, drive_map);

  如果 (ofile && ofile != stdout)
    fclose (ofile);
  返回 (ret);
}
