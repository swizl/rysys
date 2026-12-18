/* rysys musl 移植层：DLL 内的 libc 初始化与清理。
 *
 * 和 start.c 的 exe 入口不同，DLL 没有 Linux 风格的初始栈，也不能调用
 * __libc_start_main（它在末尾 exit）。这里在 DllMain 的 PROCESS_ATTACH
 * 阶段手工合成 envp+auxv 连续数组，再走 musl 的 __init_libc /
 * __libc_start_init；PROCESS_DETACH 时按 exit() 的顺序收尾。
 */
#include <elf.h>
#include <stddef.h>
#include "libc.h"

#define WINAPI __stdcall

__declspec(dllimport) unsigned short *WINAPI GetEnvironmentStringsW(void);
__declspec(dllimport) int WINAPI FreeEnvironmentStringsW(unsigned short *);
__declspec(dllimport) int WINAPI WideCharToMultiByte(unsigned, unsigned long,
	const unsigned short *, int, char *, int, const char *, int *);

void __stdio_exit(void);

/* musl 的浮点格式化（fmt_fp）依赖 x87 的 64 位尾数精度；Windows 进程默认
 * 精度控制是 53 位（0x027F），会让 %.6g 之类的末位舍入出错，故在 attach 时
 * 切到扩展精度（PC=11，0x037F），与 Linux 语义对齐。 */
static void ry_set_fpu_extended(void)
{
	unsigned short cw = 0;
	__asm__ volatile("fnstcw %0" : "=m"(cw));
	cw = (unsigned short)((cw & ~0x0300u) | 0x0300u);
	__asm__ volatile("fldcw %0" : : "m"(cw));
}

static int ry_wide_to_utf8(const unsigned short *s, int n, char *out, int cap)
{
	return WideCharToMultiByte(65001 /*CP_UTF8*/, 0, s, n, out, cap, 0, 0);
}

/* 环境块必须在 DLL 生命周期内一直有效（__environ 直接指向它），故用静态缓冲区。 */
static char ry_envbuf[32768];
static char *ry_block[1024];
static unsigned char ry_random[16] = { 1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16 };
static int ry_inited;

static int ry_parse_env(char **out, int max)
{
	const unsigned short *base = GetEnvironmentStringsW();
	const unsigned short *p = base;
	char *dst = ry_envbuf, *end = ry_envbuf + (int)sizeof ry_envbuf;
	int envc = 0;

	if (!p) return 0;
	while (*p) {
		const unsigned short *s = p;
		int n = 0, len;
		while (s[n]) n++;
		p += n + 1;
		if (s[0] == '=') continue;   /* 跳过 "=C:=C:\..." 这类隐藏项 */
		if (dst + 1 >= end) break;
		len = ry_wide_to_utf8(s, n, dst, (int)(end - dst) - 1);
		if (len <= 0) break;
		out[envc++] = dst;
		dst[len] = 0;
		dst += len + 1;
		if (envc >= max) break;
	}
	FreeEnvironmentStringsW((unsigned short *)base);
	return envc;
}

void ry_dll_global_init(void)
{
	int envc, i;

	if (ry_inited) return;
	ry_set_fpu_extended();

	envc = ry_parse_env(ry_block, 256);
	ry_block[envc] = 0;

	i = envc + 1;
	ry_block[i++] = (char *)AT_PAGESZ;     ry_block[i++] = (char *)4096;
	ry_block[i++] = (char *)AT_UID;        ry_block[i++] = (char *)0;
	ry_block[i++] = (char *)AT_EUID;       ry_block[i++] = (char *)0;
	ry_block[i++] = (char *)AT_GID;        ry_block[i++] = (char *)0;
	ry_block[i++] = (char *)AT_EGID;       ry_block[i++] = (char *)0;
	ry_block[i++] = (char *)AT_SECURE;     ry_block[i++] = (char *)0;
	ry_block[i++] = (char *)AT_HWCAP;      ry_block[i++] = (char *)0;
	ry_block[i++] = (char *)AT_SYSINFO;    ry_block[i++] = (char *)0;
	ry_block[i++] = (char *)AT_RANDOM;     ry_block[i++] = (char *)ry_random;
	ry_block[i++] = (char *)AT_EXECFN;     ry_block[i++] = "新日月.dll";
	ry_block[i++] = (char *)AT_PHDR;       ry_block[i++] = (char *)0;
	ry_block[i++] = (char *)AT_PHNUM;      ry_block[i++] = (char *)0;
	ry_block[i++] = (char *)AT_PHENT;      ry_block[i++] = (char *)0;
	ry_block[i++] = (char *)AT_SYSINFO_EHDR; ry_block[i++] = (char *)0;
	ry_block[i++] = 0; ry_block[i++] = 0;

	__init_libc(ry_block, "新日月.dll");
	__libc_start_init();
	ry_inited = 1;
}

void ry_dll_global_fini(void)
{
	if (!ry_inited) return;
	/* 与 musl exit() 的顺序一致：atexit 回调 → 全局析构 → stdio 冲刷。 */
	__funcs_on_exit();
	__libc_exit_fini();
	__stdio_exit();
	ry_inited = 0;
}
