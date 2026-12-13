// Win32/MSVC runtime functions behind compat/win32_shim.h.
#include "win32_shim.h"
#include <dirent.h>
#include <fnmatch.h>
#include <algorithm>
#include <string>
#include <vector>
#undef fopen

static std::string unixPath(const char *name)
{
    std::string s = name;
    for (char &c : s) if (c == '\\') c = '/';
    return s;
}

// The actual name of an existing file whose directory part is correct but whose case is not.
static std::string existing(const char *name)
{
    std::string s = unixPath(name);
    if (!access(s.c_str(), F_OK)) return s;
    size_t slash = s.rfind('/');
    std::string dir = slash == std::string::npos ? "" : s.substr(0, slash + 1), base = s.substr(dir.size());
    if (DIR *d = opendir(dir.empty() ? "." : dir.c_str())) {
        while (dirent *e = readdir(d))
            if (!strcasecmp(e->d_name, base.c_str())) { s = dir + e->d_name; break; }
        closedir(d);
    }
    return s;
}

// Text streams: CR-LF in the file, LF in memory. Only whole-file sequential use plus
// ftell()/fseek() to a position returned by ftell() is needed.
static ssize_t crWrite(void *c, const char *buf, size_t n)
{
    FILE *f = (FILE *)c;
    for (size_t i = 0; i < n; i++)
        if ((buf[i] == '\n' && putc('\r', f) == EOF) || putc(buf[i], f) == EOF) return 0;
    return (ssize_t)n;
}
static int crClose(void *c) { return fclose((FILE *)c); }

FILE *walls_fopen(const char *name, const char *mode)
{
    bool binary = strchr(mode, 'b') != nullptr;
    if (*mode == 'r') {
        FILE *f = fopen(existing(name).c_str(), "rb");
        if (!f || binary) return f;
        FILE *t = tmpfile();
        for (int c, held = 0; t;) {
            c = getc(f);
            if (held && c != '\n') putc('\r', t);
            held = c == '\r';
            if (c == EOF || c == 0x1A) break;
            if (!held) putc(c, t);
        }
        fclose(f);
        if (t) rewind(t);
        return t;
    }
    FILE *f = fopen(unixPath(name).c_str(), "wb");
    if (!f || binary) return f;
    cookie_io_functions_t io = {nullptr, crWrite, nullptr, crClose};
    return fopencookie(f, "w", io);
}

int walls_unlink(const char *name) { return unlink(unixPath(name).c_str()); }
int walls_access(const char *name, int mode) { return access(existing(name).c_str(), mode); }
int walls_mkdir(const char *name) { return mkdir(unixPath(name).c_str(), 0777); }
BOOL walls_SetCurrentDirectory(const char *name) { return !chdir(unixPath(name).c_str()); }

// dos_FullPath() with the semantics of its Windows branch; returns backslash paths,
// which the modules expect when they take a path apart.
LPSTR walls_FullPath(LPCSTR name, LPCSTR ext)
{
    static char out[_MAX_PATH + 2];
    std::string s = unixPath(name);
    if (s.empty() || s[0] != '/') {
        char cwd[_MAX_PATH];
        if (!getcwd(cwd, sizeof(cwd))) return nullptr;
        s = std::string(cwd) + "/" + s;
    }
    std::vector<std::string> parts;
    for (size_t i = 0; i < s.size();) {
        size_t j = s.find('/', i);
        if (j == std::string::npos) j = s.size();
        std::string p = s.substr(i, j - i);
        if (p == "..") { if (!parts.empty()) parts.pop_back(); }
        else if (!p.empty() && p != ".") parts.push_back(p);
        i = j + 1;
    }
    if (ext && *ext && !parts.empty()) {
        std::string &f = parts.back();
        size_t dot = f.find('.');
        if (*ext == '.') f = f.substr(0, dot) + ext;
        else if (dot == std::string::npos) f += std::string(".") + ext;
    }
    std::string r;
    for (auto &p : parts) r += "\\" + p;
    if (r.size() > _MAX_PATH) return nullptr;
    return strcpy(out, r.c_str());
}

// ---- directory search ----

struct Search { std::vector<std::string> names; size_t next = 0; };

long _findfirst(const char *spec, struct _finddata_t *data)
{
    std::string s = unixPath(spec);
    size_t slash = s.rfind('/');
    std::string dir = slash == std::string::npos ? "./" : s.substr(0, slash + 1), pat = s.substr(slash + 1);
    Search *h = new Search;
    if (DIR *d = opendir(dir.c_str())) {
        while (dirent *e = readdir(d)) {
            struct stat st;
            if (!fnmatch(pat.c_str(), e->d_name, FNM_CASEFOLD | FNM_PERIOD | FNM_NOESCAPE) &&
                !stat((dir + e->d_name).c_str(), &st) && S_ISREG(st.st_mode) && strlen(e->d_name) < sizeof(data->name))
                h->names.push_back(e->d_name);
        }
        closedir(d);
    }
    std::sort(h->names.begin(), h->names.end());
    if (!_findnext((long)h, data)) return (long)h;
    delete h;
    return -1;
}
int _findnext(long handle, struct _finddata_t *data)
{
    Search *h = (Search *)handle;
    if (h->next >= h->names.size()) return -1;
    data->attrib = 0;
    strcpy(data->name, h->names[h->next++].c_str());
    return 0;
}
int _findclose(long handle) { delete (Search *)handle; return 0; }

BOOL GetFileAttributesEx(const char *name, int, WIN32_FILE_ATTRIBUTE_DATA *data)
{
    struct stat st;
    memset(data, 0, sizeof(*data));
    if (stat(existing(name).c_str(), &st)) return FALSE;
    data->nFileSizeLow = (DWORD)st.st_size;
    data->ftLastWriteTime.dwLowDateTime = (DWORD)st.st_mtime;
    if (S_ISDIR(st.st_mode)) data->dwFileAttributes |= FILE_ATTRIBUTE_DIRECTORY;
    if (!(st.st_mode & 0222)) data->dwFileAttributes |= FILE_ATTRIBUTE_READONLY;
    return TRUE;
}
BOOL FileTimeToSystemTime(const FILETIME *ft, SYSTEMTIME *st)
{
    time_t t = (time_t)ft->dwLowDateTime;
    struct tm *p = localtime(&t);
    if (!p) return FALSE;
    *st = {(WORD)(p->tm_year + 1900), (WORD)(p->tm_mon + 1), (WORD)p->tm_wday, (WORD)p->tm_mday,
           (WORD)p->tm_hour, (WORD)p->tm_min, (WORD)p->tm_sec, 0};
    return TRUE;
}
BOOL SystemTimeToTzSpecificLocalTime(void *, const SYSTEMTIME *utc, SYSTEMTIME *loc) { *loc = *utc; return TRUE; }

// ---- C runtime ----

char *walls_fcvt(double value, int digits, int *dec, int *sign)
{
    static char out[400];
    *sign = value < 0;
    char buf[400];
    snprintf(buf, sizeof(buf), "%.*f", digits, fabs(value));
    char *dot = strchr(buf, '.');
    *dec = dot ? (int)(dot - buf) : (int)strlen(buf);
    if (dot) memmove(dot, dot + 1, strlen(dot));
    char *p = buf;
    // Digits only. Zeros after the decimal point are kept (dec stays 0): the callers ignore a negative dec,
    // and would turn 0.05 into 0.5 with the string "5" that the MSVC function returns.
    while (*p == '0' && *dec > 0) { p++; --*dec; }
    return strcpy(out, p);
}
char *walls_itoa(int value, char *buf, int radix)
{
    sprintf(buf, radix == 16 ? "%x" : "%d", value);
    return buf;
}
static char *now(char *buf, const char *fmt, size_t n)
{
    time_t t = time(nullptr);
    strftime(buf, n, fmt, localtime(&t));
    return buf;
}
char *walls_strdate(char *buf) { return now(buf, "%m/%d/%y", 9); }
char *walls_strtime(char *buf) { return now(buf, "%H:%M:%S", 9); }

// ---- GDI paths ----

static std::vector<POINT> pathPt;
static std::vector<BYTE> pathTyp;

HDC GetDC(void *) { return (HDC)1; }
int ReleaseDC(void *, HDC) { return 1; }
BOOL BeginPath(HDC) { pathPt.clear(); pathTyp.clear(); return TRUE; }
BOOL EndPath(HDC) { return TRUE; }
BOOL PolyDraw(HDC, const POINT *pt, const BYTE *types, int count)
{
    pathPt.assign(pt, pt + count);
    pathTyp.assign(types, types + count);
    return TRUE;
}
static void bezier(const double *p, int depth, std::vector<POINT> &out)
{
    // Flat enough when both control points are within a unit of the chord.
    double dx = p[6] - p[0], dy = p[7] - p[1], len = hypot(dx, dy);
    double d1 = len ? fabs((p[2] - p[0]) * dy - (p[3] - p[1]) * dx) / len : hypot(p[2] - p[0], p[3] - p[1]);
    double d2 = len ? fabs((p[4] - p[0]) * dy - (p[5] - p[1]) * dx) / len : hypot(p[4] - p[0], p[5] - p[1]);
    if (depth > 10 || (d1 < 1 && d2 < 1)) {
        out.push_back({(LONG)lround(p[6]), (LONG)lround(p[7])});
        return;
    }
    double a[8], b[8];
    for (int k = 0; k < 2; k++) {
        double p0 = p[k], p1 = p[2 + k], p2 = p[4 + k], p3 = p[6 + k];
        double q0 = (p0 + p1) / 2, q1 = (p1 + p2) / 2, q2 = (p2 + p3) / 2, r0 = (q0 + q1) / 2, r1 = (q1 + q2) / 2, m = (r0 + r1) / 2;
        a[k] = p0; a[2 + k] = q0; a[4 + k] = r0; a[6 + k] = m;
        b[k] = m; b[2 + k] = r1; b[4 + k] = q2; b[6 + k] = p3;
    }
    bezier(a, depth + 1, out);
    bezier(b, depth + 1, out);
}
BOOL FlattenPath(HDC)
{
    std::vector<POINT> pt;
    std::vector<BYTE> typ;
    for (size_t i = 0; i < pathPt.size();) {
        if ((pathTyp[i] & ~PT_CLOSEFIGURE) != PT_BEZIERTO || !i || i + 2 >= pathPt.size()) {
            pt.push_back(pathPt[i]);
            typ.push_back(pathTyp[i++]);
            continue;
        }
        double p[8] = {(double)pathPt[i - 1].x, (double)pathPt[i - 1].y, (double)pathPt[i].x, (double)pathPt[i].y,
                       (double)pathPt[i + 1].x, (double)pathPt[i + 1].y, (double)pathPt[i + 2].x, (double)pathPt[i + 2].y};
        bezier(p, 0, pt);
        typ.resize(pt.size(), PT_LINETO);
        typ.back() |= pathTyp[i + 2] & PT_CLOSEFIGURE;
        i += 3;
    }
    pathPt.swap(pt);
    pathTyp.swap(typ);
    return TRUE;
}
int GetPath(HDC, POINT *pt, BYTE *types, int count)
{
    int n = (int)pathPt.size();
    if (!count) return n;
    if (count < n) return -1;
    memcpy(pt, pathPt.data(), n * sizeof(POINT));
    memcpy(types, pathTyp.data(), n);
    return n;
}
