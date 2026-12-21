// export, report, segments and import commands.
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include "output.h"
#include "review.h"

int kmlFile(Command &c, std::string &kml);   // kml.cpp

static bool exists(const std::string &p) { struct stat st; return !stat(p.c_str(), &st); }
static bool isDir(const std::string &p) { struct stat st; return !stat(p.c_str(), &st) && S_ISDIR(st.st_mode); }
static std::string absolute(const std::string &p)
{
    if (!p.empty() && p[0] == '/') return p;
    char buf[4096];
    return getcwd(buf, sizeof(buf)) ? std::string(buf) + "/" + p : p;
}
static std::string parentDir(const std::string &p) { size_t i = p.rfind('/'); return i == std::string::npos ? "." : i ? p.substr(0, i) : "/"; }
static bool endsWith(const std::string &s, const char *suffix)
{
    size_t n = strlen(suffix);
    return s.size() >= n && !strcasecmp(s.c_str() + s.size() - n, suffix);
}

static void collectMessages(Command &c)
{
    for (auto &m : review::messages()) {
        std::string s = m.text;
        for (size_t i; (i = s.find("\r\n")) != std::string::npos;) s.replace(i, 2, "\n");
        if (s.find('/') != std::string::npos) for (char &ch : s) if (ch == '\\') ch = '/';   // paths
        c.out.diags.push_back({m.error ? "error" : "info", "", s, 0, 0});
    }
    review::messages().clear();
}

// Walls keeps the colors and line styles chosen in its Map/Segments pages in <project dir>/<project>/<branch>.NTA.
static std::string savedStyles(const Project &prj, const Node &branch)
{
    std::string stem = prj.file;
    if (endsWith(stem, ".wpj")) stem.resize(stem.size() - 4);
    for (const char *ext : {".NTA", ".nta"}) {
        std::string p = stem + "/" + branch.baseName() + ext;
        if (exists(p)) return p;
    }
    return "";
}

static bool parseColor(const std::string &s, unsigned &rgb)   // RRGGBB to COLORREF
{
    const char *p = s.c_str();
    if (*p == '#') p++;
    if (strlen(p) != 6 || strspn(p, "0123456789abcdefABCDEF") != 6) return false;
    unsigned v = strtoul(p, nullptr, 16);
    rgb = ((v & 0xFF) << 16) | (v & 0xFF00) | (v >> 16);
    return true;
}

static std::vector<std::string> split(const std::string &s, char sep)
{
    std::vector<std::string> out;
    for (size_t i = 0; i <= s.size();) {
        size_t j = s.find(sep, i);
        if (j == std::string::npos) j = s.size();
        if (j > i) out.push_back(s.substr(i, j - i));
        i = j + 1;
    }
    return out;
}

struct Bit { const char *name; unsigned value; };
// "a,b,c" replaces dflt; "+a,-b" changes it.
static bool bits(const std::string &list, const Bit *names, unsigned &value, std::string &bad)
{
    bool first = true;
    for (std::string w : split(list, ',')) {
        char op = w[0] == '+' || w[0] == '-' ? w[0] : 0;
        if (op) w.erase(0, 1);
        if (first && !op) value = 0;
        first = false;
        const Bit *b = names;
        while (b->name && w != b->name) b++;
        if (!b->name) {
            bad = "unknown item " + w + "; choose from:";
            for (b = names; b->name; b++) bad += std::string(" ") + b->name;
            return false;
        }
        value = op == '-' ? value & ~b->value : value | b->value;
    }
    return true;
}

// Compiles with the index and runs fn on the opened work files.
static int withReview(Command &c, const std::function<int(const Result &)> &fn)
{
    CompileOptions co;
    co.index = true;
    int code = c.loadProjectArg();
    if (code) return code;
    if (c.has("style")) {
        co.styleFile = c.get("style");
        if (!exists(co.styleFile)) return c.fail("no such file: " + co.styleFile, USAGE_ERROR);
    }
    else if (!c.has("no-style")) co.styleFile = savedStyles(c.prj, *c.branch);

    std::vector<std::pair<std::string, unsigned>> colors;
    for (auto &kv : split(c.get("color"), ',')) {
        size_t eq = kv.rfind('=');
        unsigned rgb;
        if (eq == std::string::npos || !parseColor(kv.substr(eq + 1), rgb)) return c.fail("--color takes NAME=RRGGBB, not " + kv, USAGE_ERROR);
        colors.push_back({kv.substr(0, eq), rgb});
    }
    static const char *const gradientNames[] = {"depth", "date", "error"};
    int by = 0;
    for (int i = 0; i < 3; i++) if (c.get("gradient") == gradientNames[i]) by = i + 1;
    if (c.has("gradient") && !by) return c.fail("--gradient is depth, date or error", USAGE_ERROR);
    Result r;
    int result = OK;
    std::string failure;
    co.review = [&](const std::string &stem, Result &res) {
        std::string error;
        if (!review::open(stem, c.prj, *c.branch, (int)c.number("component", 1), res, error)) { failure = error; result = NOT_FOUND; }
        else {
            for (auto &k : colors) { bool ok; review::setColor(ansi(k.first, ok), k.second); }
            if (by) {
                review::GradientRange g;
                if (!review::setGradient(by, g)) c.out.diags.push_back({"warning", "", "No shot has a date, so all have the same color", 0, 0});
                c.out.summary.push_back({"gradient", quoted(gradientNames[by - 1])});
                c.out.summary.push_back({"gradient_from", by == 2 ? quoted(g.from) : g.from});
                c.out.summary.push_back({"gradient_from_color", quoted(g.fromColor)});
                c.out.summary.push_back({"gradient_to", by == 2 ? quoted(g.to) : g.to});
                c.out.summary.push_back({"gradient_to_color", quoted(g.toColor)});
            }
            bool ok = true;
            std::string seg = ansi(c.get("segment"), ok);
            if (!seg.empty() && !review::selectSegment(seg)) { failure = "no segment " + c.get("segment") + " (see: segments)"; result = NOT_FOUND; }
            else result = fn(res);
        }
        collectMessages(c);
        review::close();
    };
    code = c.compile(co, r);
    if (code) return code;
    if (!failure.empty()) return c.fail(failure, result);
    return result;
}

static int writeFile(Command &c, const std::string &path, const std::string &data)
{
    FILE *f = fopen(path.c_str(), "wb");
    bool ok = f && fwrite(data.data(), 1, data.size(), f) == data.size();
    if (f && fclose(f)) ok = false;
    return ok ? OK : c.fail("cannot write " + path, FAILURE);
}

static int outputPath(Command &c, const std::string &path)   // refuses to overwrite without --force
{
    if (!isDir(parentDir(path))) return c.fail("no such directory: " + parentDir(path), USAGE_ERROR);
    if (isDir(path)) return c.fail(path + " is a directory", USAGE_ERROR);
    if (exists(path) && !c.has("force")) return c.fail(path + " exists; add --force to replace it", FAILURE);
    return OK;
}

static int exportSvg(Command &c, const std::string &path)
{
    static const Bit layers[] = {{"grid", 1}, {"vectors", 2}, {"flags", 4}, {"labels", 8}, {"notes", 16}, {"walls", 1 << 5},
                                 {"detail", 1 << 6}, {"legend", 1 << 7}, {"prefixes", 1 << 15}, {"lruds", 1 << 30}, {0, 0}};
    review::SvgOptions o;
    std::string bad;
    o.out = path;
    if (!endsWith(path, ".svg") && !endsWith(path, ".svgz")) return c.fail("the output name must end in .svg or .svgz", USAGE_ERROR);
    o.flags = 1 + 2 + 4 + 8 + 16;
    if (c.has("merge")) {
        o.merge = absolute(c.get("merge"));
        if (!exists(o.merge)) return c.fail("no such file: " + o.merge, USAGE_ERROR);
        o.flags |= (1 << 5) | (1 << 6) | (1 << 7);
    }
    if (c.has("merge2")) {
        o.merge2 = absolute(c.get("merge2"));
        if (o.merge.empty() || !exists(o.merge2)) return c.fail("--merge2 needs --merge and an existing file", USAGE_ERROR);
        o.flags |= ((1 << 5) | (1 << 6) | (1 << 7)) << 16;
    }
    if (c.has("layers") && !bits(c.get("layers"), layers, o.flags, bad)) return c.fail(bad, USAGE_ERROR);
    o.lruds = o.flags & 1 << 30;
    o.flags &= ~(1u << 30);
    if (c.has("adjustable")) {
        if ((o.flags & 10) != 10) return c.fail("--adjustable needs the vectors and labels layers", USAGE_ERROR);
        o.flags |= 1 << 12;
    }
    if ((o.flags & ((1 << 5) | (1 << 6) | (1 << 7))) && o.merge.empty()) return c.fail("the walls, detail and legend layers come from --merge FILE", USAGE_ERROR);
    if (!o.merge.empty()) {
        char a[4096], b[4096];
        if (realpath(o.merge.c_str(), a) && realpath(path.c_str(), b) && !strcmp(a, b)) return c.fail("the output cannot replace the file being merged", USAGE_ERROR);
    }
    o.view = c.number("view", -1);
    if (c.has("view") && (o.view < 0 || o.view >= 360)) return c.fail("--view is a direction from 0 to 359", USAGE_ERROR);
    o.profile = c.has("profile");
    o.width = c.number("width", 0);
    if (c.has("width") && o.width <= 0) return c.fail("--width is a positive number of metres", USAGE_ERROR);
    if (c.has("page") && (sscanf(c.get("page").c_str(), "%lfx%lf", &o.frameW, &o.frameH) != 2 || o.frameW < 0.5 || o.frameH < 0.5))
        return c.fail("--page is WIDTHxHEIGHT in inches, for example 9.5x7.5", USAGE_ERROR);
    if (c.has("center")) {
        if (sscanf(c.get("center").c_str(), "%lf,%lf", &o.centerE, &o.centerN) != 2) return c.fail(o.profile ? "--center is ACROSS,UP in metres, as center_across and center_up of an earlier export" : "--center is EAST,NORTH in metres", USAGE_ERROR);
        o.haveCenter = true;
    }
    o.grid = c.number("grid", 100);
    if (o.grid <= 0) return c.fail("--grid is a positive interval", USAGE_ERROR);
    o.gridSub = (int)c.number("grid-sub", 1);
    if (o.gridSub < 1) return c.fail("--grid-sub is at least 1", USAGE_ERROR);
    bool ok = true;
    o.title = ansi(c.get("title"), ok);
    o.labelPt = c.number("label-size", 6);
    o.notePt = c.number("note-size", o.labelPt);
    o.titlePt = c.number("title-size", o.labelPt);
    o.decimals = (int)c.number("decimals", 3);
    o.overwrite = c.has("force");

    review::SvgResult r;
    int code = withReview(c, [&](const Result &) { return review::exportSvg(o, r) ? OK : FAILURE; });
    if (code == OK) {
        c.out.summary.push_back({"view", num(r.view)});
        c.out.summary.push_back({"frame_width_m", num(r.width)});
        c.out.summary.push_back({"frame_height_m", num(r.height)});
        c.out.summary.push_back({o.profile ? "center_across" : "center_east", num(r.centerE)});
        c.out.summary.push_back({o.profile ? "center_up" : "center_north", num(r.centerN)});
        if (r.maxShift >= 0) {
            c.out.summary.push_back({"max_shift_m", num(r.maxShift)});
            c.out.summary.push_back({"max_shift_at", quoted(r.shiftAt)});
        }
    }
    return code;
}

int cmdExport(Command &c)
{
    if (c.name == "segments") {
        Table t{"segments", {"path", "title", "#vectors", "#length_m", "#horizontal_m", "#vertical_m", "high_station", "#high_up",
                             "low_station", "#low_up", "#notes", "#flags"}, {}};
        int code = withReview(c, [&](const Result &) {
            for (auto &s : review::segments())
                t.rows.push_back({s.path, std::string(c.json || c.csv ? 0 : s.depth * 2, ' ') + s.title, str(s.vectors), num(s.length),
                                  num(s.horizontal), num(s.vertical), s.highStation, s.vectors ? num(s.high) : "", s.lowStation,
                                  s.vectors ? num(s.low) : "", str(s.notes), str(s.flags)});
            return OK;
        });
        if (code == OK) c.out.tables.push_back(std::move(t));
        return code;
    }

    const std::string kind = c.arg(1);
    if (c.name == "report") {
        static const std::map<std::string, unsigned> kinds = {{"vectors", 1}, {"stations", 0}, {"notes", 2}, {"flags", 4}, {"locations", 8}};
        auto k = kinds.find(kind);
        if (k == kinds.end()) return c.fail("report is one of vectors, stations, notes, flags, locations", USAGE_ERROR);
        unsigned flags = k->second | (kind == "locations" ? 4 : 0) | (c.has("latlon") ? 32 : 0);
        std::string path = c.arg(2), text_;
        int code = path.empty() ? OK : outputPath(c, path);
        if (code) return code;
        code = withReview(c, [&](const Result &r) {
            if (c.has("latlon") && r.datum.empty()) return c.fail("--latlon needs a branch with grid-relative coordinates", USAGE_ERROR);
            text_ = review::vectorList(flags, (unsigned)c.number("decimals", 2));
            return OK;
        });
        if (code) return code;
        if (!path.empty()) {
            c.out.summary.push_back({"file", quoted(path)});
            return writeFile(c, path, text_);
        }
        if (c.json) c.out.summary.push_back({"report", quoted(text_)});
        else { fputs(text(text_).c_str(), stdout); printDiags(c.out.diags, stderr); c.printed = true; }
        return OK;
    }

    if (c.args.size() < 3) return c.fail("usage: speleokit export <project.wpj> svg|pdf|png|emf|eps|kml|shp|wrl|sef <output>", USAGE_ERROR);
    const std::string path = absolute(c.arg(2));
    int code;
    for (const char *o : {"at", "decl", "lang"}) if (c.has(o) && kind != "kml") return c.fail(std::string("--") + o + " is for kml", USAGE_ERROR);
    if (kind == "shp") {
        // Walls writes <base>_v, _s, _n, _f, _w, _p ... with .shp, .shx, .dbf and .prj
        static const Bit types[] = {{"vectors", 1}, {"stations", 2}, {"notes", 4}, {"flags", 8}, {"walls", 128}, {"lruds", 512}, {0, 0}};
        unsigned flags = 1 + 2 + 4 + 8;
        std::string bad, dir = parentDir(path), base = path.substr(path.rfind('/') + 1);
        if (endsWith(base, ".shp")) base.resize(base.size() - 4);
        if (c.has("types") && !bits(c.get("types"), types, flags, bad)) return c.fail(bad, USAGE_ERROR);
        if (!isDir(dir)) return c.fail("no such directory: " + dir, USAGE_ERROR);
        std::vector<std::string> made;
        auto scan = [&](bool before) -> std::string {
            for (const char *s : {"_v", "_s", "_n", "_f", "_w", "_p", "_l"})
                for (const char *x : {".shp", ".shx", ".dbf", ".prj"}) {
                    std::string p = dir + "/" + base + s + x;
                    if (exists(p)) { if (before) return p; made.push_back(p); }
                }
            return "";
        };
        std::string old = scan(true);
        if (!old.empty() && !c.has("force")) return c.fail(old + " exists; add --force to replace the shapefile set", FAILURE);
        if (!c.has("flat")) flags |= 256;
        if (!c.has("latlon")) flags |= 1024;
        code = withReview(c, [&](const Result &r) {
            if (r.datum.empty())
                return c.fail("shapefiles need real coordinates: give the branch a geographic reference and grid-relative north (see: set)", FAILURE);
            return review::exportShp(dir, base, flags) ? OK : FAILURE;
        });
        if (code == OK) {
            scan(false);
            Table t{"files", {"file"}, {}};
            for (auto &p : made) t.rows.push_back({p});
            c.out.tables.push_back(std::move(t));
        }
        return code;
    }
    const bool drawing = kind == "pdf" || kind == "png" || kind == "emf" || kind == "eps";
    if (!drawing && kind != "svg" && kind != "kml" && kind != "wrl" && kind != "sef") return c.fail("export formats are svg, pdf, png, emf, eps, kml, shp, wrl and sef", USAGE_ERROR);
    if ((drawing || kind == "kml") && !endsWith(path, ("." + kind).c_str())) return c.fail("the output name must end in ." + kind, USAGE_ERROR);
    for (const char *o : {"dpi", "tile", "overlap"}) if (c.has(o) && !drawing) return c.fail(std::string("--") + o + " does not apply to " + kind, USAGE_ERROR);
    if ((code = outputPath(c, path))) return code;
    const bool existed = exists(path);
    if (kind == "svg") code = exportSvg(c, path);
    else if (kind == "kml") {
        std::string data;
        code = kmlFile(c, data);
        if (code == OK) code = writeFile(c, path, data);
    }
    else if (drawing) {
        char dir[] = "/tmp/speleokit-XXXXXX";
        if (!mkdtemp(dir)) return c.fail("cannot create a temporary directory", FAILURE);
        const std::string svg = std::string(dir) + "/map.svg";
        std::string data;
        code = exportSvg(c, svg);
        if (code == OK && !readDrawing(svg, data)) code = c.fail("cannot read the SVG", FAILURE);
        unlink(svg.c_str());
        rmdir(dir);
        if (code == OK) code = writeDrawing(c, data, "", path);
    }
    else if (kind == "wrl") {
        static const Bit parts[] = {{"colors", 1}, {"grid", 2}, {"elevgrid", 4}, {"lrud", 8}, {"lrudpoints", 16}, {0, 0}};
        unsigned flags = 1 + 2 + 4;
        std::string bad;
        if (c.has("layers") && !bits(c.get("layers"), parts, flags, bad)) return c.fail(bad, USAGE_ERROR);
        int cells = (int)c.number("grid-cells", 20);
        double scale = c.number("vertical-scale", 1);
        if (cells < 1 || cells > 500 || scale <= 0) return c.fail("--grid-cells is 1 to 500, --vertical-scale positive", USAGE_ERROR);
        bool ok;
        std::string title = ansi(c.get("title"), ok);
        code = withReview(c, [&](const Result &) {
            return review::exportWrl(path, title.empty() ? c.branch->title : title, flags, (unsigned)cells, scale) ? OK : FAILURE;
        });
    }
    else {
        if ((code = c.loadProjectArg())) return code;
        unsigned flags = 0;
        if (c.has("keep-prefixes")) flags |= 2;
        if (c.has("all-sef")) flags |= 4;
        if (c.has("vertical-distance")) flags |= 4 | 8;
        review::SefResult r;
        bool ok = review::exportSef(c.prj, *c.branch, path, flags, r);
        collectMessages(c);
        if (ok) {
            c.out.summary.push_back({"files", str(r.files)});
            c.out.summary.push_back({"vectors", str(r.vectors)});
            c.out.summary.push_back({"fixed_points", str(r.fixed)});
        }
        code = ok ? OK : SURVEY_ERRORS;
    }
    if (code == OK) c.out.summary.insert(c.out.summary.begin(), {"file", quoted(path)});
    else if (!existed) unlink(path.c_str());   // an incomplete file
    return code;
}

int cmdImport(Command &c)
{
    const std::string in = absolute(c.arg(0)), out = absolute(c.arg(1));
    bool sef = endsWith(in, ".sef"), css = endsWith(in, ".mak") || endsWith(in, ".dat");
    struct stat st;
    const bool gps = endsWith(in, ".gpx") || (!stat(in.c_str(), &st) && S_ISCHR(st.st_mode));
    if (!sef && !css && !gps) return c.fail("import reads .sef, Compass .mak or .dat, and .gpx files, or a Garmin GPS at a serial device such as /dev/ttyUSB0", USAGE_ERROR);
    if (!exists(in)) return c.fail("no such file: " + in, USAGE_ERROR);
    for (const char *o : {"gps", "near", "track-break", "gps-csv"}) if (c.has(o) && !gps) return c.fail(std::string("--") + o + " is for GPS data", USAGE_ERROR);
    if (!endsWith(out, ".wpj")) return c.fail("the output must be a .wpj name", USAGE_ERROR);
    // The importers create many files next to the project and overwrite what is there: insist on an empty directory.
    const std::string dir = parentDir(out);
    if (!exists(dir)) {
        if (mkdir(dir.c_str(), 0777)) return c.fail("cannot create the directory " + dir, FAILURE);
    }
    else {
        DIR *d = opendir(dir.c_str());
        int n = 0;
        while (d && readdir(d)) n++;
        if (d) closedir(d);
        if (!d || n > 2) return c.fail(dir + " is not empty; import into a new directory", FAILURE);
    }
    if (gps) {
        const int code = importGps(c, in, out);
        if (code == OK) c.out.summary.insert(c.out.summary.begin(), {"file", quoted(out)});
        return code;
    }
    unsigned flags = 0;
    if (c.has("keep-colons")) flags |= 1;
    if (c.has("combine")) flags |= 2;
    if (c.has("attach-source")) flags |= 16;
    bool ok = sef ? review::importSef(in, out, flags) : review::importCompass(in, out, flags);
    collectMessages(c);
    if (!ok) return FAILURE;
    c.out.summary.push_back({"file", quoted(out)});
    return OK;
}
