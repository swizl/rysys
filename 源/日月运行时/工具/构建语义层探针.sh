#!/bin/bash
# 构建并验证日月语义层（文件 / 网络 / 进程 / 环境 / 路径 / 时间 / 错误码 / 文件进阶）。
# 用法：bash 源/日月运行时/工具/构建语义层探针.sh
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)
WINROOT=$(cd "$ROOT" && pwd -W)
LLVM=${RYWIN_LLVM_ROOT:-$ROOT/../rylang/llvm/llvm-build}
RIYUE=${RIYUE_COMPILER:-$ROOT/../rylang/riyue/日月.exe}

export PATH="$LLVM/bin:/d/msys2/mingw64/bin:/usr/bin:/bin:$PATH"
export MSYS2_ARG_CONV_EXCL='*'

cd "$ROOT"
mkdir -p build-shim
bash 源/日月运行时/工具/构建垫片.sh > 构建/垫片构建.log 2>&1

build_and_run() {
    local src="$1"
    local exe="$2"
    local log="$3"
    (
        cd "$(dirname "$RIYUE")"
        "$RIYUE" "$WINROOT/源/日月运行时/测试/$src" "$WINROOT/build-shim/$exe"
    ) > "build-shim/$log" 2>&1
    ./build-shim/$exe > "build-shim/$log.run" 2>&1
    cat "build-shim/$log.run"
}

build_and_run 文件层.心 semantic_file.exe semantic_compile.log
grep -q '^你好世界语义层$' build-shim/semantic_compile.log.run
grep -q '^21$' build-shim/semantic_compile.log.run
grep -q '^75eb3ff500f16eed2ae35ee7ec0d3c942fb112ba75bd0b85ad94ca1e254e233e$' build-shim/semantic_compile.log.run
grep -q '^不存在返回0$' build-shim/semantic_compile.log.run
grep -q '^目录不算文件$' build-shim/semantic_compile.log.run
grep -q '^读取全部:21$' build-shim/semantic_compile.log.run
grep -q '^空文件读:0$' build-shim/semantic_compile.log.run
grep -q '^容量不足:1$' build-shim/semantic_compile.log.run
grep -q '^缺失读:1$' build-shim/semantic_compile.log.run

echo '---'
build_and_run 网络进程.心 semantic_net.exe semantic_net_compile.log
grep -q '^ping$' build-shim/semantic_net_compile.log.run
grep -q '^7$' build-shim/semantic_net_compile.log.run

echo '---'
build_and_run 环境路径时间.心 semantic_env.exe semantic_env_compile.log
grep -qF 'a\b.txt' build-shim/semantic_env_compile.log.run
grep -qF 'a\b\c.txt' build-shim/semantic_env_compile.log.run
grep -qF 'c.txt' build-shim/semantic_env_compile.log.run
grep -qF "$(cygpath -w "$ROOT/build-shim")" build-shim/semantic_env_compile.log.run
grep -q '^睡眠通过$' build-shim/semantic_env_compile.log.run
grep -qE '^1[0-9]{12}$' build-shim/semantic_env_compile.log.run
grep -q '^期限未超期:1$' build-shim/semantic_env_compile.log.run
grep -q '^期限已超期:1$' build-shim/semantic_env_compile.log.run
grep -q '^环境缺失:-2$' build-shim/semantic_env_compile.log.run
grep -q '^环境取:1$' build-shim/semantic_env_compile.log.run

echo '---'
build_and_run 错误码.心 semantic_error.exe semantic_error_compile.log
grep -q '^0$' build-shim/semantic_error_compile.log.run
grep -q '^-1$' build-shim/semantic_error_compile.log.run
grep -q '^-2$' build-shim/semantic_error_compile.log.run
grep -q '^-5$' build-shim/semantic_error_compile.log.run
grep -q '^-8$' build-shim/semantic_error_compile.log.run
grep -q '^-14$' build-shim/semantic_error_compile.log.run
grep -q '^-121$' build-shim/semantic_error_compile.log.run
grep -q '^成功$' build-shim/semantic_error_compile.log.run
grep -q '^参数非法$' build-shim/semantic_error_compile.log.run
grep -q '^不存在$' build-shim/semantic_error_compile.log.run
grep -q '^读写失败$' build-shim/semantic_error_compile.log.run
grep -q '^名称过长$' build-shim/semantic_error_compile.log.run
grep -q '^句柄无效$' build-shim/semantic_error_compile.log.run
grep -q '^连接被拒$' build-shim/semantic_error_compile.log.run
grep -q '^未知错误$' build-shim/semantic_error_compile.log.run

echo '---'
build_and_run 文件进阶.心 semantic_adv.exe semantic_adv_compile.log
grep -q '^重命名:$' build-shim/semantic_adv_compile.log.run
grep -q '^0$' build-shim/semantic_adv_compile.log.run
grep -q '^复制大小:$' build-shim/semantic_adv_compile.log.run
grep -q '^6$' build-shim/semantic_adv_compile.log.run
grep -q '^截断后:$' build-shim/semantic_adv_compile.log.run
grep -q '^3$' build-shim/semantic_adv_compile.log.run
grep -q '^只读:$' build-shim/semantic_adv_compile.log.run
grep -q '^修改时间>0:$' build-shim/semantic_adv_compile.log.run
grep -q '^目录条目>0:$' build-shim/semantic_adv_compile.log.run
grep -q '^基目录读:$' build-shim/semantic_adv_compile.log.run
grep -q '^abc$' build-shim/semantic_adv_compile.log.run
grep -q '^穿越:$' build-shim/semantic_adv_compile.log.run
grep -q '^-9$' build-shim/semantic_adv_compile.log.run
grep -q '^进程退出:$' build-shim/semantic_adv_compile.log.run
grep -q '^9$' build-shim/semantic_adv_compile.log.run

echo '---'
build_and_run 读写于与目录.心 semantic_rwa.exe semantic_rwa_compile.log
grep -q '^递归建目录:1$' build-shim/semantic_rwa_compile.log.run
grep -q '^读于:1$' build-shim/semantic_rwa_compile.log.run
grep -q '^读于不改游标:1$' build-shim/semantic_rwa_compile.log.run
grep -q '^写于:2$' build-shim/semantic_rwa_compile.log.run
grep -q '^写于内容:1$' build-shim/semantic_rwa_compile.log.run
grep -q '^删除空目录:1$' build-shim/semantic_rwa_compile.log.run
grep -q '^父目录:1$' build-shim/semantic_rwa_compile.log.run
grep -q '^父目录根:1$' build-shim/semantic_rwa_compile.log.run
grep -q '^是否绝对:1$' build-shim/semantic_rwa_compile.log.run

echo '---'
build_and_run 网络进阶.心 semantic_net2.exe semantic_net2_compile.log
grep -q '^监听:1$' build-shim/semantic_net2_compile.log.run
grep -q '^端口:1$' build-shim/semantic_net2_compile.log.run
grep -q '^连接:1$' build-shim/semantic_net2_compile.log.run
grep -q '^接受:1$' build-shim/semantic_net2_compile.log.run
grep -q '^设超时:0$' build-shim/semantic_net2_compile.log.run
grep -q '^发出:$' build-shim/semantic_net2_compile.log.run
grep -q '^4$' build-shim/semantic_net2_compile.log.run
grep -q '^ping$' build-shim/semantic_net2_compile.log.run
grep -q '^半关闭:0$' build-shim/semantic_net2_compile.log.run
grep -q '^对端EOF:0$' build-shim/semantic_net2_compile.log.run
grep -q '^127.0.0.1$' build-shim/semantic_net2_compile.log.run
grep -q '^超时:-12$' build-shim/semantic_net2_compile.log.run
grep -q '^对端地址:1$' build-shim/semantic_net2_compile.log.run
grep -q '^本端地址:1$' build-shim/semantic_net2_compile.log.run

echo '---'
build_and_run UDP语义.心 semantic_udp.exe semantic_udp_compile.log
grep -q '^UDP创建:1$' build-shim/semantic_udp_compile.log.run
grep -q '^UDP绑定:1$' build-shim/semantic_udp_compile.log.run
grep -q '^UDP发送:4$' build-shim/semantic_udp_compile.log.run
grep -q '^UDP接收:4$' build-shim/semantic_udp_compile.log.run
grep -q '^UDP内容:ping$' build-shim/semantic_udp_compile.log.run
grep -q '^UDP来源地址:1$' build-shim/semantic_udp_compile.log.run

echo '---'
build_and_run 路径进阶.心 semantic_path2.exe semantic_path2_compile.log
grep -q '^校验合法:$' build-shim/semantic_path2_compile.log.run
grep -q '^0$' build-shim/semantic_path2_compile.log.run
grep -q '^校验保留名:$' build-shim/semantic_path2_compile.log.run
grep -q '^校验结尾点:$' build-shim/semantic_path2_compile.log.run
grep -q '^-9$' build-shim/semantic_path2_compile.log.run
grep -q '^校验空:$' build-shim/semantic_path2_compile.log.run
grep -q '^-1$' build-shim/semantic_path2_compile.log.run
grep -q '^重置:1$' build-shim/semantic_path2_compile.log.run
grep -q '^打开:1$' build-shim/semantic_path2_compile.log.run
grep -q '^在用加一:1$' build-shim/semantic_path2_compile.log.run
grep -q '^关闭归位:1$' build-shim/semantic_path2_compile.log.run
grep -q '^跟随打开:1$' build-shim/semantic_path2_compile.log.run

echo '---'
build_and_run 同步.心 semantic_sync.exe semantic_sync_compile.log
grep -q '^互斥创建:1$' build-shim/semantic_sync_compile.log.run
grep -q '^互斥加锁:0$' build-shim/semantic_sync_compile.log.run
grep -q '^互斥解锁:0$' build-shim/semantic_sync_compile.log.run
grep -q '^互斥关闭:0$' build-shim/semantic_sync_compile.log.run
grep -q '^重复关闭:-14$' build-shim/semantic_sync_compile.log.run
grep -q '^信号量创建:1$' build-shim/semantic_sync_compile.log.run
grep -q '^信号量等待:0$' build-shim/semantic_sync_compile.log.run
grep -q '^信号量超时:-12$' build-shim/semantic_sync_compile.log.run
grep -q '^信号量释放:0$' build-shim/semantic_sync_compile.log.run
grep -q '^事件创建:1$' build-shim/semantic_sync_compile.log.run
grep -q '^事件超时:-12$' build-shim/semantic_sync_compile.log.run
grep -q '^事件置位:0$' build-shim/semantic_sync_compile.log.run
grep -q '^事件复位:0$' build-shim/semantic_sync_compile.log.run
grep -q '^读写锁创建:1$' build-shim/semantic_sync_compile.log.run
grep -q '^写锁:0$' build-shim/semantic_sync_compile.log.run
grep -q '^写解锁:0$' build-shim/semantic_sync_compile.log.run
grep -q '^读锁解锁:0$' build-shim/semantic_sync_compile.log.run
grep -q '^条件创建:1$' build-shim/semantic_sync_compile.log.run
grep -q '^条件超时:-12$' build-shim/semantic_sync_compile.log.run
grep -q '^条件唤醒:0$' build-shim/semantic_sync_compile.log.run
grep -q '^条件关闭:0$' build-shim/semantic_sync_compile.log.run

echo '---'
build_and_run 进程环境.心 semantic_procenv.exe semantic_procenv_compile.log
grep -q '^进程环境创建:1$' build-shim/semantic_procenv_compile.log.run
grep -q '^进程环境生效:1$' build-shim/semantic_procenv_compile.log.run
grep -q '^空环境不继承:1$' build-shim/semantic_procenv_compile.log.run

echo '---'
build_and_run 内存语义.心 semantic_mem.exe semantic_mem_compile.log
grep -q '^内存映射:1$' build-shim/semantic_mem_compile.log.run
grep -q '^内存解除:0$' build-shim/semantic_mem_compile.log.run
grep -q '^内存映射句柄:1$' build-shim/semantic_mem_compile.log.run
grep -q '^映射基址:1$' build-shim/semantic_mem_compile.log.run
grep -q '^映射句柄解除:0$' build-shim/semantic_mem_compile.log.run
grep -q '^重复解除:1$' build-shim/semantic_mem_compile.log.run
grep -q '^内存对齐分配:1$' build-shim/semantic_mem_compile.log.run
grep -q '^内存清零:0$' build-shim/semantic_mem_compile.log.run
grep -q '^内存释放对齐:0$' build-shim/semantic_mem_compile.log.run

echo '---'
build_and_run 扩展.心 semantic_ext.exe semantic_ext_compile.log
grep -q '^进程创建:1$' build-shim/semantic_ext_compile.log.run
grep -q '^进程等待:1$' build-shim/semantic_ext_compile.log.run
grep -q '^进程关闭:0$' build-shim/semantic_ext_compile.log.run
grep -q '^进程重复关闭:1$' build-shim/semantic_ext_compile.log.run
grep -q '^进程等待超时:1$' build-shim/semantic_ext_compile.log.run
grep -q '^进程终止:0$' build-shim/semantic_ext_compile.log.run
grep -q '^终止后可等待:1$' build-shim/semantic_ext_compile.log.run
grep -q '^环境快照:1$' build-shim/semantic_ext_compile.log.run
grep -q '^环境含PATH:1$' build-shim/semantic_ext_compile.log.run
grep -q '^解析全部:1$' build-shim/semantic_ext_compile.log.run

echo '---'
build_and_run 线程.心 semantic_thread.exe semantic_thread_compile.log
grep -q '^线程创建:1$' build-shim/semantic_thread_compile.log.run
grep -q '^线程句柄:1$' build-shim/semantic_thread_compile.log.run
grep -q '^线程等待:0$' build-shim/semantic_thread_compile.log.run
grep -q '^线程写入:7$' build-shim/semantic_thread_compile.log.run
grep -q '^线程具名创建:1$' build-shim/semantic_thread_compile.log.run
grep -q '^线程具名写入:11$' build-shim/semantic_thread_compile.log.run
grep -q '^线程关闭:0$' build-shim/semantic_thread_compile.log.run
grep -q '^线程当前:1$' build-shim/semantic_thread_compile.log.run

echo '---'
build_and_run 原子.心 semantic_atomic.exe semantic_atomic_compile.log
grep -q '^原子加载:1$' build-shim/semantic_atomic_compile.log.run
grep -q '^原子存储:1$' build-shim/semantic_atomic_compile.log.run
grep -q '^原子加:1$' build-shim/semantic_atomic_compile.log.run
grep -q '^原子交换:1$' build-shim/semantic_atomic_compile.log.run
grep -q '^原子比较交换:1$' build-shim/semantic_atomic_compile.log.run
grep -q '^原子未命中:1$' build-shim/semantic_atomic_compile.log.run
grep -q '^原子最终:1$' build-shim/semantic_atomic_compile.log.run
grep -q '^非法序:-1$' build-shim/semantic_atomic_compile.log.run

echo '---'
build_and_run 句柄继承.心 semantic_inherit.exe semantic_inherit_compile.log
grep -q '^继承值:1$' build-shim/semantic_inherit_compile.log.run
grep -q '^继承值无效:-14$' build-shim/semantic_inherit_compile.log.run
grep -q '^接入无效:-14$' build-shim/semantic_inherit_compile.log.run
grep -q '^白名单拒绝:-14$' build-shim/semantic_inherit_compile.log.run
grep -q '^继承创建:1$' build-shim/semantic_inherit_compile.log.run
grep -q '^事件关闭:1$' build-shim/semantic_inherit_compile.log.run

echo "日月语义层探针通过"
