/* hookapi.cc

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include <stdlib.h>
#include <sys/param.h>
#include "ntdll.h"
#include "cygerrno.h"
#include "security.h"
#include "path.h"
#include "fhandler.h"
#include "dtable.h"
#include "cygheap.h"

#define rva(coerce, base, addr) (coerce) ((char *) (base) + (addr))
#define rvacyg(coerce, addr) rva (coerce, cygwin_hmodule, addr)

结构体 function_hook
{
  常量 字符 *name;	// Function name, e.g. "DirectDrawCreateEx".
  常量 空 *hookfn;	// Address of your function.
  空 *origfn;		// Stored by HookAPICalls, the address of the original function.
};

/* Given an HMODULE, returns a pointer to the PE header. */
静态 PIMAGE_NT_HEADERS
PEHeaderFromHModule (HMODULE hModule)
{
  如果 (PIMAGE_DOS_HEADER (hModule) ->e_magic != IMAGE_DOS_SIGNATURE)
    返回 NULL;

  PIMAGE_NT_HEADERS pNTHeader =
	PIMAGE_NT_HEADERS (PBYTE (hModule)
			   + PIMAGE_DOS_HEADER (hModule) ->e_lfanew);
  如果 (pNTHeader->Signature != IMAGE_NT_SIGNATURE)
    返回 NULL;

  /* Return valid PIMAGE_NT_HEADERS only for supported architectures. */
  开关 (pNTHeader->FileHeader.Machine)
    {
    情况 IMAGE_FILE_MACHINE_AMD64:
      中断;
    默认:
      返回 NULL;
    }

  返回 pNTHeader;
}

静态 长整型
rvadelta (PIMAGE_NT_HEADERS pnt, DWORD import_rva, DWORD &max_size)
{
  PIMAGE_SECTION_HEADER section = (PIMAGE_SECTION_HEADER) (pnt + 1);
  循环 (整数 i = 0; i < pnt->FileHeader.NumberOfSections; i++)
    如果 (section[i].VirtualAddress <= import_rva
	&& (section[i].VirtualAddress + section[i].Misc.VirtualSize) > import_rva)
      {
	max_size = section[i].SizeOfRawData
		   - (import_rva - section[i].VirtualAddress);
	返回 section[i].VirtualAddress - section[i].PointerToRawData;
      }
  返回 -1;
}

/* This function is only used for the current architecture.
   Just the size of the IMAGE_THUNK_DATA Function member differs. */
静态 空 *
putmem (PIMAGE_THUNK_DATA pi, 常量 空 *hookfn)
{
#define THUNK_FUNC_TYPE ULONGLONG

  DWORD ofl;
  如果 (!VirtualProtect (pi, 大小 (THUNK_FUNC_TYPE), PAGE_READWRITE, &ofl) )
    返回 NULL;

  空 *origfn = (空 *) pi->u1.Function;
  pi->u1.Function = (THUNK_FUNC_TYPE) hookfn;

  VirtualProtect (pi, 大小 (THUNK_FUNC_TYPE), ofl, &ofl);
  返回 origfn;
}

/* Builds stubs for and redirects the IAT for one DLL (pImportDesc)
   This function is only used for the current architecture. */

静态 布尔类型
RedirectIAT (function_hook& fh, PIMAGE_IMPORT_DESCRIPTOR pImportDesc,
	     HMODULE hm)
{
  // If no import names table, we can't redirect this, so bail
  如果 (pImportDesc->OriginalFirstThunk == 0)
      返回 假;

  /* import address table */
  PIMAGE_THUNK_DATA pt = rva (PIMAGE_THUNK_DATA, hm, pImportDesc->FirstThunk);
  /* import names table */
  PIMAGE_THUNK_DATA pn = rva (PIMAGE_THUNK_DATA, hm, pImportDesc->OriginalFirstThunk);

  /* Scan through the IAT, completing the stubs and redirecting the IAT
     entries to point to the stubs. */
  循环 (PIMAGE_THUNK_DATA pi = pt; pn->u1.Ordinal; pi++, pn++)
    {
      如果 (IMAGE_SNAP_BY_ORDINAL (pn->u1.Ordinal) )
	继续;

      /* import by name */
      PIMAGE_IMPORT_BY_NAME pimp = rva (PIMAGE_IMPORT_BY_NAME, hm, pn->u1.AddressOfData);

      如果 (strcmp (fh.name, (字符 *) pimp->Name) == 0)
	{
	  fh.origfn = putmem (pi, fh.hookfn);
	  如果 (!fh.origfn)
	    返回 假;
	  hook_chain *hc;
	  循环 (hc = &cygheap->hooks; hc->next; hc = hc->next)
	    继续;
	  hc->next = (hook_chain *) cmalloc_abort (HEAP_1_HOOK, 大小 (hook_chain));
	  hc->next->loc = (空 **) pi;
	  hc->next->func = fh.hookfn;
	  hc->next->next = NULL;
	  中断;
      }
  }

  返回 真;
}

/* This function is only used for the current architecture. */
静态 空
get_export (function_hook& fh)
{
  PIMAGE_DOS_HEADER pdh = (PIMAGE_DOS_HEADER) cygwin_hmodule;
  如果 (pdh->e_magic != IMAGE_DOS_SIGNATURE)
    返回;
  PIMAGE_NT_HEADERS pnt = (PIMAGE_NT_HEADERS) ((字符 *) pdh + pdh->e_lfanew);
  如果 (pnt->Signature != IMAGE_NT_SIGNATURE || pnt->FileHeader.SizeOfOptionalHeader == 0)
    返回;
  PIMAGE_EXPORT_DIRECTORY pexp =
    rvacyg (PIMAGE_EXPORT_DIRECTORY,
	 pnt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress);
  如果 (!pexp)
    返回;

  PDWORD pfuncs = rvacyg (PDWORD, pexp->AddressOfFunctions);
  PDWORD pnames = rvacyg (PDWORD, pexp->AddressOfNames);
  循环 (DWORD i = 0; i < pexp->NumberOfNames; i++)
    如果 (strcmp (fh.name, rvacyg (字符 *, pnames[i])) == 0)
      {
	fh.origfn = rvacyg (空 *, pfuncs[i]);
	中断;
      }
}

静态 常量 字符 *
makename (常量 字符 *name, 字符 *&buf, 整数& i, 整数 inc)
{
  i += inc;
  静态 常量 字符 *testers[] = {"NOTUSED", "64", "32"};
  如果 (i < 0 || i >= (整数) (大小 (testers) / 大小 (testers[0])))
    返回 NULL;
  如果 (i)
    {
      __small_sprintf (buf, "_%s%s", name, testers[i]);
      name = buf;
    }
  返回 name;
}

静态 HMODULE
remap (PIMAGE_IMPORT_DESCRIPTOR &pdfirst, 长整型 &delta, HANDLE hc,
       DWORD importRVA, DWORD importRVASize, DWORD importRVAMaxSize)
{
  /* If h is not NULL, the calling function only mapped at most the first
     64K of the image.  The IAT is usually at the end of the image, so
     what we do here is to map the IAT into our address space if it doesn't
     reside in the first 64K anyway.  The offset must be a multiple of the
     allocation granularity, though, so we have to map a bit more. */
  HMODULE map;
  DWORD offset = rounddown (importRVA, wincap.allocation_granularity ());
  /* But that's not all, unfortunately.  Apparently there's a difference
     between the importRVASize of applications built with gcc and those
     built with Visual Studio.  When built with gcc, importRVASize contains
     the size of the import RVA table plus the size of the referenced
     string table with the DLL names.  When built with VS, it only contains
     the size of the naked import RVA table.  The following code handles
     the situation.  importRVAMaxSize contains the size of the remainder
     of the section.  If the difference between importRVAMaxSize and
     importRVASize is less than 64K, we just use importRVAMaxSize to
     compute the size of the memory map.  Otherwise the executable may be
     very big.  In that case we only map the import RVA table and ... */
  DWORD size = importRVA - offset + ((importRVAMaxSize - importRVASize
				      <= wincap.allocation_granularity ())
				     ? importRVAMaxSize : importRVASize);
  map = (HMODULE) MapViewOfFile (hc, FILE_MAP_READ, 0, offset, size);
  如果 (!map)
    返回 NULL;
  pdfirst = rva (PIMAGE_IMPORT_DESCRIPTOR, map, importRVA - offset);
  /* ... carefully check the required size to fit the string table into
     the map as well.  Allow NAME_MAX bytes for the DLL name, but don't
     go beyond the remainder of the section. */
  如果 (importRVAMaxSize - importRVASize > wincap.allocation_granularity ())
    {
      DWORD newsize = size;
      循环 (PIMAGE_IMPORT_DESCRIPTOR pd = pdfirst; pd->FirstThunk; pd++)
	如果 (pd->Name - delta - offset + (NAME_MAX + 1) > newsize)
	  newsize = pd->Name - delta - offset + (NAME_MAX + 1);
      如果 (newsize > size)
	{
	  如果 (newsize > importRVA - offset + importRVAMaxSize)
	    newsize = importRVA - offset + importRVAMaxSize;
	  UnmapViewOfFile (map);
	  map = (HMODULE) MapViewOfFile (hc, FILE_MAP_READ, 0, offset, newsize);
	  如果 (!map)
	    返回 NULL;
	  pdfirst = rva (PIMAGE_IMPORT_DESCRIPTOR, map, importRVA - offset);
	}
    }
  delta += offset;
  返回 map;
}

/* Find first missing dll in a given executable.
   FIXME: This is not foolproof since it doesn't look for dlls in the
   same directory as the given executable, like Windows.  Instead it
   searches for dlls in the context of the current executable.
   It also only finds direct dependencies, not indirect ones. */
常量 字符 *
find_first_notloaded_dll (path_conv& pc)
{
  常量 字符 *res = "?";
  HANDLE hc = NULL;
  HMODULE hm = NULL;
  OBJECT_ATTRIBUTES attr;
  IO_STATUS_BLOCK io;
  HANDLE h;
  NTSTATUS status;
  LARGE_INTEGER size;
  PIMAGE_NT_HEADERS pExeNTHdr;
  DWORD importRVA, importRVASize, importRVAMaxSize;
  HMODULE map;
  长整型 delta;

  status = NtOpenFile (&h, SYNCHRONIZE | GENERIC_READ,
		       pc.get_object_attr (attr, sec_none_nih),
		       &io, FILE_SHARE_VALID_FLAGS,
		       FILE_SYNCHRONOUS_IO_NONALERT
		       | FILE_OPEN_FOR_BACKUP_INTENT
		       | FILE_NON_DIRECTORY_FILE);
  如果 (!NT_SUCCESS (status))
    跳转 out;
  /* Just as in hook_or_detect_cygwin below, we have to take big executables
     into account.  That means, we must not try to map the entire file, since
     there's no guarantee that the current process has enough VM in one block
     left for this mapping.  The offset computation below ignores very big
     executables for now.  In theory, since the import RVA table appears to
     be more or less at the end of the data section, independent of the used
     compiler, that shouldn't matter. */
  如果 (!GetFileSizeEx (h, &size))
    {
      NtClose (h);
      跳转 out;
    }
  如果 (size.QuadPart > (LONGLONG) wincap.allocation_granularity ())
    size.LowPart = wincap.allocation_granularity ();
  hc = CreateFileMapping (h, &sec_none_nih, PAGE_READONLY, 0, 0, NULL);
  NtClose (h);
  如果 (!hc)
    跳转 out;
  hm = (HMODULE) MapViewOfFile(hc, FILE_MAP_READ, 0, 0, size.LowPart);
  如果 (!hm)
    跳转 out;

  pExeNTHdr = PEHeaderFromHModule (hm);
  如果 (!pExeNTHdr)
    跳转 out;

  importRVA = pExeNTHdr->OptionalHeader.DataDirectory
			[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
  importRVASize = pExeNTHdr->OptionalHeader.DataDirectory
			[IMAGE_DIRECTORY_ENTRY_IMPORT].Size;
  如果 (!importRVA)
    跳转 out;

  delta = rvadelta (pExeNTHdr, importRVA, importRVAMaxSize);
  如果 (delta < 0)
    跳转 out;
  importRVA -= delta;
  map = NULL;

  PIMAGE_IMPORT_DESCRIPTOR pdfirst;

  如果 (importRVA + importRVAMaxSize > wincap.allocation_granularity ())
    {
      map = remap (pdfirst, delta, hc, importRVA, importRVASize,
		   importRVAMaxSize);
      如果 (!map)
	跳转 out;
    }
  否则
    pdfirst = rva (PIMAGE_IMPORT_DESCRIPTOR, hm, importRVA);

  /* Iterate through each import descriptor, and check if DLL can be loaded. */
  循环 (PIMAGE_IMPORT_DESCRIPTOR pd = pdfirst; pd->FirstThunk; pd++)
    {
      常量 字符 *lib = rva (PSTR, map ?: hm, pd->Name - delta);
      如果 (!LoadLibraryEx (lib, NULL, DONT_RESOLVE_DLL_REFERENCES
				     | LOAD_LIBRARY_AS_DATAFILE))
	{
	  静态 字符 buf[MAX_PATH];
	  strlcpy (buf, lib, MAX_PATH);
	  res = buf;
	}
    }
  如果 (map)
    UnmapViewOfFile (map);

out:
  如果 (hm)
    UnmapViewOfFile (hm);
  如果 (hc)
    CloseHandle (hc);

  返回 res;
}

// Top level routine to find the EXE's imports and redirect them
空 *
hook_or_detect_cygwin (常量 字符 *name, 常量 空 *fn, WORD& subsys, HANDLE h)
{
  HMODULE hm = fn ? GetModuleHandle (NULL) : (HMODULE) name;
  PIMAGE_NT_HEADERS pExeNTHdr = PEHeaderFromHModule (hm);

  /* Shortcut.  We don't have to do anything further from here, if the
     executable's architecture doesn't match. */
  如果 (!pExeNTHdr)
    返回 NULL;

  DWORD importRVA, importRVASize;
  subsys = pExeNTHdr->OptionalHeader.Subsystem;
  importRVA = pExeNTHdr->OptionalHeader.DataDirectory
			[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
  importRVASize = pExeNTHdr->OptionalHeader.DataDirectory
			[IMAGE_DIRECTORY_ENTRY_IMPORT].Size;
  如果 (!importRVA)
    返回 NULL;

  DWORD importRVAMaxSize = 0;
  长整型 delta = fn ? 0 : rvadelta (pExeNTHdr, importRVA, importRVAMaxSize);
  如果 (delta < 0)
    返回 NULL;
  importRVA -= delta;

  // Convert imports RVA to a usable pointer
  PIMAGE_IMPORT_DESCRIPTOR pdfirst;
  字符 *map = NULL;
  如果 (h && importRVA + importRVAMaxSize > wincap.allocation_granularity ())
    {
      map = (字符 *) remap (pdfirst, delta, h, importRVA, importRVASize,
			    importRVAMaxSize);
      如果 (!map)
	返回 NULL;
    }
  否则
    pdfirst = rva (PIMAGE_IMPORT_DESCRIPTOR, hm, importRVA);

  function_hook fh;
  fh.origfn = NULL;
  fh.hookfn = fn;
  字符 *buf = NULL;
  如果 (fn)
    buf = (字符 *) alloca (strlen (name) + 大小 ("_64"));
  整数 i = 0;
  // Iterate through each import descriptor, and redirect if appropriate
  循环 (PIMAGE_IMPORT_DESCRIPTOR pd = pdfirst; pd->FirstThunk; pd++)
    {
      如果 (!ascii_strcasematch (rva (PSTR, map ?: (字符 *) hm, pd->Name - delta),
#ifdef __日月系统__
			       RYWIN_RUNTIME_DLL))
#else
			       "cygwin1.dll"))
#endif
	继续;
      如果 (!fn)
	{
	  /* Just checking if executable used cygwin1.dll. */
	  如果 (map)
	    UnmapViewOfFile (map);
	  返回 (空 *) "found it";
	}
      i = -1;
      当 (!fh.origfn && (fh.name = makename (name, buf, i, 1)))
	RedirectIAT (fh, pd, hm);
      如果 (fh.origfn)
	中断;
    }

  如果 (map)
    UnmapViewOfFile (map);
  如果 (!fn)
    返回 NULL;

  当 (!fh.origfn && (fh.name = makename (name, buf, i, -1)))
    get_export (fh);

  返回 fh.origfn;
}

/* Hook a function in any DLL such as kernel32.dll */
/* The DLL must be loaded in advance. */
/* Used in fhandler_tty.cc */
空 *hook_api (常量 字符 *mname, 常量 字符 *name, 常量 空 *fn)
{
  HMODULE hm = GetModuleHandle (mname);
  PIMAGE_NT_HEADERS pExeNTHdr =
    rva (PIMAGE_NT_HEADERS, hm, PIMAGE_DOS_HEADER (hm)->e_lfanew);
  DWORD importRVA = pExeNTHdr->OptionalHeader.DataDirectory
    [IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
  PIMAGE_IMPORT_DESCRIPTOR pdfirst =
    rva (PIMAGE_IMPORT_DESCRIPTOR, hm, importRVA);
  循环 (PIMAGE_IMPORT_DESCRIPTOR pd = pdfirst; pd->FirstThunk; pd++)
    {
      如果 (pd->OriginalFirstThunk == 0)
	继续;
      PIMAGE_THUNK_DATA pt = rva (PIMAGE_THUNK_DATA, hm, pd->FirstThunk);
      PIMAGE_THUNK_DATA pn =
	rva (PIMAGE_THUNK_DATA, hm, pd->OriginalFirstThunk);
      循环 (PIMAGE_THUNK_DATA pi = pt; pn->u1.Ordinal; pi++, pn++)
	{
	  如果 (IMAGE_SNAP_BY_ORDINAL (pn->u1.Ordinal))
	    继续;
	  PIMAGE_IMPORT_BY_NAME pimp =
	    rva (PIMAGE_IMPORT_BY_NAME, hm, pn->u1.AddressOfData);
	  如果 (strcmp (name, (字符 *) pimp->Name) != 0)
	    继续;
	  空 *origfn = putmem (pi, fn);
	  返回 origfn;
	}
    }
  返回 NULL;
}

空
ld_preload ()
{
  字符 *p = getenv ("LD_PRELOAD");
  如果 (!p)
    返回;
  字符 *s = (字符 *) alloca (strlen (p) + 1);
  strcpy (s, p);
  字符 *here = NULL;
  循环 (p = strtok_r (s, ":\t\n", &here); p; p = strtok_r (NULL, ":\t\n", &here))
    {
      path_conv lib (p);
      WCHAR libname[lib.get_wide_win32_path_len () + 1];
      如果 (!LoadLibraryW (lib.get_wide_win32_path (libname)))
	{
	  __seterrno ();
	  api_fatal ("error while loading shared libraries: %s: "
		     "cannot open shared object file: %s", p,
		     strerror (get_errno ()));
	}
    }
}

空
fixup_hooks_after_fork ()
{
  循环 (hook_chain *hc = &cygheap->hooks; (hc = hc->next); )
    putmem ((PIMAGE_THUNK_DATA) hc->loc, hc->func);
}
