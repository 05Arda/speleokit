// render and print: drawings as PDF, PNG, EPS and EMF. rsvg-convert (librsvg) interprets the SVG; tiling and EMF are done here.
#include <algorithm>
#include <errno.h>
#include <expat.h>
#include <math.h>
#include <spawn.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "output.h"

extern char **environ;
extern "C" { void *gzopen(const char *, const char *); int gzread(void *, void *, unsigned); int gzclose(void *); }

static bool exists(const std::string &p) { struct stat st; return !stat(p.c_str(), &st); }
static bool endsWith(const std::string &s, const char *suffix) { size_t n = strlen(suffix); return s.size() >= n && !strcasecmp(s.c_str() + s.size() - n, suffix); }
static std::string trimmed(double v) { std::string s = num(v, 2); while (s.back() == '0') s.pop_back(); if (s.back() == '.') s.pop_back(); return s; }

bool isDrawing(const std::string &path) { return endsWith(path, ".pdf") || endsWith(path, ".png") || endsWith(path, ".emf") || endsWith(path, ".eps"); }

static int run(const std::vector<std::string> &args, std::string &errors)   // the exit code, or -1 if it cannot be started
{
    char log[] = "/tmp/speleokit-err-XXXXXX";
    int fd = mkstemp(log);
    std::vector<char *> argv;
    for (auto &a : args) argv.push_back((char *)a.c_str());
    argv.push_back(nullptr);
    posix_spawn_file_actions_t act;
    posix_spawn_file_actions_init(&act);
    if (fd >= 0) posix_spawn_file_actions_adddup2(&act, fd, 2);
    pid_t pid;
    int e = posix_spawnp(&pid, argv[0], &act, nullptr, argv.data(), environ), status = 0;
    posix_spawn_file_actions_destroy(&act);
    if (!e) while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    if (fd >= 0) {
        char buf[2000];
        ssize_t n = pread(fd, buf, sizeof(buf), 0);
        if (n > 0) errors.assign(buf, n);
        while (!errors.empty() && isspace((unsigned char)errors.back())) errors.pop_back();
        close(fd);
        unlink(log);
    }
    return e ? -1 : WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

struct Temp {   // files that disappear again
    std::vector<std::string> names;
    ~Temp() { for (auto &n : names) unlink(n.c_str()); }
    std::string write(const std::string &dir, const std::string &data, const char *ext)
    {
        for (const std::string &d : {dir, std::string("/tmp")}) {
            std::string name = d + "/.speleokit-XXXXXX" + ext;
            int fd = mkstemps(&name[0], strlen(ext));
            if (fd < 0) continue;
            names.push_back(name);
            bool ok = write_(fd, data);
            if (!close(fd) && ok) return name;
        }
        return "";
    }
private:
    static bool write_(int fd, const std::string &s) { for (size_t i = 0; i < s.size();) { ssize_t n = ::write(fd, s.data() + i, s.size() - i); if (n <= 0) return false; i += n; } return true; }
};

// ---- the page of an SVG ----

struct Page { size_t tag = 0, end = 0; double w = 0, h = 0, vx = 0, vy = 0, vw = 0, vh = 0; };   // millimetres and user units

static bool attribute(const std::string &tag, const char *name, size_t &at, size_t &len, std::string &value)
{
    for (size_t i = 0; (i = tag.find(name, i)) != std::string::npos; i++) {
        size_t j = i + strlen(name);
        while (j < tag.size() && isspace((unsigned char)tag[j])) j++;
        if (!i || !isspace((unsigned char)tag[i - 1]) || tag[j] != '=') continue;
        j++;
        while (j < tag.size() && isspace((unsigned char)tag[j])) j++;
        size_t k = j < tag.size() ? tag.find(tag[j], j + 1) : std::string::npos;
        if (k == std::string::npos) return false;
        at = i;
        len = k + 1 - i;
        value = tag.substr(j + 1, k - j - 1);
        return true;
    }
    return false;
}
static double millimetres(const std::string &s)
{
    char *end;
    double v = strtod(s.c_str(), &end);
    static const struct { const char *unit; double mm; } units[] = {{"mm", 1}, {"cm", 10}, {"in", 25.4}, {"pt", 25.4 / 72}, {"pc", 25.4 / 6}, {"px", 25.4 / 96}, {"", 25.4 / 96}};
    for (auto &u : units) if (!strcmp(end, u.unit)) return v * u.mm;
    return 0;
}
static bool readPage(const std::string &s, Page &p)
{
    for (size_t i = 0; i < s.size(); i++) {
        if (!s.compare(i, 4, "<!--")) { i = s.find("-->", i); if (i == std::string::npos) return false; continue; }
        if (s.compare(i, 4, "<svg") || !isspace((unsigned char)s[i + 4])) continue;
        p.tag = i;
        p.end = s.find('>', i);
        break;
    }
    if (!p.end || p.end == std::string::npos) return false;
    const std::string tag = s.substr(p.tag, p.end - p.tag);
    size_t a, b;
    std::string w, h, v;
    const bool box = attribute(tag, "viewBox", a, b, v);
    if (box) { for (char &ch : v) if (ch == ',') ch = ' '; if (sscanf(v.c_str(), "%lf %lf %lf %lf", &p.vx, &p.vy, &p.vw, &p.vh) != 4) return false; }
    if (attribute(tag, "width", a, b, w)) p.w = millimetres(w);
    if (attribute(tag, "height", a, b, h)) p.h = millimetres(h);
    if (!box) { p.vw = p.w * 96 / 25.4; p.vh = p.h * 96 / 25.4; }
    if (!p.w && !p.h) p.w = p.vw * 25.4 / 96;
    if (!p.w) p.w = p.h * p.vw / p.vh;
    if (!p.h) p.h = p.w * p.vh / p.vw;
    return p.w > 0 && p.h > 0 && p.vw > 0 && p.vh > 0;
}
static std::string withPage(const std::string &s, const Page &p, double w, double h, double vx, double vy, double vw, double vh, const std::string &extra)
{
    std::string tag = s.substr(p.tag, p.end - p.tag), v;
    size_t a, n;
    for (const char *name : {"width", "height", "viewBox"}) if (attribute(tag, name, a, n, v)) tag.erase(a, n);
    const bool empty = tag.back() == '/';
    if (empty) tag.pop_back();
    tag += " width=\"" + num(w, 4) + "mm\" height=\"" + num(h, 4) + "mm\" viewBox=\"" + num(vx, 5) + " " + num(vy, 5) + " " + num(vw, 5) + " " + num(vh, 5) + "\"";
    if (empty) return s.substr(0, p.tag) + tag + "/>";
    const size_t last = s.rfind("</svg");
    return s.substr(0, p.tag) + tag + s.substr(p.end, last - p.end) + extra + s.substr(last);
}

// ---- EMF, from the plain paths that rsvg-convert makes of any SVG ----

struct Matrix { double a = 1, b = 0, c = 0, d = 1, e = 0, f = 0; };
static Matrix operator*(const Matrix &m, const Matrix &n)   // n first
{
    Matrix r;
    r.a = m.a * n.a + m.c * n.b; r.b = m.b * n.a + m.d * n.b;
    r.c = m.a * n.c + m.c * n.d; r.d = m.b * n.c + m.d * n.d;
    r.e = m.a * n.e + m.c * n.f + m.e; r.f = m.b * n.e + m.d * n.f + m.f;
    return r;
}
struct Pt { double x, y; };
struct Piece { char op; Pt p[3]; };
typedef std::vector<Piece> Outline;

struct Emf {
    std::string data;
    unsigned records = 0;
    double w, h;                                  // in 0.01 mm
    Emf(double wmm, double hmm) : w(wmm * 100), h(hmm * 100) {}
    static void put(std::string &s, int v) { s.append((const char *)&v, 4); }
    void record(int type, const std::vector<int> &v = {})
    {
        put(data, type);
        put(data, 8 + 4 * (int)v.size());
        for (int x : v) put(data, x);
        records++;
    }
    static int at(double v) { return (int)lround(std::max(-1e8, std::min(1e8, v))); }
    void path(const Outline &o)
    {
        record(59);   // BEGINPATH
        for (size_t i = 0; i < o.size(); i++) {
            const Piece &q = o[i];
            if (q.op == 'M') { if (i + 1 < o.size() && o[i + 1].op != 'M') record(27, {at(q.p[0].x), at(q.p[0].y)}); }
            else if (q.op == 'L') record(54, {at(q.p[0].x), at(q.p[0].y)});
            else if (q.op == 'C') record(5, {0, 0, at(w), at(h), 3, at(q.p[0].x), at(q.p[0].y), at(q.p[1].x), at(q.p[1].y), at(q.p[2].x), at(q.p[2].y)});
            else record(61);
        }
        record(60);   // ENDPATH
    }
    void fill(const Outline &o, int color, bool evenOdd)
    {
        record(19, {evenOdd ? 1 : 2});
        record(39, {1, 0, color, 0});   // CREATEBRUSHINDIRECT
        record(37, {1});
        path(o);
        record(62, {0, 0, at(w), at(h)});
        record(37, {(int)0x80000000});   // a stock brush, so that ours can go
        record(40, {1});
    }
    void stroke(const Outline &o, int color, double width, int cap, int join)
    {
        record(95, {1, 0, 0, 0, 0, 0x10000 | cap | join, std::max(1, at(width)), 0, color, 0, 0});   // EXTCREATEPEN, geometric and solid
        record(37, {1});
        path(o);
        record(64, {0, 0, at(w), at(h)});
        record(37, {(int)0x80000007});
        record(40, {1});
    }
    std::string finish()
    {
        record(14, {0, 16, 20});
        std::string s;
        // Reference device: 10 pixels to the millimetre.
        const int ex[] = {1, 108, 0, 0, at(w / 10), at(h / 10), 0, 0, at(w), at(h), 0x464D4520, 0x10000, 0, 0, 0, 0, 0, 0, 10000, 10000, 1000, 1000, 0, 0, 0, 1000000, 1000000};
        for (int v : ex) put(s, v);
        std::string map;
        std::swap(map, data);
        const unsigned n = records;
        record(17, {8});                        // SETMAPMODE anisotropic
        record(10, {0, 0});
        record(9, {at(w), at(h)});
        record(12, {0, 0});
        record(11, {at(w / 10), at(h / 10)});
        record(18, {1});
        record(58, {4});   // SETMITERLIMIT
        s += data + map;
        const int total = (int)s.size(), count = (int)(n + 7 + 1), handles = 2;
        memcpy(&s[48], &total, 4);
        memcpy(&s[52], &count, 4);
        memcpy(&s[56], &handles, 2);
        return s;
    }
};

struct Flat {   // reads the output of rsvg-convert -f svg
    Emf *emf;
    Matrix base;
    struct State { Matrix m; bool hidden, clipped; double opacity; };
    std::vector<State> stack;
    std::map<std::string, std::pair<Outline, bool>> clips;
    std::string clipId, skipped;
    typedef std::map<std::string, std::string> Attrs;

    static Matrix matrix(const std::string &s)
    {
        Matrix m;
        if (!s.empty()) sscanf(s.c_str(), "matrix(%lf,%lf,%lf,%lf,%lf,%lf)", &m.a, &m.b, &m.c, &m.d, &m.e, &m.f);
        return m;
    }
    static Outline outline(const std::string &d, const Matrix &m)
    {
        Outline o;
        const char *p = d.c_str();
        for (;;) {
            while (isspace((unsigned char)*p)) p++;
            if (!*p) break;
            Piece q = {*p++, {}};
            const int n = q.op == 'C' ? 3 : q.op == 'Z' ? 0 : 1;
            if (!strchr("MLCZ", q.op)) break;
            for (int i = 0; i < n; i++) { char *e; double x = strtod(p, &e), y = strtod(e, &e); p = e; q.p[i] = {m.a * x + m.c * y + m.e, m.b * x + m.d * y + m.f}; }
            o.push_back(q);
        }
        while (!o.empty() && o.back().op == 'M') o.pop_back();
        return o;
    }
    static Outline dashed(const Outline &o, std::vector<double> dash, double offset)
    {
        Outline r;
        if (dash.size() % 2) dash.insert(dash.end(), dash.begin(), dash.end());
        double sum = 0;
        for (double d : dash) sum += d;
        if (sum < 1) return o;
        std::vector<std::vector<Pt>> lines;
        for (auto &q : o) {
            if (q.op == 'M') lines.push_back({q.p[0]});
            else if (lines.empty()) continue;
            else if (q.op == 'L') lines.back().push_back(q.p[0]);
            else if (q.op == 'C') {
                const Pt a = lines.back().back();
                for (int i = 1; i <= 24; i++) { double t = i / 24.0, u = 1 - t; auto f = [&](double p0, double p1, double p2, double p3) { return u * u * u * p0 + 3 * u * u * t * p1 + 3 * u * t * t * p2 + t * t * t * p3; }; lines.back().push_back({f(a.x, q.p[0].x, q.p[1].x, q.p[2].x), f(a.y, q.p[0].y, q.p[1].y, q.p[2].y)}); }
            }
            else lines.back().push_back(lines.back()[0]);
        }
        for (auto &l : lines) {
            size_t k = 0;
            double left = fmod(offset, sum);
            while (left >= dash[k]) { left -= dash[k]; k = (k + 1) % dash.size(); }
            left = dash[k] - left;
            if (k % 2 == 0) r.push_back({'M', {l[0]}});
            for (size_t i = 1; i < l.size(); i++) {
                const double len = hypot(l[i].x - l[i - 1].x, l[i].y - l[i - 1].y);
                double done = 0;
                while (len - done > left) {
                    done += left;
                    const Pt p = {l[i - 1].x + (l[i].x - l[i - 1].x) * done / len, l[i - 1].y + (l[i].y - l[i - 1].y) * done / len};
                    r.push_back({k % 2 ? 'M' : 'L', {p}});
                    k = (k + 1) % dash.size();
                    left = std::max(1e-3, dash[k]);
                }
                left -= len - done;
                if (k % 2 == 0) r.push_back({'L', {l[i]}});
            }
        }
        return r;
    }
    static int color(const std::string &s, double opacity)   // paper shows through: EMF has no transparency
    {
        double v[3] = {0, 0, 0};
        if (sscanf(s.c_str(), "rgb(%lf%%, %lf%%, %lf%%)", v, v + 1, v + 2) != 3) return -1;
        int c = 0;
        for (int i = 0; i < 3; i++) c |= (int)lround(255 * (1 - opacity * (1 - v[i] / 100))) << (8 * i);
        return c;
    }
    void start(const std::string &el, const Attrs &a)
    {
        auto get = [&](const char *n) { auto i = a.find(n); return i == a.end() ? std::string() : i->second; };
        State st = stack.empty() ? State{base, false, false, 1} : stack.back();
        st.clipped = false;
        if (el == "clipPath") clipId = get("id");
        if (el == "defs" || el == "mask" || el == "filter" || el == "symbol") st.hidden = true;
        if (el == "g" || el == "use") {
            st.m = st.m * matrix(get("transform"));
            if (!get("opacity").empty()) st.opacity *= atof(get("opacity").c_str());
            for (const char *n : {"mask", "filter"}) if (!get(n).empty()) skipped = n;
            const std::string c = get("clip-path");
            if (!c.empty() && !st.hidden) {
                pending.push_back({c.substr(5, c.size() - 6), st.m});
                st.clipped = true;
                emf->record(33);   // SAVEDC
                auto k = clips.find(pending.back().first);
                if (k != clips.end()) {
                    Outline o = k->second.first;
                    for (auto &q : o) for (Pt &p : q.p) p = {st.m.a * p.x + st.m.c * p.y + st.m.e, st.m.b * p.x + st.m.d * p.y + st.m.f};
                    emf->record(19, {k->second.second ? 1 : 2});
                    emf->path(o);
                    emf->record(67, {1});   // SELECTCLIPPATH, intersect
                }
            }
        }
        else if ((el == "image" || el == "use") && !st.hidden) skipped = "image";
        else if (el == "path" && !clipId.empty()) clips[clipId] = {outline(get("d"), matrix(get("transform"))), get("clip-rule") == "evenodd"};
        else if ((el == "path" || el == "rect") && !st.hidden) {
            const Matrix m = st.m * matrix(get("transform"));
            std::string d = get("d");
            if (el == "rect") { const std::string x = get("x"), y = get("y"), w = get("width"), h = get("height"); const double X = atof(x.c_str()), Y = atof(y.c_str()), W = atof(w.c_str()), H = atof(h.c_str()); char b[400]; snprintf(b, sizeof(b), "M %f %f L %f %f L %f %f L %f %f Z", X, Y, X + W, Y, X + W, Y + H, X, Y + H); d = b; }
            const Outline o = outline(d, m);
            auto alpha = [&](const char *n) { const std::string v = get(n); return st.opacity * (v.empty() ? 1 : atof(v.c_str())); };
            for (const char *n : {"fill", "stroke"}) if (!get(n).compare(0, 4, "url(")) skipped = "gradient or pattern";
            int c = color(get("fill"), alpha("fill-opacity"));
            if (c >= 0 && alpha("fill-opacity") > 0 && !o.empty()) emf->fill(o, c, get("fill-rule") == "evenodd");
            c = color(get("stroke"), alpha("stroke-opacity"));
            if (c >= 0 && alpha("stroke-opacity") > 0 && !o.empty()) {
                const double k = sqrt(fabs(m.a * m.d - m.b * m.c));
                const std::string cap = get("stroke-linecap"), join = get("stroke-linejoin"), dash = get("stroke-dasharray");
                std::vector<double> ds;
                for (const char *p = dash.c_str(); *p;) { char *e; double v = strtod(p, &e); if (e == p) { p++; continue; } ds.push_back(v * k); p = e; }
                emf->stroke(ds.empty() ? o : dashed(o, ds, atof(get("stroke-dashoffset").c_str()) * k), c, atof(get("stroke-width").c_str()) * k,
                            cap == "round" ? 0 : cap == "square" ? 0x100 : 0x200, join == "round" ? 0 : join == "bevel" ? 0x1000 : 0x2000);
            }
        }
        stack.push_back(st);
    }
    std::vector<std::pair<std::string, Matrix>> pending;
    void end(const std::string &el)
    {
        if (stack.back().clipped) emf->record(34, {-1});   // RESTOREDC
        stack.pop_back();
        if (el == "clipPath") clipId.clear();
    }
};

static bool toEmf(const std::string &flat, double wmm, double hmm, std::string &out, std::string &skipped, std::string &error)
{
    Page p;
    if (!readPage(flat, p)) { error = "rsvg-convert gave an unreadable drawing"; return false; }
    Emf emf(wmm, hmm);
    Flat f;
    f.emf = &emf;
    f.base.a = wmm * 100 / p.vw;
    f.base.d = hmm * 100 / p.vh;
    XML_Parser x = XML_ParserCreate(nullptr);
    XML_SetUserData(x, &f);
    XML_SetElementHandler(x, [](void *u, const char *n, const char **a) { Flat::Attrs m; for (; *a; a += 2) m[a[0]] = a[1]; ((Flat *)u)->start(n, m); },
                          [](void *u, const char *n) { ((Flat *)u)->end(n); });
    const bool ok = XML_Parse(x, flat.data(), (int)flat.size(), 1) != 0;
    if (!ok) error = XML_ErrorString(XML_GetErrorCode(x));
    XML_ParserFree(x);
    skipped = f.skipped;
    out = emf.finish();
    return ok;
}

// ---- output ----

static const struct { const char *name; double w, h; } papers[] = {{"A0", 841, 1189}, {"A1", 594, 841}, {"A2", 420, 594}, {"A3", 297, 420}, {"A4", 210, 297}, {"A5", 148, 210}, {"Letter", 215.9, 279.4}};

// One SVG per sheet of paper, with marks where neighbouring sheets overlap.
static std::vector<std::string> tiles(const std::string &s, const Page &p, double tw, double th, double overlap, int &nx, int &ny)
{
    auto count = [&](double size, double paper) { return size <= paper + 0.01 ? 1 : (int)ceil((size - overlap - 0.01) / (paper - overlap)); };
    if (count(p.w, th) * count(p.h, tw) < count(p.w, tw) * count(p.h, th)) std::swap(tw, th);
    nx = count(p.w, tw);
    ny = count(p.h, th);
    const double sx = tw - overlap, sy = th - overlap, x0 = (p.w - nx * sx - overlap) / 2, y0 = (p.h - ny * sy - overlap) / 2;   // millimetres on the drawing
    const double ux = p.vw / p.w, uy = p.vh / p.h;
    std::vector<std::string> out;
    for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) {
        std::string marks;
        if (nx * ny > 1) {
            marks = "<g transform=\"translate(" + num(p.vx, 5) + " " + num(p.vy, 5) + ") scale(" + num(ux, 6) + " " + num(uy, 6) + ")\" stroke=\"#d02080\" stroke-width=\"0.15\" fill=\"none\">";
            for (int b = 0; b <= ny; b++) for (int a = 0; a <= nx; a++) {
                const double x = x0 + a * sx + overlap / 2, y = y0 + b * sy + overlap / 2;
                marks += "<path d=\"M" + trimmed(x - 4) + " " + trimmed(y) + "h8M" + trimmed(x) + " " + trimmed(y - 4) + "v8\"/>";
            }
            marks += "<text x=\"" + trimmed(x0 + i * sx + overlap / 2 + 6) + "\" y=\"" + trimmed(y0 + j * sy + overlap / 2 + 4) + "\" font-family=\"Arial, Helvetica, sans-serif\" font-size=\"3\" stroke=\"none\" fill=\"#d02080\">" +
                     std::string(1, (char)('A' + j % 26)) + str(i + 1) + " (" + str(j * nx + i + 1) + "/" + str(nx * ny) + ")</text></g>";
        }
        out.push_back(withPage(s, p, tw, th, p.vx + (x0 + i * sx) * ux, p.vy + (y0 + j * sy) * uy, tw * ux, th * uy, marks));
    }
    return out;
}

// Converts SVG text to the format that the name of path asks for. dir: where relative links in the SVG start.
int writeDrawing(Command &c, const std::string &svg, const std::string &dir, const std::string &path)
{
    Page p;
    if (!readPage(svg, p)) return c.fail("the SVG does not give its size", FAILURE);
    Temp temp;
    std::vector<std::string> args{"rsvg-convert", "--keep-aspect-ratio"}, files;
    const bool pdf = endsWith(path, ".pdf"), png = endsWith(path, ".png"), emf = endsWith(path, ".emf");
    int nx = 1, ny = 1;
    if (c.has("tile")) {
        const std::string name = c.get("tile");
        double tw = 0, th = 0;
        for (auto &q : papers) if (!strcasecmp(q.name, name.c_str())) { tw = q.w; th = q.h; }
        if (!tw && (sscanf(name.c_str(), "%lfx%lf", &tw, &th) != 2 || tw < 50 || th < 50)) return c.fail("--tile is A0 to A5, Letter or WxH in mm", USAGE_ERROR);
        if (!pdf) return c.fail("--tile makes the pages of a .pdf", USAGE_ERROR);
        const double overlap = c.number("overlap", 20);
        if (overlap < 0 || overlap > std::min(tw, th) / 2) return c.fail("--overlap is in mm, at most half of the paper", USAGE_ERROR);
        if ((p.w / (tw - overlap) + 1) * (p.h / (th - overlap) + 1) > 1000) return c.fail("that would be more than 1000 sheets of paper", USAGE_ERROR);
        files = tiles(svg, p, tw, th, overlap, nx, ny);
    }
    else files = {withPage(svg, p, p.w, p.h, p.vx, p.vy, p.vw, p.vh, "")};
    const double dpi = c.number("dpi", 200);
    if (png) {
        if (dpi < 10 || p.w / 25.4 * dpi > 30000 || p.h / 25.4 * dpi > 30000) return c.fail("--dpi is at least 10, and the picture at most 30000 pixels wide or high", USAGE_ERROR);
        for (const char *a : {"-d", "-p"}) { args.push_back(a); args.push_back(num(dpi, 2)); }
        args.insert(args.end(), {"-b", "white"});
    }
    else if (c.has("dpi")) return c.fail("--dpi is for .png", USAGE_ERROR);
    args.insert(args.end(), {"-f", pdf ? "pdf" : png ? "png" : emf ? "svg" : "eps"});
    const std::string made = temp.write("/tmp", "", ".out");
    args.insert(args.end(), {"-o", made});
    for (auto &f : files) {
        args.push_back(temp.write(dir.empty() ? "." : dir, f, ".svg"));
        if (args.back().empty()) return c.fail("cannot write temporary files", FAILURE);
    }
    std::string errors;
    const int code = run(args, errors);
    if (code < 0) return c.fail("PDF, PNG, EPS and EMF need the program rsvg-convert. Install librsvg (Debian, Ubuntu: librsvg2-bin; Fedora: librsvg2-tools), or export .svg", FAILURE);
    if (code) return c.fail("rsvg-convert: " + errors, FAILURE);
    std::string data;
    char buf[65536];
    size_t n;
    FILE *f = fopen(made.c_str(), "rb");
    while (f && (n = fread(buf, 1, sizeof(buf), f)) > 0) data.append(buf, n);
    if (f) fclose(f);
    if (data.empty()) return c.fail("rsvg-convert made an empty file" + (errors.empty() ? "" : ": " + errors), FAILURE);
    if (emf) {
        std::string out, skipped, error;
        if (!toEmf(data, p.w, p.h, out, skipped, error)) return c.fail(error, FAILURE);
        // rsvg-convert also writes masks of its own, which change nothing.
        const bool harmless = (skipped == "mask" || skipped == "filter") && svg.find("<mask") == std::string::npos && svg.find("<filter") == std::string::npos;
        if (!skipped.empty() && !harmless) c.out.diags.push_back({"warning", "", "EMF cannot hold everything in this drawing; left out or simplified: " + skipped, 0, 0});
        data.swap(out);
    }
    f = fopen(path.c_str(), "wb");
    bool ok = f && fwrite(data.data(), 1, data.size(), f) == data.size();
    if (f && fclose(f)) ok = false;
    if (!ok) return c.fail("cannot write " + path, FAILURE);
    c.out.summary.push_back({"size_mm", quoted(trimmed(p.w) + "x" + trimmed(p.h))});
    if (png) c.out.summary.push_back({"pixels", quoted(str(lround(p.w / 25.4 * dpi)) + "x" + str(lround(p.h / 25.4 * dpi)))});
    if (c.has("tile")) { c.out.summary.push_back({"sheets", str(nx * ny)}); c.out.summary.push_back({"sheets_across", str(nx)}); c.out.summary.push_back({"sheets_down", str(ny)}); }
    return OK;
}

bool readDrawing(const std::string &path, std::string &svg)   // .svg or .svgz
{
    void *g = gzopen(path.c_str(), "rb");
    if (!g) return false;
    char buf[65536];
    int n;
    while ((n = gzread(g, buf, sizeof(buf))) > 0) svg.append(buf, n);
    gzclose(g);
    return n == 0;
}

int cmdRender(Command &c)
{
    const std::string in = c.arg(0);
    if (!exists(in)) return c.fail("no such file: " + in, NOT_FOUND);
    const size_t slash = in.rfind('/');
    const std::string dir = slash == std::string::npos ? "." : in.substr(0, slash + 1);
    std::string svg;
    const bool isSvg = endsWith(in, ".svg") || endsWith(in, ".svgz");
    if (isSvg && !readDrawing(in, svg)) return c.fail("cannot read " + in, FAILURE);

    if (c.name == "render") {
        const std::string out = c.arg(1);
        if (!isSvg) return c.fail("render reads .svg and .svgz files", USAGE_ERROR);
        if (!isDrawing(out)) return c.fail("the output name must end in .pdf, .png, .eps or .emf", USAGE_ERROR);
        if (exists(out) && !c.has("force")) return c.fail(out + " exists; add --force to replace it", FAILURE);
        c.out.summary.push_back({"file", quoted(out)});
        return writeDrawing(c, svg, dir, out);
    }
    // print
    if (!isSvg && !endsWith(in, ".pdf")) return c.fail("print takes .svg, .svgz and .pdf files", USAGE_ERROR);
    if (!isSvg && c.has("tile")) return c.fail("--tile needs the .svg", USAGE_ERROR);
    const int copies = (int)c.number("copies", 1);
    if (copies < 1 || copies > 100) return c.fail("--copies is 1 to 100", USAGE_ERROR);
    Temp temp;
    std::string pdf = in;
    if (isSvg) {
        pdf = temp.write("/tmp", "", ".pdf");
        int code = writeDrawing(c, svg, dir, pdf);
        if (code) return code;
    }
    std::vector<std::string> args{"lp", "-s", "-n", str(copies), "-o", "print-scaling=none", "-t", "speleokit"};   // never scaled: the map would lose its scale
    if (c.has("printer")) { args.push_back("-d"); args.push_back(c.get("printer")); }
    args.push_back("--");
    args.push_back(pdf);
    std::string errors;
    const int code = run(args, errors);
    if (code < 0) return c.fail("printing needs the CUPS program lp (Arch: cups; Debian: cups-client). Or make a .pdf with render and print that at 100 %", FAILURE);
    if (code) return c.fail("lp: " + errors, FAILURE);
    c.out.summary.push_back({"printed", quoted(in)});
    return OK;
}
