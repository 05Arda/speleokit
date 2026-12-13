/* Win32 and MSVC runtime subset used by the export and import modules
   (wallsvg, wallshp, wall-wrl, wallexp, wallsef, wallcss). Implemented in src/win32_shim.cpp. */
#ifndef WIN32_SHIM_H
#define WIN32_SHIM_H
#include "walls_compat.h"
#include <errno.h>
#include <sys/stat.h>
#include <time.h>

/* Macros in <windows.h>; functions here, so that the C++ library headers still work. */
#ifdef __cplusplus
template <class A, class B> inline A min(A a, B b) { return a < (A)b ? a : (A)b; }
template <class A, class B> inline A max(A a, B b) { return a > (A)b ? a : (A)b; }
#endif

typedef DWORD COLORREF;
typedef unsigned char byte;
typedef struct tagPOINT { LONG x, y; } POINT;
typedef HANDLE HDC;

#ifndef _MAX_PATH
#define _MAX_PATH 260
#endif
#define CDECL
#define __declspec(x)
#define DLLExportC extern "C"
#define _expand(p, n) (p)   /* only ever used to shrink a block */
typedef signed char INT8;
#define _cdecl
#define _inline inline
#define LOWORD(l) ((WORD)(DWORD)(l))
#define HIWORD(l) ((WORD)(((DWORD)(l)) >> 16))
#define LOBYTE(w) ((BYTE)(WORD)(w))
#define HIBYTE(w) ((BYTE)(((WORD)(w)) >> 8))
#define MAKEWORD(a, b) ((WORD)(((BYTE)(a)) | (((WORD)((BYTE)(b))) << 8)))
#define MAKELONG(a, b) ((LONG)(((WORD)(a)) | (((DWORD)((WORD)(b))) << 16)))
#define GetRValue(rgb) ((BYTE)(rgb))
#define GetGValue(rgb) ((BYTE)(((WORD)(rgb)) >> 8))
#define GetBValue(rgb) ((BYTE)((rgb) >> 16))
#define _INTSIZEOF(n) ((sizeof(n) + sizeof(int) - 1) & ~(sizeof(int) - 1))
#define wvsprintf vsprintf
#define memicmp strncasecmp
#define _memicmp strncasecmp
#define _strdup strdup
#define _isnan isnan

char *walls_fcvt(double value, int digits, int *dec, int *sign);
#define _fcvt walls_fcvt
char *walls_itoa(int value, char *buf, int radix);
#define _itoa walls_itoa
#define itoa walls_itoa
char *walls_strdate(char *buf);
char *walls_strtime(char *buf);
#define _strdate walls_strdate
#define _strtime walls_strtime

/* Files: names may use either slash; text mode translates CR-LF as MSVC does. */
FILE *walls_fopen(const char *name, const char *mode);
int walls_unlink(const char *name);
int walls_access(const char *name, int mode);
int walls_mkdir(const char *name);
LPSTR walls_FullPath(LPCSTR name, LPCSTR ext);
BOOL walls_SetCurrentDirectory(const char *name);
#define fopen walls_fopen
#define _unlink walls_unlink
#define _access walls_access
#define _mkdir walls_mkdir
#define SetCurrentDirectory walls_SetCurrentDirectory

struct _finddata_t { unsigned attrib; char name[260]; };
enum { _A_HIDDEN = 2, _A_SYSTEM = 4, _A_SUBDIR = 16 };
long _findfirst(const char *spec, struct _finddata_t *data);
int _findnext(long handle, struct _finddata_t *data);
int _findclose(long handle);

typedef struct { DWORD dwLowDateTime, dwHighDateTime; } FILETIME;
typedef struct { WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds; } SYSTEMTIME;
typedef struct {
    DWORD dwFileAttributes;
    FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime;
    DWORD nFileSizeHigh, nFileSizeLow;
} WIN32_FILE_ATTRIBUTE_DATA;
enum { GetFileExInfoStandard, FILE_ATTRIBUTE_READONLY = 1, FILE_ATTRIBUTE_DIRECTORY = 16 };
BOOL GetFileAttributesEx(const char *name, int level, WIN32_FILE_ATTRIBUTE_DATA *data);
BOOL FileTimeToSystemTime(const FILETIME *ft, SYSTEMTIME *st);                          /* local time */
BOOL SystemTimeToTzSpecificLocalTime(void *tz, const SYSTEMTIME *utc, SYSTEMTIME *loc); /* plain copy */

/* GDI path flattening, used for the floor polygons of an attached SVG. */
enum { PT_CLOSEFIGURE = 1, PT_LINETO = 2, PT_BEZIERTO = 4, PT_MOVETO = 6 };
HDC GetDC(void *wnd);
int ReleaseDC(void *wnd, HDC dc);
BOOL BeginPath(HDC dc);
BOOL EndPath(HDC dc);
BOOL PolyDraw(HDC dc, const POINT *pt, const BYTE *types, int count);
BOOL FlattenPath(HDC dc);
int GetPath(HDC dc, POINT *pt, BYTE *types, int count);

/* The wallsvg.xml template is the only resource looked up by name. */
extern char walls_svg_template[], walls_svg_template_end[];
#define RT_HTML 23
static inline HMODULE GetModuleHandle(const char *) { return (HMODULE)1; }
#undef FindResource
#define FindResource(module, name, type) ((HRSRC)walls_svg_template)
#define SizeofResource(module, res) ((DWORD)(walls_svg_template_end - walls_svg_template))
#endif
