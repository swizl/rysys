/* override/sys/ipc.h -- 转发到 winsup 的 <sys/ipc.h>（Cygwin ipc ABI：
   struct ipc_perm、IXSEQ_TO_IPCID 等，musl 版本不含这些）。 */

#include "../../sys/ipc.h"
