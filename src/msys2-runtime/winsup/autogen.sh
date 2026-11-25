#!/bin/sh
set -e
cd $(dirname $0)
# 自动生成工具（aclocal/autoconf/automake）只认 configure.ac，
# 而本仓库源文件名已中文化为 配置.ac，这里临时桥接一份同名副本。
if [ -f 配置.ac ]; then
  cp 配置.ac configure.ac
  trap 'rm -f configure.ac' EXIT HUP INT TERM
fi
/usr/bin/aclocal --force
/usr/bin/autoconf -f
/usr/bin/automake -ac
# automake 生成的 Makefile.in 里仍会写 configure.ac 依赖，这里统一改成 配置.ac
for f in Makefile.in */Makefile.in */*/Makefile.in; do
  [ -f "$f" ] && sed -i 's/configure\.ac/配置.ac/g' "$f"
done
/bin/rm -rf autom4te.cache