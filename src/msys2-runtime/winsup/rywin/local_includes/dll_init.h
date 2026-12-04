/* dll_init.h

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

结构体 per_module
{
  空 (**ctors)(空);
  空 (**dtors)(空);
  空 *data_start;
  空 *data_end;
  空 *bss_start;
  空 *bss_end;
  整数 (*main)(整数, 字符 **, 字符 **);
  per_module &运算符 = (per_process *p)
  {
    ctors = p->ctors;
    dtors = p->dtors;
    data_start = p->data_start;
    data_end = p->data_end;
    bss_start = p->bss_start;
    bss_end = p->bss_end;
    main = p->main;
    返回 *这个;
  }
  空 run_ctors ();
  空 run_dtors ();
};


类型定义 枚举
{
  DLL_NONE,
  DLL_SELF,	/* main-program.exe, cygwin1.dll */
  DLL_NATIVE,	/* dlopen'ed native DLLs.  reload after fork, but otherwise
		   do nothing, just as with DLL_SELF. */
  DLL_LINK,
  DLL_LOAD,
  DLL_ANY
} dll_type;

结构体 dll
{
  结构体 dll *next, *prev;
  per_module p;
  HMODULE handle;
  整数 count;
  布尔类型 has_dtors;
  dll_type type;
  长整型 ndeps;
  dll** deps;
  DWORD image_size;
  空* preferred_base;
  PWCHAR modname;
  FILE_INTERNAL_INFORMATION fii;
  PWCHAR forkable_ntname;
  WCHAR ntname[1]; /* must be the last data member */

  整数 init ();
  布尔类型 stat_real_file_once ();
  空 nominate_forkable (PCWCHAR);
  布尔类型 create_forkable ();
  空 run_dtors ()
  {
    如果 (has_dtors)
      {
	has_dtors = 0;
	p.run_dtors ();
      }
  }
  PWCHAR forkedntname ()
  {
    返回 forkable_ntname && *forkable_ntname ? forkable_ntname : ntname;
  }
};

#define MAX_DLL_BEFORE_INIT     100

类 dll_list
{
  布尔类型 forkables_supported ()
  {
    返回 cygwin_shared->forkable_hardlink_support >= 0;
  }
  DWORD forkables_dirx_size;
  布尔类型 forkables_created;
  PWCHAR forkables_dirx_ntname;
  PWCHAR forkables_mutex_name;
  HANDLE forkables_mutex;
  空 track_self ();
  dll *find_by_forkedntname (PCWCHAR ntname);
  size_t forkable_ntnamesize (dll_type, PCWCHAR fullntname, PCWCHAR modname);
  空 prepare_forkables_nomination ();
  空 update_forkables_needs ();
  布尔类型 update_forkables ();
  布尔类型 create_forkables ();
  空 denominate_forkables ();
  布尔类型 close_mutex ();
  空 try_remove_forkables (PWCHAR dirbuf, size_t dirlen, size_t dirbufsize);
  空 set_forkables_inheritance (布尔类型);
  空 request_forkables ();

  dll *end;
  dll *hold;
  dll_type hold_type;
  静态 muto protect;
  /* Use this buffer under loader lock conditions only. */
  静态 WCHAR NO_COPY nt_max_path_buffer[NT_MAX_PATH];
公开:
  静态 HANDLE ntopenfile (PCWCHAR ntname, NTSTATUS *pstatus = NULL,
			    ULONG openopts = 0, ACCESS_MASK access = 0,
			    HANDLE rootDir = NULL);
  静态 布尔类型 read_fii (HANDLE fh, PFILE_INTERNAL_INFORMATION pfii);
  静态 PWCHAR form_ntname (PWCHAR ntbuf, size_t bufsize, PCWCHAR name);
  静态 PWCHAR form_shortname (PWCHAR shortbuf, size_t bufsize, PCWCHAR name);
  静态 PWCHAR nt_max_path_buf ()
  {
    返回 nt_max_path_buffer;
  }
  静态 PCWCHAR buffered_shortname (PCWCHAR name)
  {
    form_shortname (nt_max_path_buffer, NT_MAX_PATH, name);
    返回 nt_max_path_buffer;
  }

  dll *main_executable;
  dll start;
  整数 loaded_dlls;
  整数 reload_on_fork;
  dll *运算符 [] (PCWCHAR ntname);
  dll *alloc (HINSTANCE, per_process *, dll_type);
  dll *find (空 *, 布尔类型 = 假);
  空 detach (空 *);
  空 init ();
  空 load_after_fork (HANDLE);
  空 reserve_space ();
  空 load_after_fork_impl (HANDLE, dll* which, 整数 retries);
  dll *find_by_modname (PCWCHAR modname);
  空 populate_deps (dll* d);
  空 topsort ();
  空 topsort_visit (dll* d, 布尔类型 goto_tail);
  空 append (dll* d);

  空 release_forkables ();
  空 cleanup_forkables ();
  布尔类型 setup_forkables (布尔类型 with_forkables)
  {
    如果 (!forkables_supported ())
      返回 真; /* no need to retry fork */
    如果 (forkables_created)
      /* Once created, use forkables in current
	 process chain on first fork try already. */
      with_forkables = 真;
    如果 (with_forkables)
      request_forkables ();
    返回 with_forkables;
  }

  dll *inext ()
  {
    当 ((hold = hold->next))
      如果 (hold_type == DLL_ANY || hold->type == hold_type)
	中断;
    返回 hold;
  }

  dll *istart (dll_type t)
  {
    hold_type = t;
    hold = &start;
    返回 inext ();
  }
  空 guard(布尔类型 lockit)
  {
    如果 (lockit)
      protect.acquire ();
    否则
      protect.release ();
  }
  友元 空 dll_global_dtors ();
  dll_list () { protect.init ("dll_list"); }
};

/* References:
   http://msdn.microsoft.com/en-us/windows/hardware/gg463125
   http://msdn.microsoft.com/en-us/library/ms809762.aspx
*/
结构体 pefile
{
  IMAGE_DOS_HEADER dos_hdr;

  字符* rva (ptrdiff_t offset) { 返回 (字符*) 这个 + offset; }
  PIMAGE_NT_HEADERS pe_hdr () { 返回 (PIMAGE_NT_HEADERS) rva (dos_hdr.e_lfanew); }
  PIMAGE_OPTIONAL_HEADER optional_hdr () { 返回 &pe_hdr ()->OptionalHeader; }
  PIMAGE_DATA_DIRECTORY idata_dir (DWORD which)
  {
    PIMAGE_OPTIONAL_HEADER oh = optional_hdr ();
    返回 (which < oh->NumberOfRvaAndSizes)? oh->DataDirectory + which : 0;
  }
};

外部 dll_list dlls;
空 dll_global_dtors ();

/* These probably belong in a newlib header but we can keep them here
   for now.  */
外部 "C" 整数 __cxa_atexit(空 (*)(空*), 空*, 空*);
外部 "C" 整数 __cxa_finalize(空*);
