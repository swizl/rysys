# Makefile for Cygwin server

# This file is part of Cygwin.

# This software is a copyrighted work licensed under the terms of the
# Cygwin license.  Please consult the file "CYGWIN_LICENSE" for
# details.

include $(top_srcdir)/Makefile.am.common

cygserver_flags=$(cxxflags_common) -Wimplicit-fallthrough=5 -Werror -DSYSCONFDIR="\"$(sysconfdir)\""
AM_CXXFLAGS = $(CFLAGS)

noinst_LIBRARIES = libcygserver.a
sbin_PROGRAMS = cygserver
bin_SCRIPTS = cygserver-config

cygserver_SOURCES = \
	bsd_helper.cc \
	bsd_log.cc \
	bsd_mutex.cc \
	client.cc \
	cygserver.cc \
	msg.cc \
	process.cc \
	pwdgrp.cc \
	sem.cc \
	setpwd.cc \
	shm.cc \
	sysv_msg.cc \
	sysv_sem.cc \
	sysv_shm.cc \
	threaded_queue.cc \
	transport.cc \
	transport_pipes.cc

cygserver_CXXFLAGS = $(cygserver_flags) -D__OUTSIDE_CYGWIN__
cygserver_LDADD = -lntdll
cygserver_LDFLAGS = -static -static-libgcc

# Note: the objects in libcygserver are built without -D__OUTSIDE_CYGWIN__,
# unlike cygserver.exe

libcygserver_a_SOURCES = \
	$(cygserver_SOURCES)

libcygserver_a_CXXFLAGS = $(cygserver_flags)

cygdocdir = $(datarootdir)/doc/Cygwin

install-data-local:
	@$(MKDIR_P) $(DESTDIR)$(cygdocdir)
	$(INSTALL_DATA) $(srcdir)/README $(DESTDIR)$(cygdocdir)/cygserver.README
	@$(MKDIR_P) $(DESTDIR)$(sysconfdir)/defaults/etc
	$(INSTALL_DATA) $(srcdir)/cygserver.conf $(DESTDIR)$(sysconfdir)/defaults/etc/cygserver.conf

uninstall-local:
	rm -f $(DESTDIR)$(cygdocdir)/cygserver.README
	rm -f $(DESTDIR)$(sysconfdir)/defaults/etc/cygserver.conf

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
