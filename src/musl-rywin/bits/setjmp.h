/* rysys musl 移植层：覆盖 musl x86_64 的 jmp_buf 布局。
 *
 * musl 原版 __jmp_buf[8] 只够 SysV ABI 的非易失寄存器；
 * Win64 ABI 还要求保存 rdi/rsi 与 xmm6-xmm15，因此扩到 30 个槽：
 *   0 rbx  1 rbp  2 rdi  3 rsi  4 r12  5 r13  6 r14  7 r15
 *   8 rsp  9 rip  10..29 xmm6-xmm15（每个 16 字节）
 * 与 setjmp_win64.c 的实现严格对应。
 */
typedef unsigned long __jmp_buf[30];
