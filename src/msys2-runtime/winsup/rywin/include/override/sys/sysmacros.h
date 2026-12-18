/* sys/sysmacros.h -- musl 后端下使用 winsup 的 major/minor 定义。

   musl 的 sysmacros.h 用表达式宏展开 major(dev)，会把 devices.h 里以
   major/minor 命名的成员函数声明展开坏；winsup 的版本用内联函数，宏只做
   转发，展开安全。 */

#ifndef __RYWIN_OVERRIDE_SYS_SYSMACROS_H__
#define __RYWIN_OVERRIDE_SYS_SYSMACROS_H__

#include "../../sys/sysmacros.h"

#endif /* __RYWIN_OVERRIDE_SYS_SYSMACROS_H__ */
