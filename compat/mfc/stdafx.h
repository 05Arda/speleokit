/* Replaces the MFC precompiled headers of wall-wrl.cpp, wallisef.cpp and wallcss.cpp. */
#ifndef WALLS_MFC_STDAFX_H
#define WALLS_MFC_STDAFX_H
#include "windows.h"
#include <algorithm>
#include <ctype.h>
#include <string>
#include <vector>
#include <trx_str.h>
#include <dos_io.h>
#define dos_FullPath walls_FullPath
#define AfxWinInit(module, prev, cmd, show) TRUE
#define GetCommandLine() ""
#define _tprintf printf
#define _T(s) s
inline int AfxMessageBox(LPCSTR) { return 0; }   // the same text is returned through ErrMsg()

class CString {   // the operations these modules use
    std::string s;
    static std::string vformat(const char *fmt, va_list va)
    {
        char buf[4096];
        vsnprintf(buf, sizeof(buf), fmt, va);
        return buf;
    }
public:
    CString() {}
    explicit CString(const char *p) : s(p ? p : "") {}
    CString &operator=(const char *p) { s = p; return *this; }
    operator LPCSTR() const { return s.c_str(); }
    CString &operator+=(const char *p) { s += p; return *this; }
    CString &operator+=(char c) { s += c; return *this; }
    void TrimRight() { s.resize(s.find_last_not_of(" \t\r\n") + 1); }
    void SetString(const char *p, int n) { s.assign(p, n); }
    void SetString(const char *p) { s = p; }
    void Empty() { s.clear(); }
    void Truncate(int n) { s.resize(n); }
    void MakeUpper() { for (char &c : s) c = (char)toupper((unsigned char)c); }
    int ReverseFind(char c) const { size_t i = s.rfind(c); return i == std::string::npos ? -1 : (int)i; }
    void Format(const char *fmt, ...) { va_list va; va_start(va, fmt); s = vformat(fmt, va); va_end(va); }
#ifdef REVIEW_SHIM_H
    CString(char *p) : s(p ? p : "") {}
    void Format(UINT id, ...) { va_list va; va_start(va, id); s = vformat(walls_string(id), va); va_end(va); }
    void Insert(int at, char c) { s.insert((size_t)at, 1, c); }
#endif
    void AppendFormat(const char *fmt, ...) { va_list va; va_start(va, fmt); s += vformat(fmt, va); va_end(va); }
    int Compare(const char *p) const { return strcmp(s.c_str(), p); }
    int CompareNoCase(const char *p) const { return strcasecmp(s.c_str(), p); }
    int GetLength() const { return (int)s.size(); }
    BOOL IsEmpty() const { return s.empty(); }
    int Find(char c) const { size_t i = s.find(c); return i == std::string::npos ? -1 : (int)i; }
    CString &Trim()
    {
        size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
        s = a == std::string::npos ? "" : s.substr(a, b - a + 1);
        return *this;
    }
};
struct VEC_CSTR : std::vector<CString> {
    void push_back(const CString &c) { std::vector<CString>::push_back(c); }
    void push_back(const char *p) { std::vector<CString>::push_back(CString(p)); }
};
typedef VEC_CSTR::iterator it_cstr;
typedef VEC_CSTR::const_iterator cit_cstr;
#ifdef WALLS_MODULE_UTILITY
#include "utility.h"
#endif
#endif
