#ifndef EXIT_PROCESS_H
#define EXIT_PROCESS_H

/*
 * This file contains functions to terminate a Win32 process, as gently as
 * possible.
 *
 * If appropriate, we will attempt to emulate a console Ctrl event for the
 * process. Otherwise we will fall back to terminating the process.
 *
 * As we do not want to export this function in the MSYS2 runtime, these
 * functions are marked as file-local.
 *
 * The idea is to inject a thread into the given process that runs either
 * kernel32!CtrlRoutine() (i.e. the work horse of GenerateConsoleCtrlEvent())
 * for SIGINT (Ctrl+C) and SIGQUIT (Ctrl+Break), or ExitProcess() for SIGTERM.
 * This is handled through the console helpers.
 *
 * For SIGKILL, we run TerminateProcess() without injecting anything, and this
 * is also the fall-back when the previous methods are unavailable.
 *
 * Note: as kernel32.dll is loaded before any process, the other process and
 * this process will have ExitProcess() at the same address. The same holds
 * true for kernel32!CtrlRoutine(), of course, but it is an internal API
 * function, so we cannot look it up directly. Instead, we launch
 * getprocaddr.exe to find out and inject the remote thread.
 *
 * This function expects the process handle to have the access rights for
 * CreateRemoteThread(): PROCESS_CREATE_THREAD, PROCESS_QUERY_INFORMATION,
 * PROCESS_VM_OPERATION, PROCESS_VM_WRITE, and PROCESS_VM_READ.
 *
 * The idea for the injected remote thread comes from the Dr Dobb's article "A
 * Safer Alternative to TerminateProcess()" by Andrew Tucker (July 1, 1999),
 * http://www.drdobbs.com/a-safer-alternative-to-terminateprocess/184416547.
 *
 * The idea to use kernel32!CtrlRoutine for the other signals comes from
 * SendSignal (https://github.com/AutoSQA/SendSignal/ and
 * http://stanislavs.org/stopping-command-line-applications-programatically-with-ctrl-c-events-from-net/).
 */

#include <math.h>
#include <wchar.h>

#ifndef __日月内部__
/* To help debugging via kill.exe */
#define small_printf(...) fprintf (stderr, __VA_ARGS__)
#endif

静态 BOOL get_wow (HANDLE process, BOOL &is_wow, USHORT &process_arch);
静态 整数 exit_process_tree (HANDLE main_process, 整数 exit_code);

静态 BOOL
kill_via_console_helper (HANDLE process, 常量 宽字符 *function_name,
                         整数 exit_code, DWORD pid)
{
  BOOL is_wow;
  USHORT process_arch;
  如果 (!get_wow (process, is_wow, process_arch))
    {
      返回 FALSE;
    }

  常量 字符 *name;
  开关 (process_arch)
  {
    情况 IMAGE_FILE_MACHINE_I386:
      name = "/usr/libexec/getprocaddr32.exe";
      中断;
    情况 IMAGE_FILE_MACHINE_AMD64:
      name = "/usr/libexec/getprocaddr64.exe";
      中断;
    /* TODO: provide exes for these */
    情况 IMAGE_FILE_MACHINE_ARMNT:
      name = "/usr/libexec/getprocaddrarm32.exe";
      中断;
    情况 IMAGE_FILE_MACHINE_ARM64:
      name = "/usr/libexec/getprocaddrarm64.exe";
      中断;
    默认:
      返回 FALSE; /* what?!? */
  }
  宽字符 wbuf[PATH_MAX];

  如果 (rywin_conv_path (CCP_POSIX_TO_WIN_W, name, wbuf, PATH_MAX)
      || GetFileAttributesW (wbuf) == INVALID_FILE_ATTRIBUTES)
    返回 FALSE;

  STARTUPINFOW si = {};
  PROCESS_INFORMATION pi;
  size_t len = wcslen (wbuf) + 1 /* space */ + wcslen (function_name)
               + 1 /* space */ + 3 /* exit code */ + 1 /* space */
               + 10 /* process ID, i.e. DWORD */ + 1 /* NUL */;
  WCHAR cmd[len + 1];
  WCHAR title[] = L"cygwin-console-helper";
  DWORD process_exit;

  swprintf (cmd, len + 1, L"%S %S %d %u", wbuf, function_name, exit_code,
            pid);

  si.cb = 大小 (si);
  si.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;
  si.wShowWindow = SW_HIDE;
  si.lpTitle = title;
  si.hStdInput = si.hStdError = si.hStdOutput = INVALID_HANDLE_VALUE;

  /* Create a new hidden process. */
  如果 (!CreateProcessW (NULL, cmd, NULL, NULL, TRUE,
                       CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP, NULL, NULL,
                       &si, &pi))
    {
      返回 FALSE;
    }
  否则
    {
      /* Wait for the process to complete for 10 seconds */
      WaitForSingleObject (pi.hProcess, 10000);
    }

  如果 (!GetExitCodeProcess (pi.hProcess, &process_exit))
    process_exit = -1;

  CloseHandle (pi.hThread);
  CloseHandle (pi.hProcess);

  返回 process_exit == 0 ? TRUE : FALSE;
}

静态 整数 current_is_wow = -1;
静态 整数 is_32_bit_os = -1;

类型定义 BOOL (WINAPI * IsWow64Process2_t) (HANDLE, USHORT *, USHORT *);
静态 布尔类型 wow64process2initialized = 假;
静态 IsWow64Process2_t pIsWow64Process2 /* = NULL */;

类型定义 BOOL (WINAPI * GetProcessInformation_t) (HANDLE,
                                                 PROCESS_INFORMATION_CLASS,
                                                 LPVOID, DWORD);
静态 布尔类型 getprocessinfoinitialized = 假;
静态 GetProcessInformation_t pGetProcessInformation /* = NULL */;

静态 BOOL
get_wow (HANDLE process, BOOL &is_wow, USHORT &process_arch)
{
  USHORT native_arch = IMAGE_FILE_MACHINE_UNKNOWN;
  如果 (!wow64process2initialized)
    {
      pIsWow64Process2 = (IsWow64Process2_t)
              GetProcAddress (GetModuleHandle ("KERNEL32"),
                              "IsWow64Process2");
      MemoryBarrier ();
      wow64process2initialized = 真;
    }
  如果 (!pIsWow64Process2)
    {
      如果 (is_32_bit_os == -1)
        {
          SYSTEM_INFO info;

          GetNativeSystemInfo (&info);
          如果 (info.wProcessorArchitecture == 0)
            is_32_bit_os = 1;
          否则 如果 (info.wProcessorArchitecture == 9)
            is_32_bit_os = 0;
          否则
            is_32_bit_os = -2;
        }

      如果 (current_is_wow == -1
          && !IsWow64Process (GetCurrentProcess (), &current_is_wow))
        current_is_wow = -2;

      如果 (is_32_bit_os == -2 || current_is_wow == -2)
        返回 FALSE;

      如果 (!IsWow64Process (process, &is_wow))
        返回 FALSE;

      process_arch = is_32_bit_os || is_wow ? IMAGE_FILE_MACHINE_I386 :
                                      IMAGE_FILE_MACHINE_AMD64;
      返回 TRUE;
    }

  如果 (!pIsWow64Process2 (process, &process_arch, &native_arch))
    返回 FALSE;

  /* The value will be IMAGE_FILE_MACHINE_UNKNOWN if the target process
   * is not a WOW64 process
   */
  如果 (process_arch == IMAGE_FILE_MACHINE_UNKNOWN)
    {
      结构体 /* _PROCESS_MACHINE_INFORMATION */
        {
          /* 0x0000 */ USHORT ProcessMachine;
          /* 0x0002 */ USHORT Res0;
          /* 0x0004 */ DWORD MachineAttributes;
        } /* size: 0x0008 */ process_machine_info;

      is_wow = FALSE;
      /* However, x86_64 on ARM64 claims not to be WOW64, so we have to
       * dig harder... */
      如果 (!getprocessinfoinitialized)
        {
          pGetProcessInformation = (GetProcessInformation_t)
                  GetProcAddress (GetModuleHandle ("KERNEL32"),
                                  "GetProcessInformation");
          MemoryBarrier ();
          getprocessinfoinitialized = 真;
        }
      /*#define ProcessMachineTypeInfo 9*/
      如果 (pGetProcessInformation &&
          pGetProcessInformation (process, (PROCESS_INFORMATION_CLASS)9,
            &process_machine_info, 大小 (process_machine_info)))
        process_arch = process_machine_info.ProcessMachine;
      否则
        process_arch = native_arch;
    }
  否则
    {
      is_wow = TRUE;
    }
  返回 TRUE;
}

/**
 * Terminates the process corresponding to the process ID
 *
 * This way of terminating the processes is not gentle: the process gets
 * no chance of cleaning up after itself (closing file handles, removing
 * .lock files, terminating spawned processes (if any), etc).
 */
静态 整数
exit_process (HANDLE process, 整数 exit_code)
{
  LPTHREAD_START_ROUTINE address = NULL;
  DWORD pid = GetProcessId (process), code;
  整数 signo = exit_code & 0x7f;
  开关 (signo)
    {
    情况 SIGINT:
    情况 SIGQUIT:
      /* We are not going to kill them but simply say that Ctrl+C
      is pressed. If the processes want they can exit or else
      just wait.*/
      如果 (kill_via_console_helper (
              process, L"CtrlRoutine",
              signo == SIGINT ? CTRL_C_EVENT : CTRL_BREAK_EVENT, pid))
        返回 0;
      /* fall-through */
      [[fallthrough]];
    情况 SIGTERM:
      如果 (kill_via_console_helper (process, L"ExitProcess", exit_code, pid))
        返回 0;
      中断;
    默认:
      中断;
    }

  返回 整数 (TerminateProcess (process, exit_code));
}

#include <tlhelp32.h>
#include <unistd.h>

/**
 * Terminates the process corresponding to the process ID and all of its
 * directly and indirectly spawned subprocesses using the
 * TerminateProcess() function.
 */
静态 整数
exit_process_tree (HANDLE main_process, 整数 exit_code)
{
  HANDLE snapshot = CreateToolhelp32Snapshot (TH32CS_SNAPPROCESS, 0);
  PROCESSENTRY32 entry;
  DWORD pids[16384];
  整数 max_len = 大小 (pids) / 大小 (*pids), i, len, ret = 0;
  DWORD pid = GetProcessId (main_process);
  整数 signo = exit_code & 0x7f;

  pids[0] = pid;
  len = 1;

  /*
   * Even if Process32First()/Process32Next() seem to traverse the
   * processes in topological order (i.e. parent processes before
   * child processes), there is nothing in the Win32 API documentation
   * suggesting that this is guaranteed.
   *
   * Therefore, run through them at least twice and stop when no more
   * process IDs were added to the list.
   */
  循环 (;;)
    {
      memset (&entry, 0, 大小 (entry));
      entry.dwSize = 大小 (entry);

      如果 (!Process32First (snapshot, &entry))
        中断;

      整数 orig_len = len;
      做
        {
          /**
           * Look for the parent process ID in the list of pids to kill, and if
           * found, add it to the list.
           */
          循环 (i = len - 1; i >= 0; i--)
            {
              如果 (pids[i] == entry.th32ProcessID)
                中断;
              如果 (pids[i] != entry.th32ParentProcessID)
                继续;

              /* We found a process to kill; is it an MSYS2 process? */
              pid_t cyg_pid = rywin_winpid_to_pid (entry.th32ProcessID);
              如果 (cyg_pid > -1)
                {
                  如果 (cyg_pid == getpgid (cyg_pid))
                    kill (cyg_pid, signo);
                  中断;
                }
              pids[len++] = entry.th32ProcessID;
              中断;
            }
        }
      当 (len < max_len && Process32Next (snapshot, &entry));

      如果 (orig_len == len || len >= max_len)
        中断;
    }

  CloseHandle (snapshot);

  循环 (i = len - 1; i >= 0; i--)
    {
      HANDLE process;

      如果 (!i)
        process = main_process;
      否则
        {
          process = OpenProcess (
              PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION
                  | PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ,
              FALSE, pids[i]);
          如果 (!process)
            process = OpenProcess (
                PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE,
                FALSE, pids[i]);
        }
      DWORD code;

      如果 (process
          && (!GetExitCodeProcess (process, &code) || code == STILL_ACTIVE))
        {
          如果 (!exit_process (process, exit_code))
            ret = -1;
        }
      如果 (process && process != main_process)
        CloseHandle (process);
    }

  返回 ret;
}

#endif
