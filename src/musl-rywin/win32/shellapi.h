/* rysys musl 移植层：shellapi.h 兼容头。 */
#ifndef RYWIN_SHELLAPI_H
#define RYWIN_SHELLAPI_H

#include "windows.h"

#define FO_MOVE   0x0001
#define FO_COPY   0x0002
#define FO_DELETE 0x0003
#define FO_RENAME 0x0004

#define FOF_SILENT          0x0004
#define FOF_NOCONFIRMATION  0x0010
#define FOF_NOCONFIRMMKDIR  0x0200
#define FOF_NOERRORUI       0x0400
#define FOF_NO_UI (FOF_SILENT | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_NOCONFIRMMKDIR)

typedef struct {
    HWND hwnd;
    UINT wFunc;
    LPCWSTR pFrom;
    LPCWSTR pTo;
    WORD fFlags;
    BOOL fAnyOperationsAborted;
    LPVOID hNameMappings;
    LPCWSTR lpszProgressTitle;
} SHFILEOPSTRUCTW;

__declspec(dllimport) LPWSTR *WINAPI CommandLineToArgvW(LPCWSTR, int *);
__declspec(dllimport) int WINAPI SHFileOperationW(SHFILEOPSTRUCTW *);

#endif /* RYWIN_SHELLAPI_H */
