#!/bin/sh
# 为 ExternalProject 子进程补齐 MSYS2 工具链 PATH。
# Ninja 经 cmd.exe 启动命令时会丢失 usr/bin，导致 clang/make 无法找到配套工具。
export PATH="/mingw64/bin:/usr/bin:/bin:$PATH"
exec "$@"
