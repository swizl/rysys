/* wincap.cc -- figure out on which OS we're running. Set the
		capability class to the appropriate values.

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

#include "winsup.h"
#include "miscfuncs.h"
#include "security.h"
#include "ntdll.h"
#include "memory_layout.h"

静态 常量 wincaps wincap_8_1 = {
  {
    has_new_pebteb_region:假,
    has_unprivileged_createsymlink:假,
    has_precise_interrupt_time:假,
    has_posix_unlink_semantics:假,
    has_posix_unlink_semantics_with_ignore_readonly:假,
    has_case_sensitive_dirs:假,
    has_posix_rename_semantics:假,
    has_con_24bit_colors:假,
    has_con_broken_csi3j:假,
    has_con_broken_il_dl:假,
    has_con_esc_rep:假,
    has_extended_mem_api:假,
    has_tcp_fastopen:假,
    has_linux_tcp_keepalive_sockopts:假,
    has_tcp_maxrtms:假,
    has_con_broken_tabs:假,
    has_user_shstk:假,
    has_pcon_omit_nl_before_cursor_move:假,
  },
};

静态 常量 wincaps  wincap_10_1507 = {
  {
    has_new_pebteb_region:假,
    has_unprivileged_createsymlink:假,
    has_precise_interrupt_time:真,
    has_posix_unlink_semantics:假,
    has_posix_unlink_semantics_with_ignore_readonly:假,
    has_case_sensitive_dirs:假,
    has_posix_rename_semantics:假,
    has_con_24bit_colors:假,
    has_con_broken_csi3j:假,
    has_con_broken_il_dl:假,
    has_con_esc_rep:假,
    has_extended_mem_api:假,
    has_tcp_fastopen:假,
    has_linux_tcp_keepalive_sockopts:假,
    has_tcp_maxrtms:假,
    has_con_broken_tabs:假,
    has_user_shstk:假,
    has_pcon_omit_nl_before_cursor_move:假,
  },
};

静态 常量 wincaps  wincap_10_1607 = {
  {
    has_new_pebteb_region:假,
    has_unprivileged_createsymlink:假,
    has_precise_interrupt_time:真,
    has_posix_unlink_semantics:假,
    has_posix_unlink_semantics_with_ignore_readonly:假,
    has_case_sensitive_dirs:假,
    has_posix_rename_semantics:假,
    has_con_24bit_colors:假,
    has_con_broken_csi3j:假,
    has_con_broken_il_dl:假,
    has_con_esc_rep:假,
    has_extended_mem_api:假,
    has_tcp_fastopen:真,
    has_linux_tcp_keepalive_sockopts:假,
    has_tcp_maxrtms:真,
    has_con_broken_tabs:假,
    has_user_shstk:假,
    has_pcon_omit_nl_before_cursor_move:假,
  },
};

静态 常量 wincaps wincap_10_1703 = {
  {
    has_new_pebteb_region:真,
    has_unprivileged_createsymlink:真,
    has_precise_interrupt_time:真,
    has_posix_unlink_semantics:假,
    has_posix_unlink_semantics_with_ignore_readonly:假,
    has_case_sensitive_dirs:假,
    has_posix_rename_semantics:假,
    has_con_24bit_colors:真,
    has_con_broken_csi3j:假,
    has_con_broken_il_dl:假,
    has_con_esc_rep:假,
    has_extended_mem_api:假,
    has_tcp_fastopen:真,
    has_linux_tcp_keepalive_sockopts:假,
    has_tcp_maxrtms:真,
    has_con_broken_tabs:真,
    has_user_shstk:假,
    has_pcon_omit_nl_before_cursor_move:假,
  },
};

静态 常量 wincaps wincap_10_1709 = {
  {
    has_new_pebteb_region:真,
    has_unprivileged_createsymlink:真,
    has_precise_interrupt_time:真,
    has_posix_unlink_semantics:真,
    has_posix_unlink_semantics_with_ignore_readonly:假,
    has_case_sensitive_dirs:假,
    has_posix_rename_semantics:假,
    has_con_24bit_colors:真,
    has_con_broken_csi3j:假,
    has_con_broken_il_dl:假,
    has_con_esc_rep:假,
    has_extended_mem_api:假,
    has_tcp_fastopen:真,
    has_linux_tcp_keepalive_sockopts:真,
    has_tcp_maxrtms:真,
    has_con_broken_tabs:真,
    has_user_shstk:假,
    has_pcon_omit_nl_before_cursor_move:假,
  },
};

静态 常量 wincaps wincap_10_1803 = {
  {
    has_new_pebteb_region:真,
    has_unprivileged_createsymlink:真,
    has_precise_interrupt_time:真,
    has_posix_unlink_semantics:真,
    has_posix_unlink_semantics_with_ignore_readonly:假,
    has_case_sensitive_dirs:真,
    has_posix_rename_semantics:假,
    has_con_24bit_colors:真,
    has_con_broken_csi3j:假,
    has_con_broken_il_dl:假,
    has_con_esc_rep:假,
    has_extended_mem_api:真,
    has_tcp_fastopen:真,
    has_linux_tcp_keepalive_sockopts:真,
    has_tcp_maxrtms:真,
    has_con_broken_tabs:真,
    has_user_shstk:假,
    has_pcon_omit_nl_before_cursor_move:假,
  },
};

静态 常量 wincaps wincap_10_1809 = {
  {
    has_new_pebteb_region:真,
    has_unprivileged_createsymlink:真,
    has_precise_interrupt_time:真,
    has_posix_unlink_semantics:真,
    has_posix_unlink_semantics_with_ignore_readonly:真,
    has_case_sensitive_dirs:真,
    has_posix_rename_semantics:真,
    has_con_24bit_colors:真,
    has_con_broken_csi3j:真,
    has_con_broken_il_dl:假,
    has_con_esc_rep:假,
    has_extended_mem_api:真,
    has_tcp_fastopen:真,
    has_linux_tcp_keepalive_sockopts:真,
    has_tcp_maxrtms:真,
    has_con_broken_tabs:真,
    has_user_shstk:假,
    has_pcon_omit_nl_before_cursor_move:假,
  },
};

静态 常量 wincaps wincap_10_1903 = {
  {
    has_new_pebteb_region:真,
    has_unprivileged_createsymlink:真,
    has_precise_interrupt_time:真,
    has_posix_unlink_semantics:真,
    has_posix_unlink_semantics_with_ignore_readonly:真,
    has_case_sensitive_dirs:真,
    has_posix_rename_semantics:真,
    has_con_24bit_colors:真,
    has_con_broken_csi3j:假,
    has_con_broken_il_dl:真,
    has_con_esc_rep:真,
    has_extended_mem_api:真,
    has_tcp_fastopen:真,
    has_linux_tcp_keepalive_sockopts:真,
    has_tcp_maxrtms:真,
    has_con_broken_tabs:真,
    has_user_shstk:假,
    has_pcon_omit_nl_before_cursor_move:假,
  },
};

静态 常量 wincaps wincap_10_2004 = {
  {
    has_new_pebteb_region:真,
    has_unprivileged_createsymlink:真,
    has_precise_interrupt_time:真,
    has_posix_unlink_semantics:真,
    has_posix_unlink_semantics_with_ignore_readonly:真,
    has_case_sensitive_dirs:真,
    has_posix_rename_semantics:真,
    has_con_24bit_colors:真,
    has_con_broken_csi3j:假,
    has_con_broken_il_dl:假,
    has_con_esc_rep:真,
    has_extended_mem_api:真,
    has_tcp_fastopen:真,
    has_linux_tcp_keepalive_sockopts:真,
    has_tcp_maxrtms:真,
    has_con_broken_tabs:真,
    has_user_shstk:真,
    has_pcon_omit_nl_before_cursor_move:假,
  },
};

静态 常量 wincaps wincap_11 = {
  {
    has_new_pebteb_region:真,
    has_unprivileged_createsymlink:真,
    has_precise_interrupt_time:真,
    has_posix_unlink_semantics:真,
    has_posix_unlink_semantics_with_ignore_readonly:真,
    has_case_sensitive_dirs:真,
    has_posix_rename_semantics:真,
    has_con_24bit_colors:真,
    has_con_broken_csi3j:假,
    has_con_broken_il_dl:假,
    has_con_esc_rep:真,
    has_extended_mem_api:真,
    has_tcp_fastopen:真,
    has_linux_tcp_keepalive_sockopts:真,
    has_tcp_maxrtms:真,
    has_con_broken_tabs:假,
    has_user_shstk:真,
    has_pcon_omit_nl_before_cursor_move:真,
  },
};

wincapc wincap 属性((section (".cygwin_dll_common"), shared));

外部 IMAGE_DOS_HEADER
__image_base__;

空
wincapc::init ()
{
  PIMAGE_NT_HEADERS ntheader;
  USHORT emul_mach;

  如果 (caps)
    返回;		// already initialized

  GetSystemInfo (&system_info);
  version.dwOSVersionInfoSize = 大小 (RTL_OSVERSIONINFOEXW);
  RtlGetVersion (&version);
  /* Overwrite unreliable kernel version with correct values returned by
     RtlGetNtVersionNumbers.  See git log of this change for a description. */
  RtlGetNtVersionNumbers (&version.dwMajorVersion,
			  &version.dwMinorVersion,
			  &version.dwBuildNumber);
  version.dwBuildNumber &= 0xffff;

  开关 (version.dwMajorVersion)
    {
      情况 6:
	caps = &wincap_8_1;
	中断;
      情况 10:
      默认:
	如果 (likely (version.dwBuildNumber >= 22000))
	  caps = &wincap_11;
	否则 如果 (version.dwBuildNumber >= 19041)
	  caps = &wincap_10_2004;
	否则 如果 (version.dwBuildNumber >= 18362)
	  caps = &wincap_10_1903;
	否则 如果 (version.dwBuildNumber >= 17763)
	  caps = &wincap_10_1809;
	否则 如果 (version.dwBuildNumber >= 17134)
	  caps = &wincap_10_1803;
	否则 如果 (version.dwBuildNumber >= 16299)
	  caps = &wincap_10_1709;
	否则 如果 (version.dwBuildNumber >= 15063)
	  caps = &wincap_10_1703;
	否则 如果 (version.dwBuildNumber >= 14393)
	  caps = &wincap_10_1607;
	否则
	  caps = & wincap_10_1507;
    }

  _is_server = (version.wProductType != VER_NT_WORKSTATION);

  __small_sprintf (osnam, "NT-%d.%d", version.dwMajorVersion,
		   version.dwMinorVersion);

  如果 (!IsWow64Process2 (GetCurrentProcess (), &emul_mach, &host_mach))
    {
      /* If IsWow64Process2 succeeded, it filled in host_mach.  Assume the only
	 way it fails for the current process is that we're running on an OS
	 version where it's not implemented yet.  As such, the only realistic
	 option for host_mach is AMD64 */
      host_mach = IMAGE_FILE_MACHINE_AMD64;
    }

  ntheader = (PIMAGE_NT_HEADERS)((LPBYTE) &__image_base__
				 + __image_base__.e_lfanew);
  cygwin_mach = ntheader->FileHeader.Machine;
}
