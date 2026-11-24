# Makefile.am for winsup stuff
#
# This file is part of Cygwin.
#
# This software is a copyrighted work licensed under the terms of the
# Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
# details.

# This makefile requires GNU make.

cygdocdir = $(datarootdir)/doc/Cygwin

cygdoc_DATA = \
	CYGWIN_LICENSE \
	COPYING

SUBDIRS = cygwin cygserver utils testsuite

if BUILD_DOC
SUBDIRS += doc
endif

cygserver utils testsuite: cygwin

# 中文输出：覆盖 automake 静默规则的标签（原生中文，无需外部过滤）
am__v_CC_0 = @echo "  编译" $@;
am__v_CXX_0 = @echo "  编译C++" $@;
am__v_CCAS_0 = @echo "  汇编" $@;
am__v_CPPAS_0 = @echo "  预处理汇编" $@;
am__v_CPP_0 = @echo "  预处理" $@;
am__v_GEN_0 = @echo "  生成" $@;
am__v_AR_0 = @echo "  归档" $@;
am__v_RANLIB_0 = @echo "  建索引" $@;
am__v_LD_0 = @echo "  链接" $@;
am__v_CCLD_0 = @echo "  链接" $@;
am__v_CXXLD_0 = @echo "  链接C++" $@;
am__v_DLLTOOL_0 = @echo "  生成导入库" $@;
am__v_WINDRES_0 = @echo "  编译资源" $@;
am__v_RPCGEN_0 = @echo "  生成RPC" $@;
am__v_RM_0 = @echo "  删除" $@;
am__v_LN_0 = @echo "  链接" $@;
am__v_MKDIR_0 = @echo "  建目录" $@;
am__v_INSTALL_0 = @echo "  安装" $@;
am__v_MAKEINFO_0 = @echo "  生成文档" $@;
am__v_AS_0 = @echo "  汇编" $@;
am__v_FC_0 = @echo "  编译Fortran" $@;
