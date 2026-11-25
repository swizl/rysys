dnl ============================================================
dnl 原生中文输出：覆盖 autoconf 的消息宏，使生成的 configure
dnl 直接输出中文，无需任何外部过滤程序（原 中文化输出.awk 已废弃）。
dnl 说明：本段只做显示层翻译，config.log 内仍保留英文原文。
dnl ============================================================

dnl 检查提示：把 "checking ..." 译成中文
m4_define([_RIYUE_CN_CHECK0],
[m4_if(m4_bregexp([$1],[^whether to enable ]),0,[检查是否启用 m4_bpatsubst([$1],[^whether to enable ],[])],
[m4_if(m4_bregexp([$1],[^whether to ]),0,[检查是否要 m4_bpatsubst([$1],[^whether to ],[])],
[m4_if(m4_bregexp([$1],[^to see if ]),0,[检查是否 m4_bpatsubst([$1],[^to see if ],[])],
[m4_if(m4_bregexp([$1],[^whether ]),0,[检查是否 m4_bpatsubst([$1],[^whether ],[])],
[m4_if(m4_bregexp([$1],[^if ]),0,[检查是否 m4_bpatsubst([$1],[^if ],[])],
[m4_if(m4_bregexp([$1],[^how to ]),0,[检查如何 m4_bpatsubst([$1],[^how to ],[])],
[m4_if(m4_bregexp([$1],[^for ]),0,[检查 m4_bpatsubst([$1],[^for ],[])],
[检查 $1])])])])])])])])
m4_define([_RIYUE_CN_CHECK],
[m4_bpatsubst([_RIYUE_CN_CHECK0([$1])],[x86_64-pc-cygwin],[x86_64-pc-riyue])])

dnl 提示消息正文
m4_define([_RIYUE_CN_MSG],
[m4_if(m4_bregexp([$1],[^WARNING: ]),0,[警告：m4_bpatsubst([$1],[^WARNING: ],[])],
[m4_if(m4_bregexp([$1],[^error: ]),0,[错误：m4_bpatsubst([$1],[^error: ],[])],
[m4_if(m4_bregexp([$1],[^creating ]),0,[正在创建 m4_bpatsubst([$1],[^creating ],[])],
[m4_if(m4_bregexp([$1],[^executing ]),0,[正在执行 m4_bpatsubst([$1],[^executing ],[])],
[m4_if(m4_bregexp([$1],[^loading site script ]),0,[加载站点脚本 m4_bpatsubst([$1],[^loading site script ],[])],
[m4_bpatsubst([$1],[x86_64-pc-cygwin],[x86_64-pc-riyue])])])])])])])

dnl 脚本名中文显示
m4_define([_RIYUE_CN_AS_NAME],
[{ case $as_me in
 configure) ac_cn_name=配置 ;;
 config.status) ac_cn_name=配置状态 ;;
 *) ac_cn_name=$as_me ;;
 esac }])

dnl （已缓存）提示
m4_define([_RIYUE_ORIG_ECHO_N], m4_defn([_AS_ECHO_N]))
m4_define([_AS_ECHO_N],
[m4_if([$1], [(cached) ],
       [$as_echo_n "（已缓存）" >&AS_MESSAGE_FD],
       [_RIYUE_ORIG_ECHO_N([$1], [$2])])])

m4_define([AC_MSG_CHECKING],
[{ _AS_ECHO_LOG([checking $1])
ac_cn_msg="_RIYUE_CN_CHECK([$1])…… "
case $ac_cn_msg in
  *x86_64-pc-cygwin*) ac_cn_msg=$(printf '%s' "$ac_cn_msg" | sed 's/x86_64-pc-cygwin/x86_64-pc-riyue/g') ;;
esac
$as_echo_n "$ac_cn_msg" >&AS_MESSAGE_FD; }dnl
])

m4_define([AC_MSG_RESULT],
[{ _AS_ECHO_LOG([result: $1])
ac_cn_r="$1"
case $ac_cn_r in
  yes) ac_cn_r=是 ;;
  no) ac_cn_r=否 ;;
  done) ac_cn_r=完成 ;;
  "(cached) "*) ac_cn_r="（已缓存）${ac_cn_r#(cached) }" ;;
  "no, using "*) ac_cn_r="否，使用 ${ac_cn_r#no, using }" ;;
  "no, "*) ac_cn_r="否，${ac_cn_r#no, }" ;;
  "yes, "*) ac_cn_r="是，${ac_cn_r#yes, }" ;;
esac
case $ac_cn_r in
  *x86_64-pc-cygwin*) ac_cn_r=$(printf '%s' "$ac_cn_r" | sed 's/x86_64-pc-cygwin/x86_64-pc-riyue/g') ;;
esac
printf '%s\n' "$ac_cn_r" >&AS_MESSAGE_FD; }dnl
])

m4_define([AS_MESSAGE],
[_RIYUE_CN_AS_NAME
m4_ifval(AS_MESSAGE_LOG_FD,
     [{ _AS_ECHO_LOG([$1])
_AS_ECHO([$ac_cn_name：_RIYUE_CN_MSG([$1])], [$2]);}],
     [_AS_ECHO([$ac_cn_name：_RIYUE_CN_MSG([$1])], [$2])])[]])

m4_copy_force([AS_MESSAGE], [AC_MSG_NOTICE])

dnl Autoconf configure script for Cygwin.
dnl
dnl This file is part of Cygwin.
dnl
dnl This software is a copyrighted work licensed under the terms of the
dnl Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
dnl details.
dnl
dnl Process this file with autoconf to produce a configure script.

AC_PREREQ([2.59])
AC_INIT([Cygwin],[0],[cygwin@cygwin.com],[cygwin],[https://cygwin.com])
AC_CONFIG_AUX_DIR(..)
AC_CANONICAL_TARGET
AM_INIT_AUTOMAKE([foreign no-define no-dist subdir-objects -Wall -Wno-portability -Wno-extra-portability])
AM_SILENT_RULES([yes])

realdirpath() {
    test -z "$1" && return 1
    (cd "$1" 2>/dev/null && pwd)
    if test $? -ne 0; then
	return 1
    else
	return 0
    fi
}

winsup_srcdir="$(realdirpath $srcdir)"
target_builddir="$(realdirpath ..)"

AC_NO_EXECUTABLES

AC_PROG_INSTALL
AC_PROG_MKDIR_P
AC_PROG_CC
AC_PROG_CXX
AC_PROG_CPP
AM_PROG_AS

AC_LANG(C)
AC_LANG(C++)

AC_ARG_WITH([cross-bootstrap],[AS_HELP_STRING([--with-cross-bootstrap],[do not build programs using the MinGW toolchain or check for MinGW libraries (useful for bootstrapping a cross-compiler)])],[],[with_cross_bootstrap=no])

AC_CYGWIN_INCLUDES

AC_CONFIG_HEADERS([cygwin/config.h])

AC_CHECK_TOOL(AR, ar, ar)
AC_CHECK_TOOL(AS, as, as)
AC_CHECK_TOOL(DLLTOOL, dlltool, dlltool)
AC_CHECK_TOOL(LD, ld, ld)
AC_CHECK_TOOL(NM, nm, nm)
AC_CHECK_TOOL(OBJCOPY, objcopy, objcopy)
AC_CHECK_TOOL(OBJDUMP, objdump, objdump)
AC_CHECK_TOOL(RANLIB, ranlib, ranlib)
AC_CHECK_TOOL(STRIP, strip, strip)
AC_CHECK_TOOL(WINDRES, windres, windres)

# Record msys2-runtime commit
AC_ARG_WITH([msys2-runtime-commit],
  [AS_HELP_STRING([--with-msys2-runtime-commit=COMMIT],
		  [indicate the msys2-runtime commit corresponding to this build])],
  [MSYS2_RUNTIME_COMMIT=$withval], [MSYS2_RUNTIME_COMMIT=yes])
case "$MSYS2_RUNTIME_COMMIT" in
no)
    MSYS2_RUNTIME_COMMIT=
    MSYS2_RUNTIME_COMMIT_SHORT=
    MSYS2_RUNTIME_COMMIT_HEX=0
    ;;
yes|auto)
    if MSYS2_RUNTIME_COMMIT="$(git --git-dir="$srcdir/../.git" rev-parse HEAD)"
    then
        MSYS2_RUNTIME_COMMIT_SHORT="$(expr "$MSYS2_RUNTIME_COMMIT" : '\(.\{,8\}\)')"
        MSYS2_RUNTIME_COMMIT_HEX="0x${MSYS2_RUNTIME_COMMIT_SHORT}ul"
    else
        AC_MSG_WARN([Could not determine msys2-runtime commit])
        MSYS2_RUNTIME_COMMIT=
        MSYS2_RUNTIME_COMMIT_SHORT=
        MSYS2_RUNTIME_COMMIT_HEX=0
    fi
    ;;
*)
    expr "$MSYS2_RUNTIME_COMMIT" : '@<:@0-9a-f@:>@\{6,64\}$' ||
    AC_MSG_ERROR([Invalid commit name: "$MSYS2_RUNTIME_COMMIT"])
    MSYS2_RUNTIME_COMMIT_SHORT="$(expr "$MSYS2_RUNTIME_COMMIT" : '\(.\{,8\}\)')"
    MSYS2_RUNTIME_COMMIT_HEX="0x${MSYS2_RUNTIME_COMMIT_SHORT}ul"
    ;;
esac
AC_SUBST(MSYS2_RUNTIME_COMMIT)
AC_SUBST(MSYS2_RUNTIME_COMMIT_SHORT)
AC_SUBST(MSYS2_RUNTIME_COMMIT_HEX)

AC_ARG_ENABLE(debugging,
[AS_HELP_STRING([--enable-debugging],[Build a cygwin DLL which has more consistency checking for debugging])],
[case "${enableval}" in
yes)	 AC_DEFINE([DEBUGGING],[1],[Define if DEBUGGING support is requested.]) ;;
no)	 ;;
esac
])

DLL_ENTRY="dll_entry"

case "$target_cpu" in
   x86_64)	;;
   *)		AC_MSG_ERROR([Invalid target processor "$target_cpu"]) ;;
esac

AC_SUBST(DLL_ENTRY)

AM_CONDITIONAL(TARGET_X86_64, [test $target_cpu = "x86_64"])

AC_ARG_ENABLE(doc,
	      [AS_HELP_STRING([--disable-doc], [do not build documentation])],,
	      enable_doc=yes)
AM_CONDITIONAL(BUILD_DOC, [test $enable_doc != "no"])

AC_CHECK_PROGS([DOCBOOK2XTEXI], [docbook2x-texi db2x_docbook2texi])
if test -z "$DOCBOOK2XTEXI" ; then
    if test "x$enable_doc" != "xno"; then
        AC_MSG_WARN([docbook2texi is required to build documentation])
    fi
    unset DOCBOOK2XTEXI
    AM_MISSING_PROG([DOCBOOK2XTEXI], [docbook2texi])
fi

AC_CHECK_PROGS([XMLTO], [xmlto])
if test -z "$XMLTO"; then
    if test "x$enable_doc" != "xno"; then
        AC_MSG_ERROR([xmlto is required to build documentation])
    else
        unset XMLTO
        AM_MISSING_PROG([XMLTO], [xmlto])
    fi
fi

if test "x$with_cross_bootstrap" != "xyes"; then
    AC_CHECK_PROGS(MINGW_CXX, ${target_cpu}-w64-mingw32-g++)
    test -n "$MINGW_CXX" || AC_MSG_ERROR([no acceptable MinGW g++ found in \$PATH])
    AC_CHECK_PROGS(MINGW_CC, ${target_cpu}-w64-mingw32-gcc)
    test -n "$MINGW_CC" || AC_MSG_ERROR([no acceptable MinGW gcc found in \$PATH])

    AC_CHECK_PROGS(MINGW32_CC, i686-w64-mingw32-gcc)
    test -n "$MINGW32_CC" || AC_MSG_ERROR([no acceptable mingw32 gcc found in \$PATH])
    AC_CHECK_PROGS(MINGW64_CC, x86_64-w64-mingw32-gcc)
    test -n "$MINGW64_CC" || AC_MSG_ERROR([no acceptable mingw64 gcc found in \$PATH])
fi
AM_CONDITIONAL(CROSS_BOOTSTRAP, [test "x$with_cross_bootstrap" != "xyes"])

AC_EXEEXT

AC_ARG_ENABLE([dumper],
	      [AS_HELP_STRING([--disable-dumper], [do not build the 'dumper' utility])],
	      [build_dumper=$enableval],
	      [build_dumper=yes])

AM_CONDITIONAL(BUILD_DUMPER, [test "x$build_dumper" = "xyes"])

# libbfd.a doesn't have a pkgconfig file, so we guess what it's dependencies
# are, based on what's present in the build environment
BFD_LIBS="-lintl -liconv -liberty -lz"
AC_CHECK_LIB([sframe], [sframe_decode], [BFD_LIBS="${BFD_LIBS} -lsframe"])
AC_CHECK_LIB([zstd], [ZSTD_isError], [BFD_LIBS="${BFD_LIBS} -lzstd"])
AC_SUBST([BFD_LIBS])

AC_CONFIG_FILES([
    Makefile
    cygwin/Makefile
    cygserver/Makefile
    doc/Makefile
    utils/Makefile
    utils/mingw/Makefile
    testsuite/Makefile
    testsuite/mingw/Makefile
])

AC_OUTPUT
