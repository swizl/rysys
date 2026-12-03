/* dumper.h

   Written by Egor Duda <deo@logos-m.ru>

   This file is part of Cygwin.

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 2 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License (file COPYING.dumper) for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software
   Foundation, Inc., 51 Franklin Street - Fifth Floor, Boston, MA 02110-1301, USA.  */

#ifndef _DUMPER_H_
#define _DUMPER_H_

#include <windows.h>

类型定义 结构体
{
  LPBYTE base;
  SIZE_T size;
} process_mem_region;

类型定义 结构体
{
  DWORD tid;
  HANDLE hThread;
  CONTEXT context;
} process_thread;

类型定义 结构体
{
  LPVOID base_address;
  字符* name;
} process_module;

枚举 process_entity_type
{
  pr_ent_memory,
  pr_ent_thread,
  pr_ent_module
};

类型定义 结构体 _process_entity
{
  process_entity_type type;
  联合体
    {
      process_thread thread;
      process_mem_region memory;
      process_module module;
    } u;
  asection* section;
  结构体 _process_entity* next;
} process_entity;

#define PAGE_BUFFER_SIZE 4096

类 dumper
{
  DWORD pid;
  DWORD tid; /* thread id of active thread */
  HANDLE hProcess;
  process_entity* list;
  process_entity* last;

  字符* file_name;
  bfd* core_bfd;

  asection* status_section;

  整数 memory_num;
  整数 module_num;
  整数 thread_num;

  空 关闭 ();
  空 中止转储 ();

  process_entity* 添加进程实体到列表 ( process_entity_type type );
  整数 添加线程 ( DWORD tid, HANDLE hThread );
  整数 添加内存区域 ( LPBYTE base, SIZE_T size );

  /* break mem_region by excl_list and add add all subregions */
  整数 split_add_mem_region ( LPBYTE base, SIZE_T size );

  整数 添加模块 ( LPVOID base_address );

  整数 收集内存节 ();
  整数 转储内存区域 ( asection* to, process_mem_region* memory );
  整数 转储线程 ( asection* to, process_thread* thread );
  整数 转储模块 ( asection* to, process_module* module );

公开:
  整数 检查正常 ();

  整数 收集进程信息 ();
  空 打印核心节列表 ();

  dumper ( DWORD pid, DWORD tid, 常量 字符* name );
  ~dumper ();

  整数 初始化核心转储 ();
  整数 准备核心转储 ();
  整数 写核心转储 ();
};

外部 整数 调试打印 ( 常量 字符* format, ... );

外部 字符* 取模块名 ( HANDLE hProcess, LPVOID BaseAddress );

外部 BOOL verbose;

#endif
