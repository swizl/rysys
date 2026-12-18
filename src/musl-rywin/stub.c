/* rysys musl 移植层：补齐 Windows PE 目标下 clang 生成的辅助符号，
 * 并安装一个最小崩溃诊断过滤器（把异常码/IP 打到 stderr 后退出）。 */

__declspec(dllimport) void *__stdcall SetUnhandledExceptionFilter(void *);
__declspec(dllimport) void *__stdcall AddVectoredExceptionHandler(unsigned long, void *);
__declspec(dllimport) void *__stdcall GetStdHandle(unsigned long);
__declspec(dllimport) void *__stdcall GetModuleHandleA(const char *);
__declspec(dllimport) int __stdcall WriteFile(void *, const void *, unsigned long, unsigned long *, void *);
__declspec(dllimport) void __stdcall ExitProcess(unsigned);

static void ry_put(const char *s, unsigned long n)
{
	unsigned long done;
	WriteFile(GetStdHandle((unsigned long)-12), s, n, &done, 0);
}

static void ry_puthex(unsigned long long v)
{
	char b[18];
	int i;
	b[0] = '0'; b[1] = 'x';
	for (i = 0; i < 16; i++) {
		unsigned d = (unsigned)((v >> ((15 - i) * 4)) & 0xf);
		b[2 + i] = (char)(d < 10 ? '0' + d : 'a' + d - 10);
	}
	ry_put(b, 18);
}

static long __stdcall ry_seh(void *info)
{
	unsigned long long *p = (unsigned long long *)info;
	unsigned long long er = p[0], cr = p[1];
	unsigned code = *(unsigned *)er;
	unsigned long long addr = *(unsigned long long *)(er + 16);
	unsigned long long dat = *(unsigned long long *)(er + 40);
	unsigned long long rsi = *(unsigned long long *)(cr + 0xA8);
	unsigned long long rsp = *(unsigned long long *)(cr + 0x98);
	unsigned long long rax = *(unsigned long long *)(cr + 0x78);
	unsigned long long ret = *(unsigned long long *)rsp;
	unsigned long long base = (unsigned long long)GetModuleHandleA(0);
	ry_put("\n[RY] EXC code=", 15);
	ry_puthex(code);
	ry_put(" dat=", 5);
	ry_puthex(dat);
	ry_put(" rax=", 5);
	ry_puthex(rax);
	ry_put(" rsi=", 5);
	ry_puthex(rsi);
	ry_put(" rva=", 5);
	ry_puthex(addr - base);
	ry_put(" ret=", 5);
	ry_puthex(ret - base);
	ry_put("\n", 1);
	ExitProcess(0xDEAD);
	return 1;
}

void ry_install_seh(void)
{
	AddVectoredExceptionHandler(1, ry_seh);
	SetUnhandledExceptionFilter(ry_seh);
}

/* clang 在 windows-gnu 下给 main 生成的构造钩子（空实现即可）。 */
void __main(void) {}

/* compiler-rt 的 __builtin_cpu_supports 支持数据：这里退化为「无扩展」，
 * 使 AVX2 等分派走标量路径（结果正确，仅性能不同），避免引入 compiler-rt。 */
struct ry_cpu_model {
	unsigned int __cpu_vendor;
	unsigned int __cpu_type;
	unsigned int __cpu_subtype;
	unsigned int __cpu_features[1];
};
struct ry_cpu_model __cpu_model = { 0, 0, 0, { 0 } };
unsigned int __cpu_features2[3];
void __cpu_indicator_init(void) {}

/* x64 栈探测：clang 为大栈帧函数（如 vfprintf）生成 ___chkstk_ms 调用。 */
__asm__(
".text\n"
".globl ___chkstk_ms\n"
"___chkstk_ms:\n"
"    push %rcx\n"
"    push %rax\n"
"    cmp $0x1000, %rax\n"
"    lea 24(%rsp), %rcx\n"
"    jb 2f\n"
"1:  sub $0x1000, %rcx\n"
"    testb $0xff, (%rcx)\n"
"    sub $0x1000, %rax\n"
"    cmp $0x1000, %rax\n"
"    ja 1b\n"
"2:  sub %rax, %rcx\n"
"    testb $0xff, (%rcx)\n"
"    pop %rax\n"
"    pop %rcx\n"
"    ret\n"
);
