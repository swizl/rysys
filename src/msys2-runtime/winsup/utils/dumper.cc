/* dumper.cc

   Written by Egor Duda <deo@logos-m.ru>

   This file is part of Cygwin.

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License (file COPYING.dumper) for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software
   Foundation, Inc., 51 Franklin Street - Fifth Floor, Boston, MA 02110-1301, USA.  */

#include <ansidecl.h>
#define PACKAGE
#include <bfd.h>
#include <elf/common.h>
#include <elf/external.h>
#include <sys/procfs.h>
#include <sys/cygwin.h>
#include <rywin/version.h>
#include <getopt.h>
#include <stdarg.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/param.h>
#include <windows.h>
#define PSAPI_VERSION 1
#include <psapi.h>

#include "dumper.h"

#define NOTE_NAME_SIZE 16

#ifdef bfd_get_section_size
/* for bfd < 2.34 */
#define get_section_name(abfd, sect) bfd_get_section_name (abfd, sect)
#define get_section_size(sect) bfd_get_section_size(sect)
#define set_section_size(abfd, sect, size) bfd_set_section_size(abfd, sect, size)
#define set_section_flags(abfd, sect, flags) bfd_set_section_flags(abfd, sect, flags)
#else
/* otherwise bfd >= 2.34 */
#define get_section_name(afbd, sect) bfd_section_name (sect)
#define get_section_size(sect) bfd_section_size(sect)
#define set_section_size(abfd, sect, size) bfd_set_section_size(sect, size)
#define set_section_flags(abfd, sect, flags) bfd_set_section_flags(sect, flags)
#endif

类型定义 结构体 _note_header
  {
    Elf_External_Note elf_note_header;
    字符 name[NOTE_NAME_SIZE - 1];	/* external note contains first byte of data */
  }
#ifdef __GNUC__
属性 ((packed))
#endif
  note_header;

BOOL verbose = FALSE;
BOOL nokill = FALSE;

整数 调试打印 (常量 字符 *format,...)
{
  如果 (!verbose)
    返回 0;
  va_list va;
  va_start (va, format);
  整数 ret_val = vprintf (format, va);
  va_end (va);
  返回 ret_val;
}

dumper::dumper (DWORD pid, DWORD tid, 常量 字符 *file_name)
{
  这个->file_name = strdup (file_name);

  这个->pid = pid;
  这个->tid = tid;
  core_bfd = NULL;

  list = last = NULL;

  status_section = NULL;

  memory_num = module_num = thread_num = 0;

  hProcess = OpenProcess (PROCESS_ALL_ACCESS,
			  FALSE,	/* no inheritance */
			  pid);
  如果 (!hProcess)
    {
      fprintf (stderr, "Failed to open process #%u, error %ld\n",
	       (无符号 整数) pid, (长整型) GetLastError ());
      返回;
    }

  初始化核心转储 ();

  如果 (!检查正常 ())
    中止转储 ();
}

dumper::~dumper ()
{
  关闭 ();
  free (file_name);
}

空
dumper::中止转储 ()
{
  关闭 ();
  unlink (file_name);
}

空
dumper::关闭 ()
{
  如果 (core_bfd)
    bfd_close (core_bfd);
  如果 (hProcess)
    CloseHandle (hProcess);
  core_bfd = NULL;
  hProcess = NULL;
}

整数
dumper::检查正常 ()
{
  如果 (hProcess == NULL || core_bfd == NULL)
    返回 0;
  返回 1;
}

空
打印节名 (bfd* abfd, asection* sect, 空* obj)
{
  调试打印 (" %s", get_section_name (abfd, sect));
}

空
dumper::打印核心节列表 ()
{
  调试打印 ("current sections:");
  bfd_map_over_sections (core_bfd, &打印节名, NULL);
  调试打印 ("\n");
}

process_entity *
dumper::添加进程实体到列表 (process_entity_type type)
{
  如果 (!检查正常 ())
    返回 NULL;

  process_entity *new_entity = (process_entity *) malloc (大小 (process_entity));
  如果 (new_entity == NULL)
    返回 NULL;
  new_entity->next = NULL;
  new_entity->section = NULL;
  如果 (last == NULL)
    list = new_entity;
  否则
    last->next = new_entity;
  last = new_entity;
  返回 new_entity;
}

整数
dumper::添加线程 (DWORD tid, HANDLE hThread)
{
  如果 (!检查正常 ())
    返回 0;

  CONTEXT *pcontext;

  process_entity *new_entity = 添加进程实体到列表 (pr_ent_thread);
  如果 (new_entity == NULL)
    返回 0;
  new_entity->type = pr_ent_thread;
  thread_num++;

  new_entity->u.thread.tid = tid;
  new_entity->u.thread.hThread = hThread;

  pcontext = &(new_entity->u.thread.context);
  pcontext->ContextFlags = CONTEXT_FULL | CONTEXT_FLOATING_POINT;
  如果 (!GetThreadContext (hThread, pcontext))
    {
      调试打印 ("Failed to read thread context (tid=%x), error %ld\n", tid, GetLastError ());
      返回 0;
    }

  调试打印 ("added thread %u\n", tid);
  返回 1;
}

整数
dumper::添加内存区域 (LPBYTE base, SIZE_T size)
{
  如果 (!检查正常 ())
    返回 0;

  如果 (base == NULL || size == 0)
    返回 1;			// just ignore empty regions

  process_entity *new_entity = 添加进程实体到列表 (pr_ent_memory);
  如果 (new_entity == NULL)
    返回 0;
  new_entity->type = pr_ent_memory;
  memory_num++;

  new_entity->u.memory.base = base;
  new_entity->u.memory.size = size;

  调试打印 ("added memory region %p-%p\n", base, base + size);
  返回 1;
}

整数
dumper::添加模块 (LPVOID base_address)
{
  如果 (!检查正常 ())
    返回 0;

  字符 *module_name = 取模块名 (hProcess, base_address);
  如果 (module_name == NULL)
    返回 1;

  process_entity *new_entity = 添加进程实体到列表 (pr_ent_module);
  如果 (new_entity == NULL)
    返回 0;
  new_entity->type = pr_ent_module;
  module_num++;

  new_entity->u.module.base_address = base_address;
  new_entity->u.module.name = module_name;

  调试打印 ("added module %p %s\n", base_address, module_name);
  返回 1;
}

#define PAGE_BUFFER_SIZE 4096

空 转储保护标志(DWORD protect, 字符 *buf)
{
  常量 字符 *pt[10];
  pt[0] = (protect & PAGE_READONLY) ? "RO " : "";
  pt[1] = (protect & PAGE_READWRITE) ? "RW " : "";
  pt[2] = (protect & PAGE_WRITECOPY) ? "WC " : "";
  pt[3] = (protect & PAGE_EXECUTE) ? "EX " : "";
  pt[4] = (protect & PAGE_EXECUTE_READ) ? "EXRO " : "";
  pt[5] = (protect & PAGE_EXECUTE_READWRITE) ? "EXRW " : "";
  pt[6] = (protect & PAGE_EXECUTE_WRITECOPY) ? "EXWC " : "";
  pt[7] = (protect & PAGE_GUARD) ? "GRD " : "";
  pt[8] = (protect & PAGE_NOACCESS) ? "NA " : "";
  pt[9] = (protect & PAGE_NOCACHE) ? "NC " : "";

  buf[0] = '\0';
  循环 (整数 i = 0; i < 10; i++)
    strcat (buf, pt[i]);
}

#define PSWSEI_ATTRIB_SHARED (0x1 << 15)

静态 BOOL
取区域属性(HANDLE hProcess, LPVOID address, DWORD &attribs)
{
  PSAPI_WORKING_SET_EX_INFORMATION pswsei = { address };

  如果 (QueryWorkingSetEx(hProcess, &pswsei, 大小(pswsei)))
    {
      attribs = pswsei.VirtualAttributes.Flags;
      返回 TRUE;
    }

  调试打印("QueryWorkingSetEx failed status %08x\n", GetLastError());
  返回 FALSE;
}

整数
dumper::收集内存节 ()
{
  如果 (!检查正常 ())
    返回 0;

  LPBYTE current_page_address;
  LPBYTE last_base = (LPBYTE) -1;
  SIZE_T last_size = (SIZE_T) 0;
  SIZE_T done;

  字符 mem_buf[PAGE_BUFFER_SIZE];

  MEMORY_BASIC_INFORMATION mbi;

  如果 (hProcess == NULL)
    返回 0;

  循环 (current_page_address = 0; current_page_address < (LPBYTE) -1;)
    {
      如果 (!VirtualQueryEx (hProcess, current_page_address, &mbi, 大小 (mbi)))
	中断;

      整数 skip_region_p = 0;
      常量 字符 *disposition = "dumped";

      如果 (mbi.Type & MEM_IMAGE)
	{
	  DWORD attribs = 0;
	  如果 (取区域属性(hProcess, current_page_address, attribs))
	    {
	      如果 (attribs & PSWSEI_ATTRIB_SHARED)
		{
		  skip_region_p = 1;
		  disposition = "skipped due to shared MEM_IMAGE";
		}
	    }
	  /*
	    The undocumented MemoryWorkingSetExInformation is allegedly
	    supported since XP, so should always succeed, but if it fails,
	    fallback to looking at region protection.
	   */
	  否则 如果 (!(mbi.Protect & (PAGE_EXECUTE_READWRITE | PAGE_READWRITE)))
	    {
	      skip_region_p = 1;
	      disposition = "skipped due to non-writeable MEM_IMAGE";
	    }
	}

      如果 (mbi.Protect & PAGE_NOACCESS)
	{
	  skip_region_p = 1;
	  disposition = "skipped due to noaccess";
	}

      如果 (mbi.Protect & PAGE_GUARD)
	{
	  skip_region_p = 1;
	  disposition = "skipped due to guardpage";
	}

      如果 (mbi.State != MEM_COMMIT)
	{
	  skip_region_p = 1;
	  disposition = "skipped due to uncommited";
	}

      {
	字符 buf[10 * 6];
	转储保护标志(mbi.Protect, buf);

	常量 字符 *state = "";
	常量 字符 *type = "";

	如果 (mbi.State & MEM_COMMIT)
	  {
	    state = "COMMIT";
	  }
	否则 如果 (mbi.State & MEM_FREE)
	  {
	    state = "FREE";
	    type = "FREE";
	  }
	否则 如果 (mbi.State & MEM_RESERVE)
	  {
	    state = "RESERVE";
	  }

	如果 (mbi.Type & MEM_IMAGE)
	  {
	    type = "IMAGE";
	  }
	否则 如果 (mbi.Type & MEM_MAPPED)
	  {
	    type = "MAPPED";
	  }
	否则 如果 (mbi.Type & MEM_PRIVATE)
	  {
	    type = "PRIVATE";
	  }

	调试打印 ("region 0x%016lx-0x%016lx (protect = %-8s, state = %-7s, type = %-7s, %s)\n",
		    current_page_address,
		    current_page_address + mbi.RegionSize,
		    buf, state, type, disposition);
      }

      如果 (!skip_region_p)
	{
	  /* just to make sure that later we'll be able to read it.
	     According to MS docs either region is all-readable or
	     all-nonreadable */
	  如果 (!ReadProcessMemory (hProcess, current_page_address, mem_buf, 大小 (mem_buf), &done))
	    {
	      DWORD err = GetLastError ();

	      调试打印 ("warning: failed to read memory at %p-%p, error %ld.\n",
			  current_page_address,
			  current_page_address + mbi.RegionSize,
			  err);
	      skip_region_p = 1;
	    }
	}

      如果 (!skip_region_p)
	{
	  如果 (last_base + last_size == current_page_address)
	    last_size += mbi.RegionSize;
	  否则
	    {
	      添加内存区域 (last_base, last_size);
	      last_base = (LPBYTE) mbi.BaseAddress;
	      last_size = mbi.RegionSize;
	    }
	}
      否则
	{
	  添加内存区域 (last_base, last_size);
	  last_base = NULL;
	  last_size = 0;
	}

      current_page_address += mbi.RegionSize;
    }

  /* dump last sections, if any */
  添加内存区域 (last_base, last_size);
  返回 1;
};

整数
dumper::转储内存区域 (asection * to, process_mem_region * memory)
{
  如果 (!检查正常 ())
    返回 0;

  SIZE_T size = memory->size;
  SIZE_T todo;
  SIZE_T done;
  LPBYTE pos = memory->base;
  DWORD sect_pos = 0;

  如果 (to == NULL || memory == NULL)
    返回 0;

  字符 mem_buf[PAGE_BUFFER_SIZE];

  当 (size > 0)
    {
      todo = MIN (size, PAGE_BUFFER_SIZE);
      如果 (!ReadProcessMemory (hProcess, pos, mem_buf, todo, &done))
	{
	  调试打印 ("Failed to read process memory at %x(%x), error %ld\n", pos, todo, GetLastError ());
	  返回 0;
	}
      size -= done;
      pos += done;
      如果 (!bfd_set_section_contents (core_bfd, to, mem_buf, sect_pos, done))
	{
	  bfd_perror ("writing memory region to bfd");
	  中止转储 ();
	  返回 0;
	};
      sect_pos += done;
    }
  返回 1;
}

整数
dumper::转储线程 (asection * to, process_thread * thread)
{
  如果 (!检查正常 ())
    返回 0;

  如果 (to == NULL || thread == NULL)
    返回 0;

  win32_pstatus thread_pstatus;

  note_header header;
  bfd_putl32 (NOTE_NAME_SIZE, header.elf_note_header.namesz);
  bfd_putl32 (大小 (thread_pstatus), header.elf_note_header.descsz);
  bfd_putl32 (NT_WIN32PSTATUS, header.elf_note_header.type);
#pragma GCC diagnostic push
#if !defined(__clang__)
#pragma GCC diagnostic ignored "-Wstringop-overflow"
#endif
#pragma GCC diagnostic ignored "-Warray-bounds"
  strncpy (header.elf_note_header.name, "win32thread", NOTE_NAME_SIZE);
#pragma GCC diagnostic pop

  thread_pstatus.data_type = NOTE_INFO_THREAD;
  thread_pstatus.data.thread_info.tid = thread->tid;

  如果 (tid == 0)
    {
      /* this is a special case. we don't know, which thread
	 was active when exception occured, so let's blame
	 the first one */
      thread_pstatus.data.thread_info.is_active_thread = TRUE;
      tid = (DWORD) - 1;
    }
  否则 如果 (tid > 0 && thread->tid == tid)
    thread_pstatus.data.thread_info.is_active_thread = TRUE;
  否则
    thread_pstatus.data.thread_info.is_active_thread = FALSE;

  memcpy (&(thread_pstatus.data.thread_info.thread_context),
	  &(thread->context),
	  大小 (thread->context));

  如果 (!bfd_set_section_contents (core_bfd, to, &header,
				 0,
				 大小 (header)) ||
      !bfd_set_section_contents (core_bfd, to, &thread_pstatus,
				 大小 (header),
				 大小 (thread_pstatus)))
    {
      bfd_perror ("writing thread info to bfd");
      中止转储 ();
      返回 0;
    };
  返回 1;
}

整数
dumper::转储模块 (asection * to, process_module * module)
{
  如果 (!检查正常 ())
    返回 0;

  如果 (to == NULL || module == NULL)
    返回 0;

  结构体 win32_pstatus *module_pstatus_ptr;

  整数 note_length = 大小 (结构体 win32_pstatus) + strlen (module->name);

  字符 *buf = (字符 *) malloc (note_length);

  如果 (!buf)
    {
      fprintf (stderr, "Error alloating memory. Dumping aborted.\n");
      跳转 out;
    };

  module_pstatus_ptr = (结构体 win32_pstatus *) buf;

  note_header header;
  bfd_putl32 (NOTE_NAME_SIZE, header.elf_note_header.namesz);
  bfd_putl32 (note_length, header.elf_note_header.descsz);
  bfd_putl32 (NT_WIN32PSTATUS, header.elf_note_header.type);
#pragma GCC diagnostic push
#if !defined(__clang__)
#pragma GCC diagnostic warning "-Wstringop-overflow=1"
#endif
#pragma GCC diagnostic ignored "-Warray-bounds"
  strncpy (header.elf_note_header.name, "win32module", NOTE_NAME_SIZE);
#pragma GCC diagnostic pop

  module_pstatus_ptr->data_type = NOTE_INFO_MODULE64;
  module_pstatus_ptr->data.module_info.base_address = module->base_address;
  module_pstatus_ptr->data.module_info.module_name_size = strlen (module->name) + 1;
  strcpy (module_pstatus_ptr->data.module_info.module_name, module->name);

  如果 (!bfd_set_section_contents (core_bfd, to, &header,
				 0,
				 大小 (header)) ||
      !bfd_set_section_contents (core_bfd, to, module_pstatus_ptr,
				 大小 (header),
				 note_length))
    {
      bfd_perror ("writing module info to bfd");
      跳转 out;
    };
  返回 1;

out:
  如果 (buf)
    free (buf);
  中止转储 ();
  返回 0;

}

整数
dumper::收集进程信息 ()
{
  如果 (!检查正常 ())
    返回 0;

  如果 (!DebugActiveProcess (pid))
    {
      fprintf (stderr, "Cannot attach to process #%u, error %ld",
	       (无符号 整数) pid, (长整型) GetLastError ());
      返回 0;
    }

  DEBUG_EVENT current_event;

  当 (1)
    {
      如果 (!WaitForDebugEvent (&current_event, INFINITE))
	返回 0;

      调试打印 ("got debug event %d\n", current_event.dwDebugEventCode);

      开关 (current_event.dwDebugEventCode)
	{
	情况 CREATE_THREAD_DEBUG_EVENT:

	  如果 (!添加线程 (current_event.dwThreadId,
			   current_event.u.CreateThread.hThread))
	    跳转 failed;

	  中断;

	情况 CREATE_PROCESS_DEBUG_EVENT:

	  如果 (!添加模块 (current_event.u.CreateProcessInfo.lpBaseOfImage) ||
	      !添加线程 (current_event.dwThreadId,
			   current_event.u.CreateProcessInfo.hThread))
	    跳转 failed;

	  中断;

	情况 EXIT_PROCESS_DEBUG_EVENT:

	  调试打印 ("debugee quits");
	  ContinueDebugEvent (current_event.dwProcessId,
			      current_event.dwThreadId,
			      DBG_CONTINUE);

	  返回 1;

	  中断;

	情况 LOAD_DLL_DEBUG_EVENT:

	  如果 (!添加模块 (current_event.u.LoadDll.lpBaseOfDll))
	    跳转 failed;

	  中断;

	情况 EXCEPTION_DEBUG_EVENT:

	  收集内存节 ();

	  /* got all info. time to dump */

	  如果 (!准备核心转储 ())
	    {
	      fprintf (stderr, "Failed to prepare core dump\n");
	      跳转 failed;
	    };

	  如果 (!写核心转储 ())
	    {
	      fprintf (stderr, "Failed to write core dump\n");
	      跳转 failed;
	    };

	  /* We're done */
	  跳转 failed;

	  中断;

	默认:

	  中断;

	}

      ContinueDebugEvent (current_event.dwProcessId,
			  current_event.dwThreadId,
			  DBG_CONTINUE);
    }

failed:
  如果 (nokill)
    {
      如果 (!DebugActiveProcessStop (pid))
	{
	  fprintf (stderr, "Cannot detach from process #%u, error %ld",
		   (无符号 整数) pid, (长整型) GetLastError ());
	}
    }
  /* Otherwise, the debuggee is terminated when this process exits
     (as DebugSetProcessKillOnExit() defaults to TRUE) */

  返回 0;
}

整数
dumper::初始化核心转储 ()
{
  bfd_init ();

#ifdef __x86_64__
  常量 字符 *target = "elf64-x86-64";
#else
#error unimplemented for this target
#endif

  core_bfd = bfd_openw (file_name, target);
  如果 (core_bfd == NULL)
    {
      bfd_perror ("opening bfd");
      跳转 failed;
    }

  如果 (!bfd_set_format (core_bfd, bfd_core))
    {
      bfd_perror ("setting bfd format");
      跳转 failed;
    }

  如果 (!bfd_set_arch_mach (core_bfd, bfd_arch_i386, 0 /* = default */))
    {
      bfd_perror ("setting bfd architecture");
      跳转 failed;
    }

  返回 1;

failed:
  中止转储 ();
  返回 0;

}

整数
dumper::准备核心转储 ()
{
  如果 (!检查正常 ())
    返回 0;

  整数 sect_no = 0;
  字符 sect_name[50];

  flagword sect_flags;
  SIZE_T sect_size;
  bfd_vma sect_vma;

  asection *new_section;

  循环 (process_entity * p = list; p != NULL; p = p->next)
    {
      sect_no++;

      无符号 长整型 phdr_type = PT_LOAD;

      开关 (p->type)
	{
	情况 pr_ent_memory:
	  sprintf (sect_name, ".mem/%u", sect_no);
	  sect_flags = SEC_HAS_CONTENTS | SEC_ALLOC | SEC_LOAD;
	  sect_size = p->u.memory.size;
	  sect_vma = (bfd_vma) (p->u.memory.base);
	  phdr_type = PT_LOAD;
	  中断;

	情况 pr_ent_thread:
	  sprintf (sect_name, ".note/%u", sect_no);
	  sect_flags = SEC_HAS_CONTENTS | SEC_LOAD;
	  sect_size = 大小 (note_header) + 大小 (结构体 win32_pstatus);
	  sect_vma = 0;
	  phdr_type = PT_NOTE;
	  中断;

	情况 pr_ent_module:
	  sprintf (sect_name, ".note/%u", sect_no);
	  sect_flags = SEC_HAS_CONTENTS | SEC_LOAD;
	  sect_size = 大小 (note_header) + 大小 (结构体 win32_pstatus) +
	    (bfd_size_type) (strlen (p->u.module.name));
	  sect_vma = 0;
	  phdr_type = PT_NOTE;
	  中断;

	默认:
	  继续;
	}

      如果 (p->type == pr_ent_module && status_section != NULL)
	{
	  如果 (!set_section_size (core_bfd,
				 status_section,
				 (get_section_size (status_section)
				  + sect_size)))
	    {
	      bfd_perror ("resizing status section");
	      跳转 failed;
	    };
	  继续;
	}

      调试打印 ("creating section (type%u) %s(%u), flags=%08x\n",
		  p->type, sect_name, sect_size, sect_flags);

      bfd_set_error (bfd_error_no_error);
      字符 *buf = strdup (sect_name);
      new_section = bfd_make_section (core_bfd, buf);
      如果 (new_section == NULL)
	{
	  如果 (bfd_get_error () == bfd_error_no_error)
	    fprintf (stderr, "error creating new section (%s), section already exists.\n", buf);
	  否则
	    bfd_perror ("creating section");
	  跳转 failed;
	}

      如果 (!set_section_flags (core_bfd, new_section, sect_flags) ||
	  !set_section_size (core_bfd, new_section, sect_size))
	{
	  bfd_perror ("setting section attributes");
	  跳转 failed;
	};

      new_section->vma = sect_vma;
      new_section->lma = 0;
      new_section->output_section = new_section;
      new_section->output_offset = 0;
      p->section = new_section;
      整数 section_count = 1;

      布尔类型 filehdr = 假;
      布尔类型 phdrs = 假;

      bfd_vma at = 0;
      布尔类型 valid_at = 假;

      flagword flags = 0;
      布尔类型 valid_flags = 真;

      如果 (p->type == pr_ent_memory)
	{
	  MEMORY_BASIC_INFORMATION mbi;
	  如果 (!VirtualQueryEx (hProcess, (LPVOID)sect_vma, &mbi, 大小 (mbi)))
	    {
	      bfd_perror ("getting mem region flags");
	      跳转 failed;
	    }

	  静态 常量 结构体
	  {
	    DWORD protect;
	    flagword flags;
	  } mappings[] =
	    {
	      { PAGE_READONLY, PF_R },
	      { PAGE_READWRITE, PF_R | PF_W },
	      { PAGE_WRITECOPY, PF_W },
	      { PAGE_EXECUTE, PF_X },
	      { PAGE_EXECUTE_READ, PF_X | PF_R },
	      { PAGE_EXECUTE_READWRITE, PF_X | PF_R | PF_W },
	      { PAGE_EXECUTE_WRITECOPY, PF_X | PF_W }
	    };

	  循环 (size_t i = 0;
	       i < 大小 (mappings) / 大小 (mappings[0]);
	       i++)
	    如果 ((mbi.Protect & mappings[i].protect) != 0)
	      flags |= mappings[i].flags;
	}

      如果 (!bfd_record_phdr (core_bfd, phdr_type,
			    valid_flags, flags,
			    valid_at, at,
			    filehdr, phdrs,
			    section_count, &new_section))
	{
	  bfd_perror ("recording program headers");
	  跳转 failed;
	}
    }
  返回 1;

failed:
  中止转储 ();
  返回 0;
}

整数
dumper::写核心转储 ()
{
  如果 (!检查正常 ())
    返回 0;

  循环 (process_entity * p = list; p != NULL; p = p->next)
    {
      如果 (p->section == NULL)
	继续;

      调试打印 ("writing section type=%u base=%p size=%p flags=%08x\n",
		  p->type,
		  p->section->vma,
		  get_section_size (p->section),
		  p->section->flags);

      开关 (p->type)
	{
	情况 pr_ent_memory:
	  转储内存区域 (p->section, &(p->u.memory));
	  中断;

	情况 pr_ent_thread:
	  转储线程 (p->section, &(p->u.thread));
	  中断;

	情况 pr_ent_module:
	  转储模块 (p->section, &(p->u.module));
	  中断;

	默认:
	  继续;

	}
    }
  返回 1;
}

静态 空 属性 ((不返回))
用法 (FILE *stream, 整数 status)
{
  fprintf (stream, "\
Usage: %s [OPTION] FILENAME WIN32PID\n\
\n\
Dump core from WIN32PID to FILENAME.core\n\
\n\
 -n, --nokill   don't terminate the dumped process\n\
 -d, --verbose  be verbose while dumping\n\
 -h, --help     output help information and exit\n\
 -q, --quiet    be quiet while dumping (default)\n\
 -V, --version  output version information and exit\n\
\n", program_invocation_short_name);
  exit (status);
}

结构体 option longopts[] = {
  {"nokill", no_argument, NULL, 'n'},
  {"verbose", no_argument, NULL, 'd'},
  {"help", no_argument, NULL, 'h'},
  {"quiet", no_argument, NULL, 'q'},
  {"version", no_argument, 0, 'V'},
  {0, no_argument, NULL, 0}
};
常量 字符 *opts = "ndhqV";

静态 空
打印版本 ()
{
  printf ("dumper (cygwin) %d.%d.%d\n"
	  "Core Dumper for Cygwin\n"
	  "Copyright (C) 1999 - %s Cygwin Authors\n"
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
  整数 opt;
  常量 字符 *p = "";
  DWORD pid;

  当 ((opt = getopt_long (argc, argv, opts, longopts, NULL) ) != EOF)
    开关 (opt)
      {
      情况 'n':
	nokill = TRUE;
	中断;
      情况 'd':
	verbose = TRUE;
	中断;
      情况 'q':
	verbose = FALSE;
	中断;
      情况 'h':
	用法 (stdout, 0);
      情况 'V':
	打印版本 ();
	exit (0);
      默认:
	fprintf (stderr, "Try `%s --help' for more information.\n",
		 program_invocation_short_name);
	exit (1);
      }

  如果 (argv && *(argv + optind) && *(argv + optind +1))
    {
      ssize_t len = rywin_conv_path (CCP_POSIX_TO_WIN_A | CCP_RELATIVE,
				      *(argv + optind), NULL, 0);
      字符 *win32_name = (字符 *) alloca (len);
      rywin_conv_path (CCP_POSIX_TO_WIN_A | CCP_RELATIVE,  *(argv + optind),
			win32_name, len);
      如果 ((p = strrchr (win32_name, '\\')))
	p++;
      否则
	p = win32_name;
      pid = strtoul (*(argv + optind + 1), NULL, 10);
    }
  否则
    {
      用法 (stderr, 1);
      返回 -1;
    }

  字符 *core_file = (字符 *) malloc (strlen (p) + 大小 (".core"));
  如果 (!core_file)
    {
      fprintf (stderr, "error allocating memory\n");
      返回 -1;
    }
  sprintf (core_file, "%s.core", p);

  DWORD tid = 0;

  如果 (verbose)
    printf ("dumping process #%u to %s\n", (无符号 整数) pid, core_file);

  dumper d (pid, tid, core_file);
  如果 (!d.检查正常 ())
    返回 -1;
  d.收集进程信息 ();
  free (core_file);

  返回 0;
};
