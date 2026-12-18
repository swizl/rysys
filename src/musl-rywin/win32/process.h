/* rysys musl 移植层：process.h（CRT 进程/线程接口，实现在 rywin_shim.c）。 */
#ifndef RYWIN_PROCESS_H
#define RYWIN_PROCESS_H

#include <stdint.h>
#include "windows.h"

#define _P_WAIT    0
#define _P_NOWAIT  1
#define _P_OVERLAY 2
#define _P_NOWAITO 3
#define _P_DETACH  4

uintptr_t __cdecl _beginthread(void (__cdecl *)(void *), unsigned, void *);
uintptr_t __cdecl _beginthreadex(void *, unsigned, unsigned (__stdcall *)(void *), void *, unsigned, unsigned *);

intptr_t __cdecl _wspawnlp(int, const wchar_t *, const wchar_t *, ...);
intptr_t __cdecl _cwait(int *, intptr_t, int);
intptr_t __cdecl _wspawnl(int, const wchar_t *, const wchar_t *, ...);

#endif /* RYWIN_PROCESS_H */
