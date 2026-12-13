/* The MFC classes that the original Gradient.h and Gradient.cpp use. CArchive only reads. */
#ifndef MFC_GRADIENT_H
#define MFC_GRADIENT_H
#include <stdio.h>
#include <vector>
class CObject {};
typedef void *POSITION;
class CPalette;
class CRect;
#define DECLARE_SERIAL(c)
#define IMPLEMENT_SERIAL(c, base, schema)
template <class T, class R> class CArray {
    std::vector<T> v;
public:
    int GetSize() const { return (int)v.size(); }
    int GetUpperBound() const { return (int)v.size() - 1; }
    void SetSize(int n) { v.resize(n); }
    void RemoveAll() { v.clear(); }
    void RemoveAt(int i) { v.erase(v.begin() + i); }
    void Add(const T &t) { v.push_back(t); }
    T &operator[](int i) { return v[i]; }
    const T &operator[](int i) const { return v[i]; }
};
class CArchive {
    FILE *f;
public:
    bool ok;
    explicit CArchive(FILE *file) : f(file), ok(file != 0) {}
    bool IsLoading() const { return true; }
    bool Read(void *p, size_t n) { if (ok && fread(p, 1, n, f) != n) ok = false; if (!ok) memset(p, 0, n); return ok; }
    template <class T> CArchive &operator>>(T &t) { Read(&t, sizeof(t)); return *this; }
    template <class T> CArchive &operator<<(const T &) { return *this; }
};
#endif
