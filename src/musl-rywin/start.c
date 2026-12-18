/* rysys musl 移植层：PE 入口 + 合成 Linux 风格 argv/envp/auxv，交给 musl __libc_start_main。
 *
 * musl 的 __libc_start_main 按 Linux 栈布局取参：envp = argv + argc + 1，
 * 之后紧跟 auxv 键值对并以 0 结尾。因此这里必须把所有指针摆成连续数组：
 *   argv[0..argc-1], NULL, envp[0..envc-1], NULL, aux 对..., 0
 */
#include <elf.h>
#include <stddef.h>

#define WINAPI __stdcall

__declspec(dllimport) unsigned short *WINAPI GetCommandLineW(void);
__declspec(dllimport) unsigned short *WINAPI GetEnvironmentStringsW(void);
__declspec(dllimport) int WINAPI FreeEnvironmentStringsW(unsigned short *);
__declspec(dllimport) int WINAPI WideCharToMultiByte(unsigned, unsigned long,
	const unsigned short *, int, char *, int, const char *, int *);

int main(int, char **, char **);
int __libc_start_main(int (*)(int, char **, char **), int, char **,
                      void (*)(void), void (*)(void), void (*)(void));
void ry_install_seh(void);

static unsigned char random_bytes[16] = { 1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16 };
static char argbuf[32768];
static char envbuf[32768];
static char *stack_block[600];

static int ry_wide_to_utf8(const unsigned short *s, int n, char *out, int cap)
{
	return WideCharToMultiByte(65001 /*CP_UTF8*/, 0, s, n, out, cap, 0, 0);
}

/* 解析 Windows 命令行（近似 CommandLineToArgvW）：空白分隔，双引号包裹。
 * 反斜杠转义引号的细节未实现（够用于常规命令行）。 */
static int ry_parse_cmdline(char **out, int max)
{
	const unsigned short *p = GetCommandLineW();
	char *dst = argbuf, *end = argbuf + (int)sizeof argbuf;
	int argc = 0;

	if (!p) return 0;
	for (;;) {
		unsigned short arg[2048];
		int n = 0, len;
		while (*p == ' ' || *p == '\t') p++;
		if (!*p) break;
		if (*p == '"') {
			p++;
			while (*p && *p != '"') {
				if (n < 2047) arg[n++] = *p;
				p++;
			}
			if (*p == '"') p++;
		} else {
			while (*p && *p != ' ' && *p != '\t') {
				if (n < 2047) arg[n++] = *p;
				p++;
			}
		}
		if (!n || dst + 1 >= end) break;
		len = ry_wide_to_utf8(arg, n, dst, (int)(end - dst) - 1);
		if (len <= 0) break;
		out[argc++] = dst;
		dst[len] = 0;
		dst += len + 1;
		if (argc >= max) break;
	}
	return argc;
}

static int ry_parse_env(char **out, int max)
{
	const unsigned short *base = GetEnvironmentStringsW();
	const unsigned short *p = base;
	char *dst = envbuf, *end = envbuf + (int)sizeof envbuf;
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

/* musl 的浮点格式化（vfprintf 的 fmt_fp）依赖 x87 的 64 位尾数精度做舍入探测；
 * Windows 进程默认 x87 精度控制为 53 位（0x027F），会让 %.6g 之类的末位舍入出错，
 * 故入口处把 FPU 控制字切到扩展精度（PC=11，0x037F），与 Linux 语义对齐。 */
static void ry_set_fpu_extended(void)
{
	unsigned short cw = 0;
	__asm__ volatile("fnstcw %0" : "=m"(cw));
	cw = (unsigned short)((cw & ~0x0300u) | 0x0300u);
	__asm__ volatile("fldcw %0" : : "m"(cw));
}

void musl_entry(void)
{
	int argc, envc, i;

	ry_set_fpu_extended();
	ry_install_seh();

	argc = ry_parse_cmdline(stack_block, 256);
	stack_block[argc] = 0;
	envc = ry_parse_env(stack_block + argc + 1, 256);
	stack_block[argc + 1 + envc] = 0;

	i = argc + 2 + envc;
	stack_block[i++] = (char *)AT_PAGESZ;      stack_block[i++] = (char *)4096;
	stack_block[i++] = (char *)AT_UID;         stack_block[i++] = (char *)0;
	stack_block[i++] = (char *)AT_EUID;        stack_block[i++] = (char *)0;
	stack_block[i++] = (char *)AT_GID;         stack_block[i++] = (char *)0;
	stack_block[i++] = (char *)AT_EGID;        stack_block[i++] = (char *)0;
	stack_block[i++] = (char *)AT_SECURE;      stack_block[i++] = (char *)0;
	stack_block[i++] = (char *)AT_HWCAP;       stack_block[i++] = (char *)0;
	stack_block[i++] = (char *)AT_SYSINFO;     stack_block[i++] = (char *)0;
	stack_block[i++] = (char *)AT_RANDOM;      stack_block[i++] = (char *)random_bytes;
	stack_block[i++] = (char *)AT_EXECFN;      stack_block[i++] = argc ? stack_block[0] : 0;
	stack_block[i++] = (char *)AT_PHDR;        stack_block[i++] = (char *)0;
	stack_block[i++] = (char *)AT_PHNUM;       stack_block[i++] = (char *)0;
	stack_block[i++] = (char *)AT_PHENT;       stack_block[i++] = (char *)0;
	stack_block[i++] = (char *)AT_SYSINFO_EHDR; stack_block[i++] = (char *)0;
	stack_block[i++] = 0; stack_block[i++] = 0;

	__libc_start_main(main, argc, stack_block, 0, 0, 0);
}
