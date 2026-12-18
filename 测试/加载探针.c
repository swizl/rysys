/* 加载 musl 原型 DLL 的探针宿主：LoadLibrary → 探针 → FreeLibrary，重复 3 次。
 *
 * 用 musl 静态链接（与 新日月.dll 客户端一致），只依赖 kernel32 的加载 API，
 * 因此 DLL 内的 musl 与宿主内的 musl 是两份独立静态实例，不会互相串符号。
 * 路径用 LoadLibraryW（argv 是 UTF-8，先转 UTF-16），避免中文名被当成 ANSI。
 */
#include <stdio.h>

typedef void *HMODULE;
typedef int (*探针函数)(void);

__declspec(dllimport) HMODULE __stdcall LoadLibraryW(const unsigned short *);
__declspec(dllimport) 探针函数 __stdcall GetProcAddress(HMODULE, const char *);
__declspec(dllimport) int __stdcall FreeLibrary(HMODULE);
__declspec(dllimport) int __stdcall MultiByteToWideChar(unsigned, unsigned long,
	const char *, int, unsigned short *, int);

int main(int argc, char **argv)
{
	const char *path = argc > 1 ? argv[1] : "musl原型.dll";
	unsigned short wpath[1024];
	int i, fails = 0;

	if (MultiByteToWideChar(65001 /*CP_UTF8*/, 0, path, -1, wpath, 1024) <= 0) {
		printf("FAIL: 路径转换失败\n");
		return 5;
	}

	for (i = 0; i < 3; i++) {
		HMODULE h = LoadLibraryW(wpath);
		探针函数 f;
		int r;

		if (!h) {
			printf("FAIL: LoadLibrary %s（第 %d 次）\n", path, i + 1);
			return 1;
		}
		/* 导出名在 PE 里就是 UTF-8 字节，GetProcAddress 按字节比较。 */
		f = GetProcAddress(h, "探针");
		if (!f) {
			printf("FAIL: GetProcAddress 探针\n");
			FreeLibrary(h);
			return 2;
		}
		r = f();
		printf("第 %d 次：探针返回 %d\n", i + 1, r);
		if (r) fails++;
		if (!FreeLibrary(h)) {
			printf("FAIL: FreeLibrary\n");
			return 3;
		}
	}
	fflush(stdout);
	if (fails) {
		printf("FAIL: %d/3\n", fails);
		return 4;
	}
	printf("PASS: musl DLL 探针 3/3\n");
	return 0;
}
