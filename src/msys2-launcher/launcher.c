#define __USE_MINGW_ANSI_STDIO 1
#define _UNICODE
#define _WIN32_WINNT 0x0601
#define WIN32_LEAN_AND_MEAN
#define PSAPI_VERSION 1
#include <windows.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdio.h>
#include <wchar.h>
整数 _CRT_glob = 0;

#include "macros.h"

// if any of the properties change, it's best to use a brand new AppID
#define APPID_REVISION 9

静态 空 显示错误(常量 wchar_t* desc, 常量 wchar_t* err, 常量 长整型 code) {
	wchar_t msg[1024];

	swprintf(msg, 1024, L"%ls. Reason: %ls (0x%lx)", desc, err, code);
	MessageBox(NULL, msg, L"Launcher error", MB_ICONEXCLAMATION | MB_OK);
}

静态 空 显示上次错误(常量 wchar_t* desc) {
	DWORD code;
	wchar_t* err;

	code = GetLastError();
	FormatMessage(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, code, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT), (LPWSTR)&err, 0, NULL);
	显示错误(desc, err, code);
	LocalFree(err);
}

静态 空 显示错误码(常量 wchar_t* desc) {
	wchar_t* err;

	err = _wcserror(errno);
	显示错误(desc, err, errno);
}

// adapted from http://www.partow.net/programming/hashfunctions/index.html
// MIT licensed
静态 无符号 整数 计算散列(常量 wchar_t* str, size_t length) {
	无符号 整数 hash = 0xAAAAAAAA;
	size_t i = 0;

	循环 (i = 0; i < length; ++str, ++i) {
		hash ^= ((i & 1) == 0)
			? ((hash <<  7) ^ (*str) * (hash >> 3))
			: (~((hash << 11) + ((*str) ^ (hash >> 5))))
		;
	}

	返回 hash;
}

静态 PROCESS_INFORMATION 启动子进程(wchar_t* cmdline) {
	STARTUPINFOW si;
	PROCESS_INFORMATION pi;
	DWORD code;

	ZeroMemory(&si, 大小(si));
	si.cb = 大小(si);
	ZeroMemory(&pi, 大小(pi));
	SetLastError(0);
	code = CreateProcess(NULL, cmdline, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi);
	如果 (code == 0) {
		显示上次错误(L"Could not start the shell");
		显示错误(L"The command was", cmdline, 0);
		返回 pi;
	}

	返回 pi;
}

静态 wchar_t* 设置环境(wchar_t* conffile) {
	整数 code;
	size_t buflen;
	size_t expandedlen;
	wchar_t* tmp;
	wchar_t* buf;
	wchar_t* expanded;
	wchar_t* msystem;
	FILE* handle;

	msystem = NULL;

	handle = _wfopen(conffile, L"rt");
	如果 (handle == NULL) {
		显示错误码(L"Could not open configuration file");
		返回 msystem;
	}

	buflen = 512;
	buf = (wchar_t*)malloc(buflen * 大小(wchar_t));
	*buf = L'\0';
	expandedlen = 2 * buflen;
	expanded = (wchar_t*)malloc(expandedlen * 大小(wchar_t));
	当 (true) {
		tmp = fgetws(buf + wcslen(buf), buflen - wcslen(buf), handle);
		如果 (tmp == NULL && !feof(handle)) {
			显示错误码(L"Could not read from configuration file");
			返回 NULL;
		}

		tmp = buf + wcslen(buf) - 1;
		如果 (!feof(handle) && *tmp != L'\n') {
			buflen *= 2;
			buf = (wchar_t*)realloc(buf, buflen * 大小(wchar_t));
			继续;
		}
		如果 (!feof(handle)) {
			*tmp = L'\0';
		}

		如果 (*buf != L'\0' && *buf != L'#') {
			tmp = wcschr(buf, L'=');
			如果 (tmp != NULL) {
				*tmp++ = L'\0';
				当 (expandedlen < 32768) {
					code = ExpandEnvironmentStrings(tmp, expanded, expandedlen);
					如果 ((size_t)code <= expandedlen) {
						中断;
					}
					expandedlen *= 2;
					expanded = (wchar_t*)realloc(expanded, expandedlen * 大小(wchar_t));
				}
				如果 ((*tmp != L'\0' && code == 0) || (size_t)code > expandedlen) {
					显示上次错误(L"Could not expand string");
				}
				如果 (0 == wcscmp(L"MSYSTEM", buf)) {
					msystem = _wcsdup(expanded);
					如果 (msystem == NULL) {
						显示错误(L"Could not duplicate string", expanded, 0);
						返回 NULL;
					}
				}
				code = SetEnvironmentVariable(buf, expanded);
				如果 (code == 0) {
					显示上次错误(L"Could not set environment variable");
				}
			} 否则 {
				显示错误(L"Could not parse environment line", buf, 0);
			}
		}

		*buf = L'\0';
		如果 (feof(handle)) {
			中断;
		}
	}

	code = fclose(handle);
	如果 (code != 0) {
		显示错误码(L"Could not close configuration file");
	}

	返回 msystem;
}

// wmain 是 CRT 约定的入口符号，必须保留原名；实际逻辑放在中文名的 主函数 里。
静态 整数 主函数(整数 argc, wchar_t* argv[]);

整数 wmain(整数 argc, wchar_t* argv[]) {
	返回 主函数(argc, argv);
}

静态 整数 主函数(整数 argc, wchar_t* argv[]) {
	PROCESS_INFORMATION child;
	整数 code;
	size_t buflen;
	wchar_t* buf;
	wchar_t* tmp;
	wchar_t* args;
	wchar_t* msystem;
	wchar_t* msysdirhash;
	wchar_t msysdir[PATH_MAX];
	wchar_t exepath[PATH_MAX];
	wchar_t confpath[PATH_MAX];

	code = GetModuleFileName(NULL, exepath, 大小(exepath) / 大小(*exepath));
	如果 (code == 0) {
		显示上次错误(L"Could not determine executable path");
		返回 __LINE__;
	}

	tmp = exepath;
	当 ((tmp = wcschr(tmp, L'/')) != NULL) {
		*tmp = L'\\';
	}

	wcscpy(msysdir, exepath);
	tmp = wcsrchr(msysdir, L'\\');
	如果 (tmp == NULL) {
		显示错误(L"Could not find root directory", msysdir, 0);
		返回 __LINE__;
	}
	*tmp = L'\0';

	msysdirhash = (wchar_t*)alloca(10 * 大小(wchar_t)); // dot + unsigned int as %x + null
	如果 (msysdirhash == NULL) {
		显示错误(L"Could not allocate memory", L"", 0);
		返回 __LINE__;
	}
	如果 (wcsicmp(msysdir, L"C:\\msys64") == 0) {
		code = swprintf(msysdirhash, 10, L""); // no change in AppID for default installations
	} 否则 {
		code = swprintf(msysdirhash, 10, L".%8x", 计算散列(msysdir, wcslen(msysdir)));
	}
	如果 (code < 0) {
		显示错误码(L"Could not write to buffer");
		返回 __LINE__;
	}

	wcscpy(confpath, exepath);
	tmp = confpath + wcslen(confpath) - wcslen(LAUNCHER_EXE_SUFFIX);
	如果 (wcsicmp(LAUNCHER_EXE_SUFFIX, tmp) != 0) {
		显示错误(L"Could not find configuration file", confpath, 0);
		返回 __LINE__;
	}
	wcscpy(tmp, LAUNCHER_CONF_SUFFIX);

	如果 (argc > 1) {
		code = SetEnvironmentVariable(L"CHERE_INVOKING", L"1");
		如果 (code == 0) {
			显示上次错误(L"Could not set environment variable");
		}
	}

	msystem = 设置环境(confpath);
	如果 (msystem == NULL) {
		显示错误(L"Did not find the MSYSTEM variable", confpath, 0);
		返回 __LINE__;
	}

	code = SetEnvironmentVariable(L"MSYSCON", L"mintty.exe");
	如果 (code == 0) {
		显示上次错误(L"Could not set environment variable");
	}

	args = GetCommandLine();
	tmp = argv[0];
	当 (*tmp != L'\0') {
		如果 (*args == *tmp) {
			args++;
			tmp++;
		} 否则 如果 (*args == L'"') {
			args++;
		} 否则 {
			显示错误(L"Could not parse command name", argv[0], 0);
			返回 __LINE__;
		}
	}
	当 (*args == L'"') {
		args++;
	}
	当 (*args == L' ') {
		args++;
	}

	code = -1;
	buf = NULL;
	buflen = 1024;
	当 (code < 0 && buflen < 8192) {
		buf = (wchar_t*)realloc(buf, buflen * 大小(wchar_t));
		如果 (buf == NULL) {
			显示错误(L"Could not allocate memory", L"", 0);
			返回 __LINE__;
		}
		code = swprintf(buf, buflen, L"%ls\\usr\\bin\\mintty.exe -i '%ls' -o 'AppLaunchCmd=%ls' -o 'AppID=MSYS2.Shell.%ls.%d%ls' -o 'AppName=MSYS2 %ls Shell' -t 'MSYS2 %ls Shell' --store-taskbar-properties -- %ls %ls", msysdir, exepath, exepath, msystem, APPID_REVISION, msysdirhash, msystem, msystem, argc == 1 ? L"-" : L"/usr/bin/sh -lc '\"$@\"' sh", args);
		buflen *= 2;
	}
	如果 (code < 0) {
		显示错误码(L"Could not write to buffer");
		返回 __LINE__;
	}

	child = 启动子进程(buf);
	如果 (child.hProcess == NULL) {
		返回 __LINE__;
	}

	free(buf);
	buf = NULL;

	返回 0;
}
