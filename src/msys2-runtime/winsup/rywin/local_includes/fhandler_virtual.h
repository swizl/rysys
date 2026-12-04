/* fhandler_virtual.h: Header for virtual fhandlers

This file is part of Cygwin.

This software is a copyrighted work licensed under the terms of the
Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
details. */

结构体 virt_tab_t {
  常量 字符 *name;
  size_t name_len;
  fh_devices fhandler;
  virtual_ftype_t type;
  off_t (*format_func)(空 *data, 字符 *&);
};

#define _VN(s)	s, sizeof (s) - 1

外部 virt_tab_t *virt_tab_search (常量 字符 *, 布尔类型, 常量 virt_tab_t *,
				    size_t);

静态 内联 无符号 字符
virt_ftype_to_dtype (virtual_ftype_t type)
{
  无符号 字符 d_type;

  开关 (type)
    {
    情况 virt_directory:
      d_type = DT_DIR;
      中断;
    情况 virt_symlink:
      d_type = DT_LNK;
      中断;
    情况 virt_file:
      d_type = DT_REG;
      中断;
    默认:
      d_type = DT_UNKNOWN;
      中断;
    }
  返回 d_type;
}
