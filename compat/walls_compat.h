/* Stand-in for <windows.h>/<afxwin.h>: only what the original engine sources need. */
#ifndef WALLS_COMPAT_H
#define WALLS_COMPAT_H
#include <assert.h>
#include <float.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <trx_type.h>

typedef void *HANDLE;
typedef HANDLE HWND, HINSTANCE, HGLOBAL, HRSRC, HMODULE;
typedef union { struct { DWORD LowPart; LONG HighPart; }; long long QuadPart; } LARGE_INTEGER;
typedef char TCHAR, *LPTSTR;
typedef const char *LPCTSTR;
typedef unsigned int WPARAM;
typedef long LPARAM, LRESULT;

#define _huge
#define _HUGE
#define _vsnprintf vsnprintf
#define _snprintf snprintf
#define wsprintf sprintf
#define _stricmp strcasecmp
#define _strnicmp strncasecmp
#define stricmp strcasecmp
#define strupr _strupr
#define strlwr _strlwr
#define RGB(r,g,b) ((DWORD)((BYTE)(r)|((WORD)((BYTE)(g))<<8)|((DWORD)(BYTE)(b)<<16)))
#define ASSERT(x) assert(x)
#define FlushFileBuffers(h) (fsync(h) == 0)
#define _lseeki64(h, off, whence) lseek64((h), (off).QuadPart, (whence))

/* The only Windows resource the engine loads is the IGRF model (res/igrf.bin). */
#define MAKEINTRESOURCE(i) (i)
#define RT_RCDATA 10
#define FindResource(module, id, type) walls_find_resource(id)
#define LoadResource(module, res) ((HGLOBAL)(res))
#define LockResource(global) ((void *)(global))
#ifdef __cplusplus
extern "C"
#endif
void *walls_find_resource(int id);
#endif
