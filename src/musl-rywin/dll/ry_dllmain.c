/* rysys musl 移植层：DLL 入口与自检探针（M1 原型）。
 *
 * PE 的 DLL 入口签名是 BOOL DllMain(HINSTANCE, DWORD, LPVOID)；minGW 的
 * crt2.o 通常提供 _DllMainCRTStartup 再转调 DllMain，但 musl 分支不链接
 * crt2.o，所以这里直接提供 _DllMainCRTStartup 作为链接入口。
 */
#include <errno.h>
#include <locale.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void ry_dll_global_init(void);
void ry_dll_global_fini(void);

/* 自备 __dso_handle（PE 下没有 crtbegin.o，musl 自身也不提供）。 */
void *__dso_handle = &__dso_handle;

/* 导出符号名保持中文：riscv 之外的 x64 COFF 未修饰名即名字本身。 */
int __declspec(dllexport) 探针(void);

int _DllMainCRTStartup(void *hinst, unsigned long reason, void *reserved)
{
	(void)hinst;
	(void)reserved;
	switch (reason) {
	case 1: /* DLL_PROCESS_ATTACH */
		ry_dll_global_init();
		return 1;
	case 0: /* DLL_PROCESS_DETACH */
		/* reserved 非空表示进程正在终止，此时不做清理（与 CRT 约定一致）。 */
		if (!reserved) ry_dll_global_fini();
		return 1;
	}
	return 1;
}

static void ry_probe_atexit(void)
{
}

static void *ry_probe_worker(void *p)
{
	char b[32];
	(void)p;
	errno = 42;
	if (errno != 42) return (void *)1;
	snprintf(b, sizeof b, "%d", 7);
	if (strcmp(b, "7")) return (void *)2;
	return 0;
}

/* 返回 0 表示全部通过；非 0 是失败码（冒烟脚本按此判定）。 */
int 探针(void)
{
	char *p;
	pthread_t t;
	void *ret;
	double d;

	/* 不带换行：验证 PROCESS_DETACH 时 __stdio_exit 会冲刷缓冲区。 */
	printf("probe: printf ok");
	fprintf(stderr, "probe: fprintf ok\n");

	p = malloc(64);
	if (!p) return 10;
	memset(p, 0x5a, 64);
	if ((unsigned char)p[63] != 0x5a) { free(p); return 11; }
	free(p);

	d = strtod("3.5e2", 0);
	if (d != 350.0) return 12;
	if (!setlocale(LC_ALL, "C")) return 13;
	if (atexit(ry_probe_atexit)) return 14;

	if (pthread_create(&t, 0, ry_probe_worker, 0)) return 15;
	if (pthread_join(t, &ret)) return 16;
	if ((uintptr_t)ret) return 17;
	return 0;
}
