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

dnl Process this file with autoconf to produce a configure script.
AC_INIT([etc], [0])

AM_MAINTAINER_MODE
AM_INIT_AUTOMAKE
AM_SILENT_RULES([yes])

AC_CONFIG_FILES([Makefile])
AC_OUTPUT
