// The framed and the plain template sheet. Framed: title on top; legend, title block and archive number always in the same places at the side; plan
// with north and scale in its upper right corner, cross sections and long section beside them. Plain: the same content without frames. Black and white.
// A template file (style.cpp) can change the looks of either.
#include <algorithm>
#include <math.h>
#include <set>
#include <string.h>
#include "sheet.h"

static const char INK[] = " fill=\"none\" stroke=\"#1a1a1a\" stroke-width=\"";

// ---- title block ----

static std::string fold(const std::string &s)   // a key: lower case, no Turkish letters, no spaces
{
    static const char *const from[] = {"ı", "İ", "ş", "Ş", "ğ", "Ğ", "ü", "Ü", "ö", "Ö", "ç", "Ç"}, *const to[] = {"i", "i", "s", "s", "g", "g", "u", "u", "o", "o", "c", "c"};
    std::string t = s, o;
    for (int k = 0; k < 12; k++) for (size_t i = 0; (i = t.find(from[k], i)) != std::string::npos;) t.replace(i, strlen(from[k]), to[k]);
    for (unsigned char ch : t) if (isalnum(ch)) o += (char)tolower(ch);
    return o;
}
static std::string upper(const std::string &s)   // Turkish capitals
{
    static const char *const from[] = {"ı", "ş", "ğ", "ü", "ö", "ç", "â", "î", "û"}, *const to[] = {"I", "Ş", "Ğ", "Ü", "Ö", "Ç", "Â", "Î", "Û"};
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == 'i') { o += "İ"; continue; }
        bool found = false;
        for (int k = 0; k < 9 && !found; k++) if (!s.compare(i, strlen(from[k]), from[k])) { o += to[k]; i += strlen(from[k]) - 1; found = true; }
        if (!found) o += (char)((unsigned char)s[i] < 128 ? toupper(s[i]) : s[i]);
    }
    return o;
}

static const struct { const char *key, *also; } antetNames[] = {{"ad", "adi magara magaraadi baslik name"}, {"il", "ili province"}, {"ilce", "ilcesi district"}, {"koy", "koyu mahalle mevki village"}, {"pafta", "paftano paftavekadastrono mapsheet"},
    {"tarih", "olcumtarihi date surveydate"}, {"olcenler", "olcumyapanlar ekip surveyors team"}, {"cizenler", "cizen cizim drawnby"}, {"x", ""}, {"y", ""}, {"z", "rakim elevation"}, {"datum", ""}, {"arsiv", "arsivno archive"}, {"bcra", "grade"},
    {"giris", "girisistasyonu entrance"}, {"anakolsonu", "mainend"}, {"kuzey", "north"}, {"uzunluk", "toplamuzunluk length"}, {"logo", ""}, {"filigran", "watermark"}};
std::string antetKey(const std::string &name)
{
    const std::string k = fold(name);
    for (auto &d : antetNames) if (!k.empty() && (k == d.key || (" " + std::string(d.also) + " ").find(" " + k + " ") != std::string::npos)) return d.key;
    return "";
}
std::string antetKeys() { std::string s; for (auto &d : antetNames) s += std::string(" ") + d.key; return s; }

int readAntet(Command &c, Antet &a)
{
    std::map<std::string, const Setting *> from;
    for (auto *s : settingsFor(c, "sheet")) {   // the files and options below go before these
        std::string v = s->value, data;
        if (s->name == "logo" && !v.empty()) { if (v[0] != '/') v = c.prj.dir + v; if (!slurp(v, data)) return c.fail(c.settings.path + " line " + str(s->line) + ": cannot read " + v, FAILURE); }
        a.v[s->name] = v;
        from[s->name] = s;
    }
    const std::string files = c.get("antet");   // for example what stays the same for a group, then what belongs to the cave
    for (size_t f = 0; c.has("antet") && f <= files.size();) {
        const size_t comma = std::min(files.size(), files.find(',', f));
        const std::string path = files.substr(f, comma - f);
        f = comma + 1;
        std::string all;
        if (!slurp(path, all)) return c.fail("cannot read " + path, FAILURE);
        if (!all.compare(0, 3, "\xEF\xBB\xBF")) all.erase(0, 3);
        long n = 0;
        for (size_t i = 0; i < all.size();) {
            size_t e = std::min(all.size(), all.find('\n', i));
            std::string line = all.substr(i, e - i);
            i = e + 1;
            n++;
            auto trim = [](std::string s) { const size_t x = s.find_first_not_of(" \t\r"), y = s.find_last_not_of(" \t\r"); return x == std::string::npos ? std::string() : s.substr(x, y - x + 1); };
            for (size_t h = 0; (h = line.find('#', h)) != std::string::npos; h++) if (h && isspace((unsigned char)line[h - 1])) { line.resize(h); break; }   // a comment
            line = trim(line);
            if (line.empty() || line[0] == '#') continue;
            const size_t eq = line.find_first_of("=:");
            if (eq == std::string::npos) return c.fail(path + " line " + str(n) + ": expected KEY = VALUE", USAGE_ERROR);
            const std::string key = antetKey(line.substr(0, eq));
            if (key.empty()) return c.fail(path + " line " + str(n) + ": unknown key; choose from" + antetKeys(), USAGE_ERROR);
            a.v[key] = text(trim(line.substr(eq + 1)));
            from.erase(key);
            if (key == "logo" && !a.v[key].empty()) {
                std::string &logo = a.v[key], data;
                const size_t slash = path.rfind('/');
                if (logo[0] != '/' && slash != std::string::npos) logo = path.substr(0, slash + 1) + logo;
                if (!slurp(logo, data)) return c.fail(path + " line " + str(n) + ": cannot read " + logo, FAILURE);
            }
        }
    }
    const std::string north = fold(a.get("kuzey"));
    if (north == "magnetic") a.v["kuzey"] = "manyetik";
    else if (north == "true" || north == "geographic") a.v["kuzey"] = "cografi";
    else if (!north.empty() && north != "manyetik" && north != "cografi" && north != "grid") return c.fail("north (kuzey) is magnetic, true or grid", USAGE_ERROR);
    for (auto &o : {std::make_pair("title", "ad"), std::make_pair("date", "tarih"), std::make_pair("team", "olcenler"), std::make_pair("zero", "giris")}) if (c.has(o.first)) { a.v[o.second] = c.get(o.first); from.erase(o.second); }
    for (auto &f : from) usedSetting(c, *f.second);
    return OK;
}

// ---- drawing ----

namespace {
struct Sheet {
    Command &c;
    const Result &r;
    std::vector<View> &views;
    const Antet &a;
    const Style &style;
    Svg o;
    double u = 1, scale = 0, pw = 0, ph = 0, k = 0;   // u: size of lettering; k: mm for a metre
    CrossCuts cuts;
    const bool bare;                  // the plain sheet: no frames
    double edge = 10, head = 7;       // margin of the page; height of the heading over a drawing (times u)
    double offX = 0, offY = 0;        // of the first drawing, from the middle of its panel
    SheetPlan *plan_ = nullptr;       // set if this is one sheet of several
    bool overview = false;            // the passage is too narrow on this paper for signs
    double wall = 0, low = 0;         // width of the walls in mm; how far the column reaches down if something lies below it, else 0
    std::map<std::string, long> dropped;   // what the overview leaves out
    long homeless = 0, crowded = 0, dry = 0;   // signs without room; texts that still touch something
    std::set<std::string> used;       // what the legend has to explain
    Symbols signs;
    int fault = 0;
    long zero = 0;
    double zeroUp = 0;
    bool entrance = false;            // the zero station is known to be the entrance
    std::map<long, double> up;

    Sheet(Command &c, const Result &r, std::vector<View> &v, const Antet &a, const Style &style) : c(c), r(r), views(v), a(a), style(style), bare(c.get("format") == "plain"), signs(c.get("symbols")) { signs.standard(); o.rename = &style.rename; if (bare) { edge = 12; head = v.size() > 1 ? 6 : 0; } }

    double usualWall() const { return (bare ? 0.65 : 0.5) * sqrt(u) * style.wall; }
    std::string width(double w) const { return std::string(INK) + mm(w * std::max(1.0, sqrt(u))) + "\""; }
    // Text that has to fit: smaller if it is long.
    void fit(double x, double y, double size, double most, const std::string &t, const std::string &more = "")
    {
        const double w = textWidth(t, size) * (more.find("bold") != std::string::npos ? 1.08 : 1);
        o.write(x, y, w > most ? std::max(0.5 * size, size * most / w) : size, t, more);
    }
    static std::string signed_(double v) { const std::string s = num(v, 1); return s == "-0.0" || s == "0.0" ? "0" : v > 0 ? "+" + s : s; }
    std::string name(long id) const { return text(stationName(r, id)); }

    bool layout(double n);
    bool arrange(double n);
    void plan(View &v);
    void legend(double x, double y, double w, double h);
    void titleBlock(double x, double y, double w, double h);
    struct Facts { std::string x, y, z, datum, branch, length, low, high; } facts;
    void findFacts(const Component &cp);
    double column() const { return style.column * (bare ? pw > ph ? 88 * u : 84 * u : 100 * u); }
    double gutter() const { return bare ? 6 * u : 0; }
    bool shows(const char *what) const { return !style.hide.count(what); }
    std::string depthText(double v, bool section) const { return bare ? (signed_(v) == "0" ? "±0" : signed_(v)) + (section ? " m" : "") : signed_(v); }
    double depthSize(bool section) const { return (bare && section ? 3 : 2.1) * u; }
    void plainColumn(double x, double y, double w, double h);
    void watermark();
    Box corner() const;
    bool settle(double m);
    void setPage(double w, double h)
    {
        pw = w; ph = h;
        u = bare ? 0.9 * std::min(1.8, sqrt(std::min(w, h) / 210)) : std::min(1.7, std::max(0.7, sqrt(h / 297) * (h < 297 ? sqrt(h / 297) : 1)));
        u *= style.text;
    }
    void keyMap(double x, double y, double w, double h);
    double keyRoom() const { return plan_ && !plan_->key.empty() ? 34 * u : 0; }
    double columnNeeds() const { return ((ph > pw ? 38 + 74 : 31 + 60) + 11 + 23 + 10 * 7) * u + keyRoom(); }   // logo, text, scale and ten lines of legend
    void northAndScale();
    void depthBox(const Vec &m, const std::string &t, bool section);
    void ground(View &v, const std::function<Vec(const Vec &)> &on, const std::vector<Line> &outline, const std::vector<Line> &signsThere);
};
}

static const double SIGN = 3.6;                    // times u: a sign
static const double TITLE = 15, BLOCK = 56, STRIP = 8;   // times u

bool Sheet::layout(double n)
{
    const bool shrink = cuts.shrink;           // cross sections at a smaller scale only if they have no room anywhere
    cuts.shrink = false;
    bool ok = arrange(n);
    cuts.shrink = shrink;
    return ok || (shrink && !cuts.empty() && arrange(n));
}

bool Sheet::arrange(double n)
{
    const double m = 1000 / n, pad = std::max((bare ? 9 : 12) * u, cuts.empty() || cuts.oneRow ? 0 : cuts.markRoom(u)), W = pw - 2 * edge - column() - (bare ? 6 * u : 0), H = ph - 2 * edge - (bare ? 0 : TITLE * u);
    std::vector<double> w, h;
    for (auto &v : views) { w.push_back((v.hi.x - v.lo.x) * m + 2 * pad + (v.section && !bare ? 8 * u : 0)); h.push_back((v.hi.y - v.lo.y) * m + 2 * pad + head * u); }
    if (!bare) w[0] = std::max(w[0], 70 * u); if (!bare) h[0] = std::max(h[0], 36 * u);   // room for north and scale
    double ws = 0, hs = 0, wm = 0, hm = 0;
    for (size_t i = 0; i < w.size(); i++) { ws += w[i]; hs += h[i]; wm = std::max(wm, w[i]); hm = std::max(hm, h[i]); }
    const double left = edge + (style.left ? column() + gutter() : 0), top = edge + (bare ? 0 : TITLE * u);
    cuts.x = left; cuts.w = W;
    low = 0;
    if (wm <= W && hs <= H && cuts.pack(n, W, H - hs, u)) {   // plan, cross sections, long section, one below the other
        const double high = cuts.height, extra = (H - hs - high) / views.size();
        double y = top;
        for (size_t i = 0; i < views.size(); i++) {
            View &v = views[i];
            v.x = left; v.w = W; v.y = y; v.h = h[i] + extra;
            y += v.h;
            if (i == (bare ? views.size() - 1 : 0)) { cuts.y = y; y += high; }
        }
        if (bare || settle(m)) return true;
    }
    if (ws <= W && hm <= H && cuts.pack(n, W, H - hm, u)) {   // a deep cave: long section beside the plan
        const double high = cuts.height, extra = (W - ws) / views.size();
        double x = left;
        for (size_t i = 0; i < views.size(); i++) { View &v = views[i]; v.x = x; v.y = top; v.w = w[i] + extra; v.h = H - high; x += v.w; }
        cuts.y = top + H - high;
        if (bare || settle(m)) return true;
    }
    // Fuller pages, only where the usual ones have no room: the long section in the corner beside the plan, on the plain sheet also below the
    // column at the side, and the cross sections over it.
    if (views.size() == 2 && !views[0].section && h[0] <= H && h[1] <= H) {
        const bool under = bare && !style.left && w[0] + w[1] > W && H - h[1] >= columnNeeds();
        const double wide = under ? pw - 2 * edge : W;
        if (w[0] + w[1] <= wide && w[0] < W && cuts.pack(n, W - w[0], H - h[1], u)) {
            const double extra = std::max(0.0, under ? std::min(W, wide - w[1]) - w[0] : W - w[0] - w[1]) / 2;
            View &p = views[0], &q = views[1];
            p.x = left; p.y = top; p.w = w[0] + (under ? 0 : extra); p.h = H;
            q.x = left + p.w; q.w = wide - p.w; q.h = h[1]; q.y = top + H - h[1];
            cuts.x = q.x; cuts.w = W - p.w; cuts.y = top;
            if (!bare) { if (cuts.empty()) { q.y = top; q.h = H; } else cuts.height = H - h[1]; }
            if (under) low = q.y - 4 * u;
            if (cuts.pack(n, cuts.w, H - h[1], u)) { if (!bare && !cuts.empty()) cuts.height = H - h[1]; if (bare || settle(m)) return true; }
            low = 0;
        }
    }
    if (wm < W && hs <= H && !cuts.empty() && cuts.pack(n, W - wm, H, u)) {   // cross sections beside a tall drawing
        const double extra = (H - hs) / views.size();
        double y = top;
        for (size_t i = 0; i < views.size(); i++) { View &v = views[i]; v.x = left; v.w = wm; v.y = y; v.h = h[i] + extra; y += v.h; }
        cuts.x = left + wm; cuts.w = W - wm; cuts.y = top;
        if (!bare) cuts.height = H;
        return bare || settle(m);
    }
    return false;
}

// How wide the passage is, measured square to the shots and weighted with their length: views[].quarter and .middle.
static void measure(View &v)
{
    v.quarter = v.middle = 0;
    std::vector<Line> walls = v.walls;
    if (walls.empty()) for (auto &i : v.sk.items) if (i.kind == "wall") walls.push_back(flattened(i.p, i.closed));
    if (walls.empty()) return;
    std::vector<std::pair<double, double>> all;   // width, length of passage
    double sum = 0;
    for (auto &l : v.sc.legs) {
        const Vec a = v.flat(l.a), d = v.flat(l.b) - a;
        const double length = norm(d);
        if (length < 0.05) continue;
        const Vec side(-d.y / length, d.x / length);
        const int n = 1 + (int)std::min(200.0, length / 1.5);
        for (int i = 0; i < n; i++) {
            const Vec p = a + d * ((i + 0.5) / n);
            const double x = reachLines(p, side, walls), y = reachLines(p, side * -1, walls);
            if (x > 1e8 || y > 1e8 || !(v.walls.empty() || insideLines(p, walls))) continue;
            all.push_back({x + y, length / n});
            sum += length / n;
        }
    }
    std::sort(all.begin(), all.end());
    double run = 0;
    for (auto &w : all) { if (run < sum / 4) v.quarter = w.first; if (run < sum / 2) v.middle = w.first; run += w.second; }
}

// Walls of a passage that is too narrow for two lines of this width move apart, so that some white stays between them; the others stay
// where they are. l: in metres; all: closed lines; k: mm for a metre.
static Line widened(const Line &l, bool closed, const std::vector<Line> &all, double k, double width)
{
    static const double WHITE = 0.2;           // mm
    const size_t n = l.size();
    auto after = [&](size_t i) { return i + 1 < n ? i + 1 : closed ? 0 : i; };
    auto before = [&](size_t i) { return i ? i - 1 : closed ? n - 1 : i; };
    std::vector<double> off(n), wide(n);
    std::vector<Vec> out(n);
    double most = 0;
    for (size_t i = 0; i < n; i++) {
        const Vec d = l[after(i)] - l[before(i)];
        const double length = norm(d);
        if (length < 1e-9) continue;
        Vec in(-d.y / length, d.x / length);
        if (!insideLines(l[i] + in * 0.01, all)) { if (insideLines(l[i] - in * 0.01, all)) in = in * -1; else continue; }
        out[i] = in * -1;
        const double gap = reachLines(l[i] + in * 0.005, in, all) * k;
        off[i] = std::min((width + WHITE) / 2, std::max(0.0, (width + WHITE - gap) / 2));
        most = std::max(most, off[i]);
    }
    if (most < 0.01) return l;
    Line q = l;
    for (size_t i = 0; i < n; i++) wide[i] = std::max(off[i], std::max(off[after(i)], off[before(i)]));
    for (size_t i = 0; i < n; i++) q[i] = l[i] + out[i] * ((wide[i] + wide[after(i)] + wide[before(i)]) / 3 / k);
    return q;
}

namespace {
// Finds what lies in a box, among many points.
struct Near {
    const std::vector<Vec> &all;
    size_t known = 0;
    std::map<std::pair<int, int>, std::vector<Vec>> cells;
    explicit Near(const std::vector<Vec> &all) : all(all) {}
    static int cell(double v) { return (int)floor(v / 4); }
    int count(const Box &b, int enough = 1000000)
    {
        for (; known < all.size(); known++) cells[{cell(all[known].x), cell(all[known].y)}].push_back(all[known]);
        int n = 0;
        for (int i = cell(b.x0); i <= cell(b.x1); i++) for (int j = cell(b.y0); j <= cell(b.y1); j++) {
            const auto it = cells.find({i, j});
            if (it != cells.end()) for (auto &p : it->second) if (p.x > b.x0 && p.x < b.x1 && p.y > b.y0 && p.y < b.y1 && ++n >= enough) return n;
        }
        return n;
    }
};
bool meet(const Box &a, const Box &b) { return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1; }
Box around(const Vec &m, double w, double h) { return {m.x - w / 2, m.y - h / 2, m.x + w / 2, m.y + h / 2}; }
Vec edgeOf(const Box &b, const Vec &p) { return Vec(std::min(b.x1, std::max(b.x0, p.x)), std::min(b.y1, std::max(b.y0, p.y))); }
}

void Sheet::depthBox(const Vec &m, const std::string &t, bool section)
{
    const double z = depthSize(section), w = textWidth(t, z) + 1.6 * u;
    if (!bare) o.rect(m.x - w / 2, m.y - 1.6 * u, w, 3.2 * u, " fill=\"#ffffff\" stroke=\"#1a1a1a\" stroke-width=\"0.25\"");
    o.write(m.x, m.y + 0.36 * z, z, t, " text-anchor=\"middle\"");
}

void Sheet::ground(View &v, const std::function<Vec(const Vec &)> &on, const std::vector<Line> &outline, const std::vector<Line> &signsThere)
{
    auto page = [&](const Line &l) { Line q; for (auto &p : l) q.push_back(on(p)); return q; };
    // What lies on top leaves the pattern below it out; nothing is painted over.
    auto above = [&](const Item *from) {
        std::vector<Line> out = signsThere;
        bool after = !from;
        for (auto &i : v.sk.items) { if ((after && i.kind == "area") || i.kind == "water" || i.kind == "block" || i.kind == "boulder") out.push_back(flattened(page(i.p), true)); after |= &i == from; }
        return out;
    };
    for (bool whole : {true, false}) for (auto &i : v.sk.items) {
        if (i.kind != (whole ? "floor" : "area")) continue;
        std::vector<std::vector<Line>> where;
        if (!whole) where.push_back({flattened(page(i.p), true)});
        else if (outline.empty()) continue;
        if (!outline.empty()) where.push_back(outline);
        drawGround(o, i.name, where, u, above(whole ? nullptr : &i));
        used.insert("ground " + i.name);
        if (whole || i.name != "lake") continue;
        std::string d;
        bool on_ = false;
        const Line shore = flattened(page(i.p), true);
        for (size_t n = 0; n <= shore.size(); n++) {
            const Vec q = shore[n % shore.size()];
            const bool now = outline.empty() || insideLines(q, outline);
            if (now) d += (on_ ? "L" : "M") + mm(q.x) + " " + mm(q.y);
            on_ = now;
        }
        if (!d.empty()) o.add("<path d=\"" + d + "\"" + width(0.35) + "/>");
    }
    for (auto &i : v.sk.items) if (i.kind == "water" || i.kind == "block") {
        const Line q = page(i.p);
        o.add("<path d=\"" + curve(q, true) + "\" fill=\"none\" stroke=\"#1a1a1a\" stroke-width=\"0.35\"/>");
        drawGround(o, i.kind == "water" ? "lake" : "bedrock", {{flattened(q, true)}}, u, signsThere);
        used.insert(i.kind == "water" ? "ground lake" : "block");
    }
}

void Sheet::plan(View &v)   // and the long section
{
    const double shift = v.section && !bare ? 4 * u : 0, head = this->head * u;
    const bool first_ = &v == &views[0];
    const double ox = v.x + shift + v.w / 2 - (v.lo.x + v.hi.x) / 2 * k + (first_ ? offX : 0), oy = v.y + head + (v.h - head) / 2 + (v.lo.y + v.hi.y) / 2 * k + (first_ ? offY : 0);
    auto on = [&](const Vec &p) { return Vec(ox + p.x * k, oy - p.y * k); };
    auto page = [&](const Line &l) { Line q; for (auto &p : l) q.push_back(on(p)); return q; };
    o.open(v.id, v.section ? "Boyuna kesit" : "Plan");
    if (!bare) o.rect(v.x, v.y, v.w, v.h, width(0.18));

    std::vector<Item> items;
    for (auto &i : v.sk.items) if (!overview || i.kind == "wall" || i.kind == "presumed" || i.kind == "text") items.push_back(i); else if (&v == &views[0]) dropped[i.kind] += i.kind == "symbol" ? (long)i.p.size() : 1;
    bool drawn = false;
    for (auto &i : items) drawn |= i.kind == "wall";
    std::vector<Line> outline, walls;           // closed lines, and everything that bounds the passage
    for (auto &l : v.walls) outline.push_back(flattened(page(l), true));
    if (drawn) { std::vector<Line> closed; for (auto &l : v.drawn) closed.push_back(page(l)); for (auto &i : items) if (i.kind == "wall") { walls.push_back(flattened(page(i.p), i.closed)); if (i.closed) closed.push_back(walls.back()); } if (!closed.empty()) outline = closed; }
    else walls = outline;

    if (!v.sk.image.empty()) {
        const Vec q = on(v.sk.po), dx = v.sk.px * k, dy = v.sk.py * k;
        o.open(v.id + "-photo", "Kroki fotoğrafı", " opacity=\"0.35\"");
        o.add("<image width=\"" + mm(v.sk.iw) + "\" height=\"" + mm(v.sk.ih) + "\" preserveAspectRatio=\"none\" transform=\"matrix(" + num(dx.x, 6) + " " + num(-dx.y, 6) + " " + num(dy.x, 6) + " " + num(-dy.y, 6) + " " + num(q.x) + " " + num(q.y) + ")\" xlink:href=\"" + v.sk.image + "\"/>");
        o.close();
    }
    std::vector<Vec> ink;                       // what lettering should not cover
    Near lines_(ink);
    const size_t below = o.s.size();           // the ground and the slope go here, once it is known what lies on them
    // How far it is from p to the wall.
    auto reach = [&](const Vec &p, const Vec &dir) { return reachLines(p, dir, walls); };

    std::vector<Line> grey;                    // the passages of other sheets, as far as this panel goes
    for (auto &q : v.other) {
        grey.push_back({});
        for (auto &p : page(q.p)) if (p.x > v.x + 1 && p.x < v.x + v.w - 1 && p.y > v.y + head && p.y < v.y + v.h - 1 && !(first_ && !bare && meet(corner(), {p.x - 1, p.y - 1, p.x + 1, p.y + 1}))) grey.back().push_back(p); else if (!grey.back().empty()) grey.push_back({});
        if (q.closed && grey.back().size() == q.p.size()) grey.back().push_back(grey.back()[0]);
    }
    if (!grey.empty()) {
        o.open(v.id + "-neighbours", "Komşu paftadaki galeriler");
        for (auto &q : grey) if (q.size() > 1) o.add("<path d=\"" + curve(q, false) + "\" fill=\"none\" stroke=\"#a0a0a0\" stroke-width=\"0.18\"/>");
        o.close();
        used.insert("neighbour");
    }
    o.open(v.id + "-walls", drawn ? "Duvar" : "Duvar (LRUD ölçülerinden)", " fill=\"none\" stroke=\"#1a1a1a\" stroke-width=\"0.22\" stroke-linecap=\"round\" stroke-linejoin=\"round\"");
    const std::string thick = " stroke-width=\"" + mm(wall) + "\"/>";
    if (drawn) used.insert("wall");
    else if (v.part) for (auto &q : v.own) { o.add("<path d=\"" + curve(page(widened(q.p, q.closed, v.walls, k, wall)), q.closed) + "\"" + thick); used.insert("estimate"); }
    else for (auto &l : v.walls) { o.add("<path d=\"" + curve(page(widened(l, true, v.walls, k, wall)), true) + "\"" + thick); used.insert("estimate"); }
    auto trace = [&](const Line &l, bool closed) {   // closed or not: a gap that is too wide is an end
        for (size_t i = 0; i + !closed < l.size(); i++) {
            const Vec p = l[i], d = l[(i + 1) % l.size()] - p;
            const int n = i + 1 == l.size() && norm(d) > 3 * u ? 1 : 1 + (int)(norm(d) / 0.5);
            for (int j = 0; j < n; j++) ink.push_back(p + d * ((double)j / n));
        }
        if (!closed && !l.empty()) ink.push_back(l.back());
    };
    if (v.part) { if (!drawn) for (auto &q : v.own) trace(flattened(page(q.p), q.closed), q.closed); for (auto &q : grey) trace(q, false); for (auto &i : items) if (i.kind == "wall") trace(flattened(page(i.p), i.closed), i.closed); }
    else for (auto &l : walls) trace(l, true);
    auto water = [&](const Vec &p) { return (outline.empty() || insideLines(p, outline)) && !lines_.count(around(p, 0.5 * u + wall, 0.5 * u + wall), 1); };
    std::vector<Vec> arrows;
    for (auto &i : items) {
        if (i.kind == "stream") {
            const size_t before = arrows.size();
            for (double z : {1.0, 0.75, 0.55}) if (arrows.size() == before) drawStream(o, page(i.p), z * u, " stroke-width=\"0.25\"", water, &arrows);
            if (arrows.size() > before) used.insert("stream"); else dry++;
            continue;
        }
        if (i.kind == "boulder") { const Line q = page(i.p); o.add("<path d=\"" + curve(q, true) + "\" stroke-width=\"0.3\"/>"); o.add("<path d=\"" + boulderMarks(q, u) + "\" stroke-width=\"0.15\"/>"); used.insert("ground blocks"); continue; }
        const std::string drawnWall = mm(wall) + "\"", maybe = mm(std::min(0.5, wall)) + "\" stroke-dasharray=\"2 1.2\"";
        const char *look = i.kind == "wall" ? drawnWall.c_str() : i.kind == "rope" ? "0.25\"" : i.kind == "sling" ? "0.3\" stroke=\"#e2001a\"" : i.kind == "presumed" ? maybe.c_str() : i.kind == "contour" ? "0.22\"" : i.kind == "ceiling" ? "0.3\" stroke-dasharray=\"0.1 0.8\"" : i.kind == "line" || i.kind == "step" ? "0.22\"" : nullptr;
        if (!look) continue;
        o.add("<path d=\"" + curve(page(i.p), i.closed) + "\" stroke-width=\"" + look + "/>");
        if (i.kind == "step") drawSteps(o, page(i.p), i.closed);
        if (i.kind != "wall" && i.kind != "line") used.insert(i.kind);
    }
    o.close();

    std::vector<Box> taken;
    if (first_ && !bare) taken.push_back(corner());
    if (bare && views.size() > 1) {            // a heading just over the drawing
        std::string t = v.section ? v.unrolled ? "AÇILMIŞ KESİT" : "KESİT" : "PLAN";
        if (v.section && !v.unrolled) { const size_t j = v.title.find('('); if (j != std::string::npos) t += " " + v.title.substr(j); }
        const double y = std::max(v.y + 4 * u, oy - v.hi.y * k - 9 * u);
        o.write(v.x, y, 3.4 * u, t);
        taken.push_back({v.x, y - 3 * u, v.x + textWidth(t, 3.4 * u), y + u});
    }
    if (c.has("survey-line") || walls.empty()) {   // without walls it is all there is to see
        o.open(v.id + "-survey", "Ölçüm hattı");
        for (auto &l : v.sc.legs) { const Vec p = on(v.flat(l.a)), q = on(v.flat(l.b)); o.line(p.x, p.y, q.x, q.y, " stroke=\"#1a1a1a\" stroke-width=\"0.12\" stroke-dasharray=\"1.4 0.6\""); }
        if (c.has("survey-line")) for (auto &kv : v.sc.at) { const Vec p = on(v.flat(kv.second)); o.add("<circle cx=\"" + mm(p.x) + "\" cy=\"" + mm(p.y) + "\" r=\"" + mm(0.4 * u) + "\"/>"); o.write(p.x + 0.7 * u, p.y - 0.6 * u, 1.6 * u, name(kv.first));
            taken.push_back({p.x - 0.4 * u, p.y - 1.9 * u, p.x + 0.7 * u + textWidth(name(kv.first), 1.6 * u), p.y + 0.4 * u}); }
        o.close();
        used.insert("survey");
    }

    for (auto &i : items) if (i.p.size() > 1 && i.kind != "wall" && i.kind != "symbol" && i.kind != "stream" && (i.kind != "area" || i.name == "lake")) trace(flattened(page(i.p), i.closed), false);

    ink.insert(ink.end(), arrows.begin(), arrows.end());

    auto inPanel = [&](const Box &b) { return b.x0 >= v.x + 1 + (v.section && !bare ? 12 * u : 0) && b.y0 >= v.y + head && b.x1 <= v.x + v.w - 1 && b.y1 <= v.y + v.h - 1; };
    auto touches = [&](const Box &b) { for (auto &z : taken) if (meet(b, z)) return true; return false; };
    // The free place nearest to p for a box of w x h; its middle, or false. force: rather on a line than nowhere.
    auto room = [&](const Vec &p, double w, double h, std::initializer_list<double> distances, int first, bool outside, Vec &m, bool force = false) {
        double best = 1e9;
        for (double f : distances) for (int n = 0; n < 8; n++) {
            const double t = ((n + 1) / 2 * (n & 1 ? 1 : -1) + first) * M_PI / 4;
            const Vec q = p + Vec(cos(t) * (f + w / 2), sin(t) * (f + h / 2));
            const Box b = around(q, w + 0.8 * u, h + 0.8 * u);
            if (!inPanel(b) || touches(b)) continue;
            const Box wide = around(q, w + 0.8 * u + wall, h + 0.8 * u + wall);
            const int lines = lines_.count(wide, force ? 1000000 : 1);
            if (lines && !force) continue;
            double score = f / u * 0.5 + n * 0.08 + 1.5 * lines;
            if (outside && !outline.empty() && insideLines(q, outline)) score += 4;
            if (score < best) { best = score; m = q; }
        }
        if (best > 1e8) return false;
        taken.push_back(around(m, w + 0.8 * u, h + 0.8 * u));
        return true;
    };
    auto leader = [&](const Vec &from, const Vec &to) {
        o.line(from.x, from.y, to.x, to.y, " stroke=\"#1a1a1a\" stroke-width=\"0.13\"");
        const int n = 1 + (int)(norm(to - from) / 0.5);
        for (int i = 0; i <= n; i++) ink.push_back(from + (to - from) * ((double)i / n));
    };
    auto freeWay = [&](const Vec &from, const Vec &to) {   // a leader does not run through a sign or a text
        for (int i = 0, n = 2 + (int)(norm(to - from) / (0.5 * u)); i <= n; i++) { const Vec q = from + (to - from) * ((double)i / n); for (auto &z : taken) if (!(from.x > z.x0 && from.x < z.x1 && from.y > z.y0 && from.y < z.y1) && q.x > z.x0 && q.x < z.x1 && q.y > z.y0 && q.y < z.y1) return false; }
        return true;
    };

    if (!v.seams.empty()) {                    // where another sheet goes on
        o.open(v.id + "-seams", "Pafta sınırları");
        for (auto &s : v.seams) {
            const Vec p = on(s.p), dir(s.dir.x, -s.dir.y), side(-dir.y, dir.x);
            double a = reach(p, side), b = reach(p, side * -1);
            const double most = (v.section ? 20 : 45) * u;      // no wall within reach: it is open on that side
            a = (a > most ? 3 * u : a) + 2 * u; b = (b > most ? 3 * u : b) + 2 * u;
            const Vec from = p + side * a, to = p - side * b;
            o.line(from.x, from.y, to.x, to.y, " stroke=\"#1a1a1a\" stroke-width=\"0.25\" stroke-dasharray=\"" + mm(1.6 * u) + " " + mm(0.8 * u) + "\"");
            const int n = 1 + (int)(norm(to - from) / 0.5);
            for (int i = 0; i <= n; i++) ink.push_back(from + (to - from) * ((double)i / n));
            used.insert("seam");
            if (!s.next) continue;
            const std::string t = "Detay " + str(s.next);
            Vec m;
            if (room(from + dir * u, textWidth(t, 2.4 * u), 2.4 * u, {0.6 * u, 2 * u, 4 * u, 8 * u}, (int)lround(atan2(dir.y + side.y, dir.x + side.x) / (M_PI / 4)), true, m)) o.write(m.x, m.y + 0.85 * u, 2.4 * u, t, " text-anchor=\"middle\" font-style=\"italic\"");
        }
        o.close();
    }
    if (!v.section && !cuts.empty()) { cuts.marks(o, v, on, u, drawn ? walls : std::vector<Line>(), ink, taken); used.insert("cut"); }

    if (!v.frames.empty()) {
        o.open("detail-frames", "Detay paftalarının yerleri");
        std::vector<Line> edges;
        for (auto &f : v.frames) {
            const Vec p = on(Vec(f.lo.x, f.hi.y)), q = on(Vec(f.hi.x, f.lo.y));
            o.rect(p.x, p.y, q.x - p.x, q.y - p.y, " fill=\"none\" stroke=\"#1a1a1a\" stroke-width=\"0.15\" stroke-dasharray=\"3 1.5\"");
            edges.push_back({p, {q.x, p.y}, q, {p.x, q.y}, p});
        }
        for (auto &l : edges) trace(l, false);
        for (auto &f : v.frames) {
            const Vec p = on(Vec(f.lo.x, f.hi.y)), q = on(Vec(f.hi.x, f.lo.y));
            const std::string t = str(f.number);
            const double z = 4.2 * u, w = textWidth(t, z) + 0.8 * u, h = 0.8 * z + 0.4 * u;
            // In a corner of its frame, or somewhere along the edge; outside it if the frame is too low for that.
            Vec best;
            double least = 1e18;
            for (int all = 0; all < 8; all++) for (int i = 0; i <= 24; i++) {
                const int side = all % 4;
                const double off = all < 4 ? u : -u - (side < 2 ? h : w), dx = side < 2 ? u : off, dy = side < 2 ? off : u;
                const double t_ = (i % 2 ? 1 - (i / 2) / 24.0 : (i / 2) / 24.0), x = p.x + w / 2 + dx + (q.x - p.x - w - 2 * dx) * (side < 2 ? t_ : side == 2 ? 0 : 1), y = p.y + h / 2 + dy + (q.y - p.y - h - 2 * dy) * (side > 1 ? t_ : side ? 1 : 0);
                const Box b = around(Vec(x, y), w, h);
                const double score = i + 0.1 * side + (all < 4 ? 0 : 8) + (inPanel(b) ? 0 : 1000) + (touches(b) ? 1000 : 0) + 10 * lines_.count(b, 50);
                if (score < least) { least = score; best = Vec(x, y); }
            }
            taken.push_back(around(best, w, h));
            o.write(best.x, best.y + 0.36 * z, z, t, " text-anchor=\"middle\" font-weight=\"bold\"");
        }
        o.close();
        used.insert("frame");
    }
    // Signs: where they are if there is room, a little smaller or beside that place if not, and at last outside with a line to it.
    struct Sign { const Item *i; Vec p, at; double z, least; bool placed; };
    std::vector<Sign> list;
    for (auto &i : items) {
        if (i.kind == "boulder") { Vec m; for (auto &q : i.p) m = m + on(q) * (1.0 / i.p.size()); taken.push_back(around(m, 2.4 * u, 2.4 * u)); }
        if (i.kind == "climate") { const Vec p = on(i.p[0]); list.push_back({&i, p, p, 5.6 * u, 5.6 * u, false}); }
        if (i.kind == "symbol") for (auto &q : i.p) {
            const Vec p = on(q);
            const double z = i.size > 0 ? i.size : (i.big ? 4.8 : SIGN) * u;
            bool twice = false;                // equal ones that would crowd each other are one
            for (auto &s : list) if (s.i->kind == "symbol" && s.i->name == i.name && norm(s.p - p) < 1.7 * std::max(z, s.z)) {
                twice = true;
                if ((s.i->loose && !i.loose) || (s.i->loose == i.loose && i.big && !s.i->big)) { s.i = &i; s.p = s.at = p; }
                s.z = std::max(s.z, z); s.least = i.size > 0 ? s.z : std::min(s.z, 2.0);
                break;
            }
            if (!twice) list.push_back({&i, p, p, z, i.size > 0 ? z : std::min(z, 2.0), false});
        }
    }
    o.open(v.id + "-symbols", "Semboller");
    auto put = [&](Sign &s) {
        const Vec p = s.at;
        s.placed = true;
        taken.push_back(around(p, s.z, s.z));
        if (s.i->kind == "symbol") { signs.place(o, s.i->name, p.x, p.y, s.z, s.i->turn); used.insert("symbol " + s.i->name); return; }
        const double q = 2.8 * u;
        o.add("<circle cx=\"" + mm(p.x) + "\" cy=\"" + mm(p.y) + "\" r=\"" + mm(q) + "\" fill=\"#ffffff\" stroke=\"#1a1a1a\" stroke-width=\"0.25\"/>");
        o.line(p.x - q, p.y, p.x + q, p.y, " stroke=\"#1a1a1a\" stroke-width=\"0.2\"");
        o.write(p.x, p.y - 0.4 * u, 1.9 * u, plain(s.i->size), " text-anchor=\"middle\"");
        o.write(p.x, p.y + 1.9 * u, 1.9 * u, plain(s.i->turn), " text-anchor=\"middle\"");
        used.insert("climate");
    };
    auto clear = [&](const Vec &m, double z) { const Box b = around(m, z + 0.3 * u + wall, z + 0.3 * u + wall); return inPanel(b) && !touches(b) && !lines_.count(b, 1); };
    for (bool loose : {false, true}) for (auto &s : list) {   // those with a place of their own first
        if (s.placed || s.i->loose != loose) continue;
        const bool in = loose || outline.empty() || insideLines(s.p, outline);
        double best = 1e18, z = s.z;
        for (double part : {1.0, 0.85, 0.7, 0.55}) {
            const double size = std::max(s.least, s.z * part);
            for (double f = 0; f <= std::max((loose ? 6 : 3) * u, 0.9 * s.z); f += 0.5 * u) for (int n = 0; n < (f > 0 ? 16 : 1); n++) {
                const Vec m = s.p + Vec(f * cos(n * M_PI / 8), f * sin(n * M_PI / 8));
                const double score = f / u + 9 * (1 - size / s.z);
                if (score >= best || (in && !outline.empty() && !insideLines(m, outline)) || !clear(m, size)) continue;
                best = score; s.at = m; z = size;
            }
            if (size == s.least) break;
        }
        if (best < 1e17) { s.z = z; put(s); }
    }
    o.close();

    o.open(v.id + "-texts", "Yazılar", bare ? " text-anchor=\"middle\"" : " text-anchor=\"middle\" font-weight=\"bold\"");
    for (auto &i : items) if (i.kind == "text") {
        const double w = textWidth(i.words, 2.8 * u), h = 3.2 * u;
        const bool tied = i.station(0) > 0;
        const Vec home = tied ? on(i.from) : on(i.p[0]);
        Vec want = on(i.p[0]) - Vec(0, 0.8 * u);   // the middle of the text
        const Vec there = edgeOf(around(want, w, h), home) - home;
        if (tied && norm(there) > 14 * u) want = want - there * (1 - 14 * u / norm(there));   // not half a page away because the scale is larger
        double best = 1e18;
        Vec m = want;
        for (double f = 0; f <= 50 * u && f / u < best; f += (f < 8 * u ? 1 : 2) * u) for (int n = 0; n < (f > 0 ? 24 : 1); n++) {
            const Vec q = want + Vec(f * cos(n * M_PI / 12), f * sin(n * M_PI / 12));
            const Box b = around(q, w + 0.8 * u, h + 0.6 * u);
            const double far_ = norm(edgeOf(b, home) - home) / u;
            double score = f / u + 0.6 * std::max(0.0, far_ - 6);
            if (score >= best || !inPanel(b) || touches(b) || lines_.count(b, 1)) continue;
            if (!outline.empty() && insideLines(q, outline)) score += 3;
            if (far_ > 6 && !freeWay(home, edgeOf(b, home))) score += 6;
            if (score < best) { best = score; m = q; }
        }
        crowded += best > 1e17;
        const Box b = around(m, w, h);
        const Vec e = edgeOf(b, home), d = home - e;
        if (best < 1e17 && norm(d) > 9 * u && freeWay(home, e)) leader(e + d * (0.6 * u / norm(d)), home);
        o.write(m.x, m.y + 0.8 * u, 2.8 * u, i.words);
        taken.push_back(b);
    }
    o.close();

    o.open(v.id + "-symbols-beside", "Semboller (galerinin yanında)");
    for (auto &s : list) if (!s.placed) {
        const double z = std::max(s.least, std::min(s.z, 2.8 * u));
        double best = 1e18;
        for (double f = 2 * u; f <= 26 * u && f / u < best; f += u) for (int n = 0; n < 24; n++) {
            const Vec d(cos(n * M_PI / 12), sin(n * M_PI / 12)), m = s.p + d * f;
            double score = f / u;
            if (score >= best || !clear(m, z) || (!outline.empty() && insideLines(m, outline))) continue;
            const Vec e = m - d * (0.6 * z);
            if (!freeWay(s.p, e)) continue;
            int crossed = 0;
            for (double a = 0; ;) { const double t = reach(s.p + d * a, d); a += t + 0.05; if (t > 1e8 || a > f) break; crossed++; }
            score += 5 * std::max(0, crossed - 1) + (n % 3 ? 0.2 : 0);
            if (score < best) { best = score; s.at = m; }
        }
        if (best > 1e17) { homeless++; continue; }
        const Vec d = (s.at - s.p) * (1 / norm(s.at - s.p));
        s.z = z;
        leader(s.p, s.at - d * (0.6 * z));
        o.add("<circle cx=\"" + mm(s.p.x) + "\" cy=\"" + mm(s.p.y) + "\" r=\"0.25\"/>");
        put(s);
    }
    o.close();

    o.open(v.id + "-names", "Giriş ve inişler", bare ? " text-anchor=\"middle\"" : " text-anchor=\"middle\" font-weight=\"bold\"");
    if (bare && v.section) for (auto &l : v.sc.legs) {   // pitches
        const double drop = fabs(l.b.z - l.a.z), run = hypot(l.b.x - l.a.x, l.b.y - l.a.y);
        if (drop < 5 || run > 0.27 * drop || drop * k < 8 * u) continue;
        const Vec p = (on(v.flat(l.a)) + on(v.flat(l.b))) * 0.5;
        const std::string t = "M " + num(drop, 0);
        Vec m;
        if (room(p, textWidth(t, 3 * u), 3 * u, {0.8 * u, 3.0 * u, 6.0 * u, 9.0 * u}, 0, false, m)) { o.write(m.x, m.y + 1.1 * u, 3 * u, t); used.insert("pitch"); }
    }
    bool marked = false;                       // the entrance already shows its height
    if (entrance && v.sc.at.count(zero)) {
        const Vec p = on(v.flat(v.sc.at.at(zero)));
        Vec m, away;
        for (auto &l : v.sc.legs) if (l.from == zero || l.to == zero) away = away + p - on(v.flat(l.from == zero ? l.b : l.a));
        const int first = norm(away) > 0.01 ? (int)lround(atan2(away.y, away.x) / (M_PI / 4)) : 4;
        const double w = textWidth("GİRİŞ", 3 * u) * 1.1;
        if (room(p, w, (bare ? 6.8 : 3) * u, {2.0 * u, 5.0 * u, 9.0 * u, 14.0 * u}, first, true, m) || room(p, w, (bare ? 6.8 : 3) * u, {2.0 * u, 5.0 * u, 9.0 * u, 14.0 * u}, first, true, m, true)) {
            o.write(m.x, m.y + (bare ? -0.6 : 1) * u, 3 * u, "GİRİŞ");
            if (bare) { o.write(m.x, m.y + 3 * u, 3 * u, "±0 m"); marked = true; }
        }
    }
    o.close();
    // Heights: the ends of the cave first, then as many as there is room for.
    std::map<long, int> ways;
    for (auto &l : v.sc.legs) { ways[l.from]++; ways[l.to]++; }
    long low = zero, high = zero;
    for (auto &kv : v.sc.at) { if (up[kv.first] < up[low]) low = kv.first; if (up[kv.first] > up[high]) high = kv.first; }
    std::vector<std::pair<double, long>> order;
    for (auto &kv : v.sc.at) order.push_back({kv.first == zero ? 0 : kv.first == low ? 1 : kv.first == high ? 2 : ways[kv.first] == 1 ? 3 : ways[kv.first] > 2 ? 4 : 5, kv.first});
    std::sort(order.begin(), order.end());
    std::vector<Vec> done;
    auto spaced = [&](const Vec &p, double least) { for (auto &q : done) if (norm(p - q) < least) return false; return true; };
    o.open(v.id + "-depths", "Derinlikler");
    for (auto &e : order) {
        const Vec p = on(v.flat(v.sc.at.at(e.second)));
        if (marked && e.second == zero) { done.push_back(p); continue; }
        if (!spaced(p, (e.first < 3 ? 6 : e.first < 5 ? 14 : 30) * (bare ? 1.5 : 1) * u)) continue;
        const std::string t = depthText(up[e.second] - zeroUp, v.section);
        Vec m;
        if (!room(p, textWidth(t, depthSize(v.section)) + 1.6 * u, 3.2 * u, {0.8 * u, 3.0 * u, 6.0 * u, 8.5 * u}, v.section ? 2 : 0, false, m)) continue;
        done.push_back(p);
        depthBox(m, t, v.section);
        used.insert("depth");
    }
    o.close();
    if (!v.section) {   // height of the passage: up and down at one station
        o.open(v.id + "-heights", "Tavan yükseklikleri");
        done.clear();
        for (auto &l : r.lruds) {
            if (l.splay || !v.sc.at.count(l.station) || !(l.dim[2] > -9000 && l.dim[2] < 9000 && l.dim[3] > -9000 && l.dim[3] < 9000) || l.dim[2] + l.dim[3] < 0.05) continue;
            const Vec p = on(v.flat(v.sc.at.at(l.station)));
            if (!spaced(p, (bare ? 24 : 16) * u)) continue;
            const std::string t = num(l.dim[2] + l.dim[3], 1);
            Vec m;
            if (!room(p, std::max(3.2 * u, textWidth(t, 1.9 * u)), 3.8 * u, {0.6 * u, 2.5 * u, 5.0 * u, 7.0 * u}, 4, false, m)) continue;
            done.push_back(p);
            o.add("<path d=\"M" + mm(m.x - 1.5 * u) + " " + mm(m.y - 0.3 * u) + "L" + mm(m.x) + " " + mm(m.y - 1.7 * u) + "L" + mm(m.x + 1.5 * u) + " " + mm(m.y - 0.3 * u) + "\"" + width(0.28) + "/>");
            o.write(m.x, m.y + 1.6 * u, 1.9 * u, t, " text-anchor=\"middle\"");
            used.insert("height");
        }
        o.close();
    }
    if (v.section && !bare) {    // heights on the left
        o.open("height-scale", "Yükseklik ölçeği");
        const double x = v.x + 10 * u, step = niceStep(7 * u / k);
        double lo = floor((v.lo.y - zeroUp) / step + 1e-6), hi = ceil((v.hi.y - zeroUp) / step - 1e-6);
        while (lo < hi && oy - (zeroUp + lo * step) * k > v.y + v.h - 2 * u) lo++;
        while (hi > lo && oy - (zeroUp + hi * step) * k < v.y + head + 3 * u) hi--;
        const double yl = oy - (zeroUp + lo * step) * k, yh = oy - (zeroUp + hi * step) * k;
        o.line(x, yl, x, yh, " stroke=\"#1a1a1a\" stroke-width=\"0.3\"");
        for (double i = lo; i <= hi; i++) {
            const double y = oy - (zeroUp + i * step) * k;
            o.line(x - 1.2 * u, y, x + 1.2 * u, y, " stroke=\"#1a1a1a\" stroke-width=\"0.3\"");
            o.write(x - 1.8 * u, y + 0.75 * u, 2.1 * u, fabs(i) < 1e-9 ? "0" : (i > 0 ? "+" : "") + plain(i * step), " text-anchor=\"end\"");
        }
        o.write(x, yh - 1.6 * u, 2.1 * u, "m", " text-anchor=\"middle\"");
        o.close();
    }
    // Sloping floor, from the shots: arcs across the passage, bulging downhill, where nothing else is.
    const std::string rest = o.s.substr(below);
    o.s.resize(below);
    if (!overview) {
        std::vector<Line> boxes;
        for (auto &z : taken) boxes.push_back({{z.x0, z.y0}, {z.x1, z.y0}, {z.x1, z.y1}, {z.x0, z.y1}});
        o.open(v.id + "-ground", "Taban");
        ground(v, on, outline, boxes);
        o.close();
    }
    bool contours = v.section || overview || c.get("slope") == "none";
    for (auto &i : items) contours |= i.kind == "contour";
    o.open(v.id + "-slope", "Eğimli taban");
    if (!contours && !walls.empty()) {
        std::string d;
        std::vector<Line> wet;
        std::vector<Vec> arcs;
        for (auto &i : items) if (i.kind == "water" || i.kind == "block" || (i.kind == "area" && i.name == "lake")) wet.push_back(flattened(page(i.p), true));
        for (auto &i : items) if (i.kind == "boulder") { Box b{1e9, 1e9, -1e9, -1e9}; for (auto &p : i.p) { const Vec q = on(p); b = {std::min(b.x0, q.x), std::min(b.y0, q.y), std::max(b.x1, q.x), std::max(b.y1, q.y)}; } taken.push_back(b); }
        for (auto &l : v.sc.legs) {
            const double dz = l.b.z - l.a.z, h = hypot(l.b.x - l.a.x, l.b.y - l.a.y);
            if (h * k < 5 * u || fabs(dz) < 0.27 * h || fabs(dz) > 2.2 * h) continue;
            ink.insert(ink.end(), arcs.begin(), arcs.end());   // those of one shot may be close to each other, not to those of another
            arcs.clear();
            const Vec p = on(v.flat(dz < 0 ? l.a : l.b)), q = on(v.flat(dz < 0 ? l.b : l.a)), dir = (q - p) * (1 / norm(q - p)), side(-dir.y, dir.x);
            for (double s = 2.5 * u; s < norm(q - p) - 1.5 * u; s += 3.6 * u) {
                const Vec m = p + dir * s;
                if (!outline.empty() && !insideLines(m, outline)) continue;
                const double x = std::min(reach(m, side), 14 * u) * 0.82, y = std::min(reach(m, side * -1), 14 * u) * 0.82;
                if (x > 1e6 || y > 1e6 || x + y < 2.5 * u) continue;
                const Vec from = m + side * x, to = m - side * y, turn = (from + to) * 0.5 + dir * (0.45 * std::min(x + y, 12 * u));
                bool free_ = true;
                for (int i = 0; i <= 16 && free_; i++) { const double t = i / 16.0; const Vec q = from * ((1 - t) * (1 - t)) + turn * (2 * t * (1 - t)) + to * (t * t); free_ = !touches({q.x, q.y, q.x, q.y}) && !lines_.count(around(q, 0.7 * u, 0.7 * u), 1); for (auto &l : wet) free_ &= !insideLines(q, {l}); }
                if (free_) for (int i = 0; i <= 40; i++) { const double t = i / 40.0; arcs.push_back(from * ((1 - t) * (1 - t)) + turn * (2 * t * (1 - t)) + to * (t * t)); }
                if (free_) d += "M" + mm(from.x) + " " + mm(from.y) + "Q" + mm(turn.x) + " " + mm(turn.y) + " " + mm(to.x) + " " + mm(to.y);
            }
        }
        if (!d.empty()) { o.add("<path d=\"" + d + "\"" + width(0.22) + " stroke-linecap=\"round\"/>"); used.insert("slope"); }
    }
    o.close();
    o.s += rest;
    if (bare) { o.close(); return; }
    std::string t = v.section ? (v.unrolled ? "AÇILMIŞ BOYUNA KESİT" : "İZDÜŞÜRÜLMÜŞ BOYUNA KESİT") : "PLAN";
    if (v.section && !v.unrolled) { const size_t i = v.title.find("kesit "); if (i != std::string::npos) { const size_t j = v.title.find('(', i); if (j != std::string::npos) t += " " + v.title.substr(j); } }
    o.write(v.x + v.w / 2, v.y + 5 * u, 3.4 * u, t, " text-anchor=\"middle\" font-weight=\"bold\"");
    o.close();
}

// The corner of the first drawing that north and scale take up, always the upper right one.
Box Sheet::corner() const
{
    const View &v = views[0];
    const double w = (v.section ? 48 : 62) * u;
    return {v.x + v.w - w - 3 * u, v.y + 8 * u, v.x + v.w - 3 * u, v.y + 32 * u};
}

// Moves the first drawing left or down in its panel, as little as possible, until that corner is free. m: mm for a metre.
bool Sheet::settle(double m)
{
    const View &v = views[0];
    const Box b = corner();
    offX = offY = 0;
    if (b.x0 < v.x + 2 * u || b.y1 > v.y + v.h - 2 * u) return false;
    const double head = this->head * u, cx = v.x + (v.section ? 4 * u : 0) + v.w / 2 - (v.lo.x + v.hi.x) / 2 * m, cy = v.y + head + (v.h - head) / 2 + (v.lo.y + v.hi.y) / 2 * m;
    const double sx = std::max(0.0, (v.w - (v.hi.x - v.lo.x) * m) / 2 - 12 * u - (v.section ? 4 * u : 0)), sy = std::max(0.0, (v.h - head - (v.hi.y - v.lo.y) * m) / 2 - 12 * u);
    std::vector<Vec> ink;                      // on the page
    const double left = b.x0 - 6 * u, low = b.y1 + 5 * u;
    auto put = [&](const Vec &p) { const Vec q(cx + p.x * m, cy - p.y * m); if (q.x > left && q.y < low + 1e-6) ink.push_back(q); };
    auto stroke = [&](const Line &l, bool closed) { for (size_t i = 0; i + !closed < l.size(); i++) { const Vec p = l[i], d = l[(i + 1) % l.size()] - p; const int n = 1 + (int)std::min(500.0, norm(d) * m / 2); for (int j = 0; j <= n; j++) put(p + d * ((double)j / n)); } };
    for (auto &l : v.walls) stroke(l, true);
    for (auto &l : v.sc.legs) stroke({v.flat(l.a), v.flat(l.b)}, false);
    for (auto &i : v.sk.items) stroke(i.p, i.closed);
    if (!v.section) if (!cuts.empty()) for (auto &q : cuts.all) { const Vec p = v.flat(v.sc.at.at(q.station)); const double more = (cuts.oneRow ? 7 * u : cuts.markRoom(u) - 2 * u) / m; put(p + q.right * (q.r + more)); put(p - q.right * (q.l + more)); }
    double best = 1e18;
    for (int i = 0; i <= 12; i++) for (int j = 0; j <= 12; j++) {
        const double dx = -sx * i / 12, dy = sy * j / 12;
        if (hypot(dx, dy) >= best) continue;
        bool hit = insideLines(Vec(((b.x0 + b.x1) / 2 - dx - cx) / m, (cy + dy - (b.y0 + b.y1) / 2) / m), v.walls);
        for (auto &q : ink) if (hit || (hit = q.x + dx > left && q.y + dy < low)) break;
        if (!hit) { best = hypot(dx, dy); offX = dx; offY = dy; }
    }
    return best < 1e18;
}

void Sheet::northAndScale()
{
    const Box b = corner();
    o.open("north", views[0].section ? "Ölçek" : "Kuzey ve ölçek");
    if (!views[0].section && shows("north")) {
        const std::string kind = fold(a.get("kuzey"));
        const bool magnetic = kind.empty() ? !c.branch->inherited(1 << 6) : kind == "manyetik";
        const double nx = b.x1 - 6 * u, ny = b.y0 + 8 * u, s = 0.95 * u;
        o.add("<path d=\"M" + mm(nx) + " " + mm(ny + 15 * s) + "V" + mm(ny - 3 * s) + "L" + mm(nx + 3.4 * s) + " " + mm(ny + 7 * s) + "H" + mm(nx) + "M" + mm(nx - 3 * s) + " " + mm(ny + 7 * s) + "H" + mm(nx) + "M" + mm(nx - 2.4 * s) + " " + mm(ny + 15 * s) + "H" + mm(nx + 2.4 * s) + "\"" + width(0.5) + " stroke-linejoin=\"miter\"/>");
        o.write(nx, ny - 4.6 * s, 4.4 * u, magnetic ? "mK" : kind == "grid" ? "gK" : "K", " text-anchor=\"middle\" font-weight=\"bold\"");
    }
    if (!shows("scale")) { o.close(); return; }
    const double room = 40 * u, right = b.x1 - (views[0].section ? 4 : 18) * u, by = b.y0 + 12 * u;
    double part = niceStep(room / k / 5);
    int parts = (int)(room / k / part + 1e-6);
    while (parts > 5) { part = niceStep(part * 1.01); parts = (int)(room / k / part + 1e-6); }
    parts = std::max(1, parts);
    const double bx = right - parts * part * k, mid = (bx + right) / 2;
    o.write(mid, by - 3.4 * u, 3.6 * u, "ÖLÇEK 1:" + plain(scale), " text-anchor=\"middle\" font-weight=\"bold\"");
    for (int i = 0; i < parts; i++) o.rect(bx + i * part * k, by, part * k, 1.6 * u, std::string(" stroke=\"#1a1a1a\" stroke-width=\"0.2\" fill=\"") + (i % 2 ? "#ffffff" : "#1a1a1a") + "\"");
    for (int i = 0; i <= parts; i++) o.write(bx + i * part * k, by + 4.4 * u, 2.3 * u, plain(i * part) + (i == parts ? " m" : ""), " text-anchor=\"middle\"");
    fit(mid, by + 8.2 * u, 1.8 * u, room, "Ölçek " + mm(pw) + " x " + mm(ph) + " mm kâğıt içindir", " text-anchor=\"middle\"");
    o.close();
}

void Sheet::legend(double x, double y, double w, double h)
{
    struct Entry { std::string key, label; };
    std::vector<Entry> all;   // always in this order
    for (const Ground *g = grounds; g->name; g++) all.push_back({std::string("ground ") + g->name, g->tr});
    all.push_back({"block", "Yerli kaya sütunu"});
    static const char *const first[] = {"stalagmite", "stalactite", "column", "straws", "flowstone", "curtain", "gours", "crystal", "boulders", "gravel", "clay", "soil", "guano", "water", "spring", "pit"};
    for (const char *s : first) all.push_back({std::string("symbol ") + s, !strcmp(s, "curtain") ? "Duvar damlataşı, perde" : !strcmp(s, "gours") ? "Damlataş havuzu" : !strcmp(s, "flowstone") ? "Örtü damlataşı, akmataş" : symbolLabel(s, true)});
    all.push_back({"slope", "Eğimli taban"});
    all.push_back({"contour", "Eğimli taban (eş yükselti)"});
    all.push_back({"step", "Diklik (çentik alçak tarafta)"});
    all.push_back({"ceiling", "Tavan basamağı"});
    for (const char *s : {"draught", "arrow", "entrance", "anchor", "bolt", "continues"}) all.push_back({std::string("symbol ") + s, symbolLabel(s, true)});
    for (auto &e : used) { bool known = false; for (auto &k_ : all) known |= k_.key == e; if (!known && !e.compare(0, 7, "symbol ")) all.push_back({e, e.substr(7)}); }
    all.push_back({"stream", "Su akışı"});
    all.push_back({"rope", "İp"});
    all.push_back({"sling", "Doğal bağlantı, perlon"});
    all.push_back({"pitch", "İniş (m)"});
    all.push_back({"climate", "Sıcaklık (°C) / nispi nem (%)"});
    all.push_back({"height", "Galeri yüksekliği (m)"});
    all.push_back({"depth", (entrance ? "Girişe" : name(zero) + " noktasına") + std::string(" göre (0 m) derinlik (± m)")});
    all.push_back({"cut", cuts.byStation ? "Kesit noktası (istasyon adıyla)" : "Kesit noktası"});
    all.push_back({"cut drawn", "Enine kesit (krokiden)"});
    all.push_back({"cut estimate", "Enine kesit (LRUD ölçülerinden tahmin)"});
    all.push_back({"wall", "Mağara duvarı"});
    all.push_back({"estimate", used.count("wall") ? "Kesitte duvar (LRUD ölçülerinden tahmin)" : "Mağara duvarı (LRUD ölçülerinden tahmin)"});
    all.push_back({"presumed", "Tahmini duvar"});
    all.push_back({"neighbour", "Komşu paftadaki galeri"});
    all.push_back({"seam", "Pafta sınırı (galeri komşu detayda sürer)"});
    all.push_back({"frame", "Detay paftasının yeri ve numarası" + (plan_ && plan_->detail ? " (1:" + ::plain(plan_->detail) + ")" : std::string())});
    all.push_back({"survey", "Ölçüm hattı ve istasyonlar"});
    std::vector<Entry> list;
    const bool full = c.get("legend") == "full";
    auto shown = [&](const std::string &key) { return full || used.count(key); };
    for (auto &e : all) {
        static const char *const same[][2] = {{"symbol boulders", "ground blocks"}, {"symbol gravel", "ground gravel"}, {"symbol clay", "ground clay"}, {"symbol water", "ground lake"}, {"symbol guano", "ground guano"}, {"symbol soil", "ground soil"}, {"symbol flowstone", "ground flowstone"}, {"contour", "slope"}};
        bool twice = false;   // the same thing as a single sign and as an area: one line is enough
        for (auto &p : same) twice |= e.key == p[0] && shown(p[1]);
        if (full && (e.key == "wall" || e.key == "estimate" || e.key == "neighbour" || e.key == "seam" || e.key == "frame" || !e.key.compare(0, 4, "cut ")) && !used.count(e.key)) continue;
        if (shown(e.key) && !twice) list.push_back(e);
    }

    o.open("legend", "Açıklamalar");
    if (bare) o.write(x, y + 3.6 * u, 3.8 * u, "Açıklamalar:");
    else { o.rect(x, y, w, h, width(0.35)); o.write(x + w / 2, y + 6.5 * u, 4 * u, "AÇIKLAMALAR", " text-anchor=\"middle\" font-weight=\"bold\""); }
    const double top = y + (bare ? 6.5 : 10) * u, pitch0 = (bare ? 7 : 8.2) * u, inset = bare ? 0 : 4 * u;
    int rows = std::max(1, (int)((y + h - 2 * u - top) / pitch0)), columns = list.size() > (size_t)rows ? 2 : 1;
    if (list.size() > (size_t)rows * columns) rows = (int)(list.size() + 1) / 2;
    const double pitch = std::min(pitch0, (y + h - 2 * u - top) / rows), z = pitch / pitch0 * (bare ? 0.9 : 1) * u, bw = 11 * z, bh = 6.6 * z;
    for (size_t i = 0; i < list.size(); i++) {
        const double ex = x + inset + (i / rows) * (w - inset) / columns, ey = top + (i % rows) * pitch, cx = ex + bw / 2, cy = ey + bh / 2;
        const std::string &e = list[i].key;
        const std::string thin = std::string(INK) + "0.25\"";
        auto path = [&](const std::string &d, const std::string &style) { o.add("<path transform=\"translate(" + mm(cx) + " " + mm(cy) + ") scale(" + num(z, 3) + ")\" d=\"" + d + "\"" + style + "/>"); };
        if (!e.compare(0, 7, "ground ") || e == "block") {   // counted from the corner of the box, so that it looks the same on every map
            const std::string kind = e == "block" ? "bedrock" : e.substr(7);
            o.add("<g transform=\"translate(" + mm(ex) + " " + mm(ey) + ")\">");
            drawGround(o, kind, {{{{0, 0}, {bw, 0}, {bw, bh}, {0, bh}}}}, z * (kind == "blocks" ? 0.6 : kind == "lake" ? 0.55 : 0.75));
            o.add("</g>");
        }
        else if (!e.compare(0, 7, "symbol ")) signs.place(o, e.substr(7), cx, cy, 4.6 * z, 0);
        else if (e == "slope" || e == "contour") path("M-4 -2.6Q-2 0 -4 2.6M-1.3 -2.6Q.7 0 -1.3 2.6M1.4 -2.6Q3.4 0 1.4 2.6", thin);
        else if (e == "step") path("M-4 -.6H4M-3 -.6V1M-1 -.6V1M1 -.6V1M3 -.6V1", thin);
        else if (e == "ceiling") path("M-4 0H4", std::string(INK) + "0.35\" stroke-dasharray=\"0.1 0.8\" stroke-linecap=\"round\"");
        else if (e == "stream") drawStream(o, {{cx - 3.2 * z, cy}, {cx + 3.2 * z, cy}}, z, std::string(" stroke=\"#1a1a1a\" stroke-width=\"0.25\""));
        else if (e == "rope") path("M-4 -1.6Q-1 3.4 1 0T4 1.4", thin);
        else if (e == "sling") path("M-4 -1.6Q-1 3.4 1 0T4 1.4", " fill=\"none\" stroke=\"#e2001a\" stroke-width=\"0.3\"");
        else if (e == "pitch") o.write(cx, cy + 0.9 * z, 2.6 * z, "M 20", " text-anchor=\"middle\"");
        else if (e == "climate") { path("M-2.6 0a2.6 2.6 0 1 0 5.2 0a2.6 2.6 0 1 0 -5.2 0M-2.6 0H2.6", thin); o.write(cx, cy - 0.5 * z, 1.7 * z, "°C", " text-anchor=\"middle\""); o.write(cx, cy + 1.8 * z, 1.7 * z, "%", " text-anchor=\"middle\""); }
        else if (e == "height") { path("M-1.8 -.4L0 -2.2L1.8 -.4", std::string(INK) + "0.3\""); o.write(cx, cy + 2 * z, 2.1 * z, "4", " text-anchor=\"middle\""); }
        else if (e == "depth") { if (!bare) o.rect(cx - 3.2 * z, cy - 1.7 * z, 6.4 * z, 3.4 * z, thin); o.write(cx, cy + 0.8 * z, (bare ? 2.6 : 2.2) * z, "-5.5", " text-anchor=\"middle\""); }
        else if (e == "cut") { path("M-4.4 .8H-1.6M1.6 .8H4.4", std::string(INK) + "0.4\""); const std::string t = cuts.byStation && !cuts.empty() ? cuts.all[0].name : "A"; const double q = std::min(2.2, 4.2 / textWidth(t + "'", 1)) * z; o.write(cx - 3 * z, cy - 0.2 * z, q, t, bare ? " text-anchor=\"middle\"" : " text-anchor=\"middle\" font-weight=\"bold\""); o.write(cx + 3 * z, cy - 0.2 * z, q, t + "'", bare ? " text-anchor=\"middle\"" : " text-anchor=\"middle\" font-weight=\"bold\""); }
        else if (e == "cut drawn" || e == "cut estimate") path("M-3.4 .4C-3.4 -1.8 -1 -2.6 1 -2.2S3.6 -.4 3.4 1S1 2.4 -.6 2.2S-3.4 1.8 -3.4 .4Z", std::string(INK) + (e == "cut drawn" ? "0.45\"" : cuts.count(true) ? "0.3\" stroke-dasharray=\"1.2 0.8\"" : "0.45\""));
        else if (e == "wall" || e == "estimate") path("M-4.4 1.2C-2 -2.4 1 2.4 4.4 -1.2", std::string(INK) + mm(std::min(0.5, std::max(0.25, wall))) + "\"");
        else if (e == "presumed") path("M-4.4 1.2C-2 -2.4 1 2.4 4.4 -1.2", std::string(INK) + "0.5\" stroke-dasharray=\"2 1.2\"");
        else if (e == "neighbour") path("M-4.4 1.2C-2 -2.4 1 2.4 4.4 -1.2", " fill=\"none\" stroke=\"#a0a0a0\" stroke-width=\"0.18\"");
        else if (e == "seam") path("M0 -2.8V2.8", std::string(INK) + "0.25\" stroke-dasharray=\"1.4 .7\"");
        else if (e == "frame") { path("M-3.8 -2.6H3.8V2.6H-3.8Z", std::string(INK) + "0.15\" stroke-dasharray=\"1.5 .8\""); o.write(cx, cy + 0.9 * z, 2.6 * z, "1", " text-anchor=\"middle\" font-weight=\"bold\""); }
        else if (e == "survey") { path("M-4.4 0H4.4", std::string(INK) + "0.12\" stroke-dasharray=\"1.4 0.6\""); path("M-.5 0a.5 .5 0 1 0 1 0a.5 .5 0 1 0 -1 0", ""); }
        if (!bare) o.rect(ex, ey, bw, bh, thin);
        const std::string label = say(style.rename, list[i].label);
        const double tx = ex + bw + 2.5 * z, most = (w - inset) / columns - bw - 5 * z;
        const size_t gap = label.rfind(' ', label.size() / 2 + 4);
        if (textWidth(label, 2.8 * z) <= most * 1.15 || gap == std::string::npos) fit(tx, cy + z, 2.8 * z, most, label);
        else { fit(tx, cy - 0.5 * z, 2.5 * z, most, label.substr(0, gap)); fit(tx, cy + 2.4 * z, 2.5 * z, most, label.substr(gap + 1)); }
    }
    o.close();
}

void Sheet::findFacts(const Component &cp)
{
    double low = 1e18, high = -1e18;
    for (auto &kv : up) { low = std::min(low, kv.second); high = std::max(high, kv.second); }
    facts.low = signed_(low - zeroUp) + " m";
    facts.high = signed_(high - zeroUp) + " m";
    std::string &X = facts.x, &Y = facts.y, &Z = facts.z, &datum = facts.datum, &branch = facts.branch;
    X = a.get("x"); Y = a.get("y"); Z = a.get("z"); datum = a.get("datum");
    if (X.empty() && Y.empty() && !r.datum.empty() && cp.fixed && entrance) for (auto &s : r.stations) if (s.id == zero) {   // in Turkey X is the northing
        X = num(s.n, 0); Y = num(s.e, 0);
        if (Z.empty()) Z = num(s.u, 0) + " m";
        if (datum.empty()) datum = r.datum + ", UTM " + str(abs(r.zone)) + (r.zone < 0 ? "S" : "N");
    }
    const Setting *place = settingFor(c, "coordinates"), *door = settingFor(c, "entrance");
    Place p;
    if (X.empty() && Y.empty() && place && entrance && readPlace(place->value, p) && name(zero) == (!p.station.empty() ? p.station : door ? door->value : name(zero))) {
        const std::string given = fold(datum);
        PRJREF ref;
        std::string error;
        if (!given.empty() && given.find("wgs") == std::string::npos) c.out.diags.push_back({"info", "", "X and Y stay blank: the fact coordinates are WGS 84, but the title block names the datum " + datum, 0, 0});
        else if (makeReference(p.lat, p.lon, 0, "", ref, error)) {
            X = num(ref.north, 0); Y = num(ref.east, 0);
            if (Z.empty() && p.hasElev) Z = num(p.elev, 0) + " m";
            if (datum.empty()) datum = "WGS 1984, UTM " + str(abs(ref.zone)) + (ref.zone < 0 ? "S" : "N");
            usedSetting(c, *place);
            c.out.diags.push_back({"info", "", "X, Y and the datum in the title block come from the fact coordinates: the sheet gives the exact place of the cave", 0, 0});
        }
    }
    if (!a.get("anakolsonu").empty()) for (auto &kv : up) if (name(kv.first) == a.get("anakolsonu")) branch = signed_(kv.second - zeroUp) + " m";
    facts.length = a.get("uzunluk").empty() ? num(cp.length, cp.length < 100 ? 1 : 0) + " m" : a.get("uzunluk");
    std::string blank;
    for (auto &e : {std::make_pair("il", a.get("il")), std::make_pair("ilce", a.get("ilce")), std::make_pair("koy", a.get("koy")), std::make_pair("pafta", a.get("pafta")), std::make_pair("tarih", a.get("tarih")), std::make_pair("olcenler", a.get("olcenler")),
                    std::make_pair("cizenler", a.get("cizenler")), std::make_pair("x", X), std::make_pair("y", Y), std::make_pair("z", Z), std::make_pair("anakolsonu", branch), std::make_pair("arsiv", a.get("arsiv"))}) if (e.second.empty()) blank += (blank.empty() ? "" : ", ") + std::string(e.first);
    if (!blank.empty()) c.out.diags.push_back({"info", "", "Left blank in the title block: " + blank + " (fill them in with: fact \"sheet KEY\" VALUE, or --antet FILE)", 0, 0});
}

void Sheet::titleBlock(double x, double y, double w, double h)
{
    const std::string &X = facts.x, &Y = facts.y, &Z = facts.z, &datum = facts.datum, &branch = facts.branch, &length = facts.length;
    o.open("title-block", "Antet");
    const double head = 8 * u, row = (h - head) / 8, c1 = x + 22 * u, c2 = x + 52 * u, c3 = c2 + 10 * u, c4 = x + w - 15 * u, t = 2.3 * u;
    const std::string rule = " stroke=\"#1a1a1a\" stroke-width=\"0.25\"";
    auto at = [&](double n) { return y + head + n * row; };
    auto base = [&](double from, double rows) { return at(from) + rows * row / 2 + 0.8 * u; };
    o.rect(x, y, w, h, width(0.5));
    fit(x + w / 2, y + 5.6 * u, 4 * u, w - 6 * u, upper(a.get("ad").empty() ? text(c.branch->title) : a.get("ad")), " text-anchor=\"middle\" font-weight=\"bold\"");
    for (double n : {0., 1., 2., 3., 6., 7.}) o.line(x, at(n), x + w, at(n), rule);
    for (double n : {4., 5.}) o.line(c3, at(n), x + w, at(n), rule);
    o.line(x, at(4), c2, at(4), rule);
    o.line(c1, at(0), c1, at(8), rule);
    o.line(c2, at(0), c2, at(6), rule);
    o.line(c3, at(3), c3, at(6), rule);
    o.line(c4, at(1), c4, at(6), rule);
    o.line(c4, at(0.5), c4, at(1), rule);
    o.line(c2, at(0.5), x + w, at(0.5), rule);
    const double mid = (c2 + c4) / 2;
    o.line(mid, at(0.5), mid, at(2), rule);
    auto label = [&](double n, double rows, const std::string &s) { fit(x + 1.2 * u, base(n, rows), t, 20 * u, s); };
    auto value = [&](double n, double rows, const std::string &s, double most) {
        if (textWidth(s, t) <= most * 1.25 || s.find(' ') == std::string::npos) { fit(c1 + 1.2 * u, base(n, rows), t, most, s, " font-weight=\"bold\""); return; }
        size_t cut = s.rfind(' ', s.size() / 2 + 3);   // two lines
        if (cut == std::string::npos) cut = s.find(' ');
        fit(c1 + 1.2 * u, base(n, rows) - 1.15 * u, 0.88 * t, most, s.substr(0, cut), " font-weight=\"bold\"");
        fit(c1 + 1.2 * u, base(n, rows) + 1.15 * u, 0.88 * t, most, s.substr(cut + 1), " font-weight=\"bold\"");
    };
    label(0, 1, "İli"); value(0, 1, a.get("il"), 27.6 * u);
    label(1, 1, "İlçesi"); value(1, 1, a.get("ilce"), 27.6 * u);
    label(2, 1, "Köyü"); value(2, 1, a.get("koy"), 27.6 * u);
    fit(x + 1.2 * u, base(3, 1) - 1.1 * u, 0.88 * t, 20 * u, "Pafta ve");
    fit(x + 1.2 * u, base(3, 1) + 1.2 * u, 0.88 * t, 20 * u, "kadastro no");
    value(3, 1, a.get("pafta"), 27.6 * u);
    label(4, 2, "Ölçüm tarihi"); value(4, 2, a.get("tarih"), 27.6 * u);
    label(6, 1, "Ölçüm yapanlar"); value(6, 1, a.get("olcenler"), w - 24.4 * u);
    label(7, 1, "Çizenler"); value(7, 1, a.get("cizenler"), w - 24.4 * u);
    const std::string centre = " text-anchor=\"middle\"", strong = centre + " font-weight=\"bold\"";
    auto cell = [&](double from, double to, double n, double rows, double size, const std::string &s, const std::string &more) { fit((from + to) / 2, at(n) + rows * row / 2 + size * 0.36, size, to - from - 1.6 * u, s, more); };
    cell(c2, x + w, 0, 0.5, 0.85 * t, "KOORDİNATLAR" + (datum.empty() ? "" : " (" + datum + ")"), centre);
    cell(c2, mid, 0.5, 0.5, 0.85 * t, "X", centre); cell(mid, c4, 0.5, 0.5, 0.85 * t, "Y", centre); cell(c4, x + w, 0.5, 0.5, 0.85 * t, "Z", centre);
    cell(c2, mid, 1, 1, t, X, strong); cell(mid, c4, 1, 1, t, Y, strong); cell(c4, x + w, 1, 1, t, Z, strong);
    fit(c2 + 1.2 * u, base(2, 1), t, c4 - c2 - 2 * u, "Toplam uzunluk"); cell(c4, x + w, 2, 1, t, length, strong);
    cell(c2, c3, 3.6, 0.6, 0.85 * t, entrance ? "Girişe" : name(zero), centre); cell(c2, c3, 4.2, 0.6, 0.85 * t, entrance ? "göre" : "noktasına", centre); cell(c2, c3, 4.8, 0.6, 0.85 * t, entrance ? "(0 m)" : "göre (0 m)", centre);
    fit(c3 + u, base(3, 1), 0.92 * t, c4 - c3 - 1.6 * u, "Ana kol sonu"); cell(c4, x + w, 3, 1, t, branch, strong);
    fit(c3 + u, base(4, 1), 0.92 * t, c4 - c3 - 1.6 * u, "En derin nokta"); cell(c4, x + w, 4, 1, t, facts.low, strong);
    fit(c3 + u, base(5, 1), 0.92 * t, c4 - c3 - 1.6 * u, "En yüksek nokta"); cell(c4, x + w, 5, 1, t, facts.high, strong);
    o.close();
}

// Diagonally across the page, under everything.
void Sheet::watermark()
{
    const std::string t = a.get("filigran");
    if (t.empty()) return;
    const double slope = std::min(M_PI / 4, atan2(ph, pw)), wide = textWidth(t, 1.17), z = 0.97 * std::min(pw / (wide * cos(slope) + 0.75 * sin(slope)), ph / (wide * sin(slope) + 0.75 * cos(slope)));   // from corner to corner
    o.open("watermark", "Filigran");
    o.add("<text transform=\"translate(" + mm(pw / 2) + " " + mm(ph / 2) + ") rotate(" + num(-slope * 180 / M_PI, 2) + ")\" y=\"" + mm(0.36 * z) + "\" font-size=\"" + mm(z) + "\" text-anchor=\"middle\" fill=\"" + (style.watermark.empty() ? std::string("#f1f1f1") : style.watermark) + "\">" + xml(t) + "</text>");
    o.close();
}

// Logo, what there is to know, scale and north, legend: one below the other, always at the same height.
void Sheet::plainColumn(double x, double y, double w, double h)
{
    const bool tall = ph > pw;
    const double logo = (tall ? 38 : 31) * u, room = (tall ? 74 : 60) * u;
    double at = y;
    std::vector<std::string> order = style.order;
    for (const char *s : {"logo", "info", "scale"}) if (!std::count(order.begin(), order.end(), s)) order.push_back(s);
    for (auto &block : order) {
        if (block == "logo") {
            if (!a.get("logo").empty() && shows("logo")) {
                const std::string file = a.get("logo");
                const size_t slash = file.rfind('/'), dot = file.rfind('.');
                const std::string end = dot == std::string::npos ? "" : fold(file.substr(dot));
                o.open("logo", "Logo");
                if (end == "svg") {
                    Symbols own(slash == std::string::npos ? "." : file.substr(0, slash));
                    own.place(o, file.substr(slash == std::string::npos ? 0 : slash + 1, dot - (slash == std::string::npos ? 0 : slash + 1)), x + w / 2, at + logo / 2, logo, 0);
                    if ((fault = own.check(c))) return;
                }
                else {
                    std::string uri;
                    double iw, ih;
                    if (!imageData(file, uri, iw, ih)) { fault = c.fail("the logo " + file + " is not an SVG, PNG or JPEG file", USAGE_ERROR); return; }
                    const double s = logo / std::max(iw, ih);
                    o.add("<image x=\"" + mm(x + w / 2 - iw * s / 2) + "\" y=\"" + mm(at + logo / 2 - ih * s / 2) + "\" width=\"" + mm(iw * s) + "\" height=\"" + mm(ih * s) + "\" xlink:href=\"" + uri + "\"/>");
                }
                o.close();
                at += logo + 7 * u;
            }
        }
        else if (block == "info" && shows("info")) {
            // Short lines, a blank one between the groups; what nobody filled in is not mentioned.
            std::vector<std::vector<std::string>> groups(6);
            std::string what = views.size() > 1 ? "PLAN VE KESİT" : views[0].section ? "KESİT" : "PLAN", place;
            for (auto &p : {a.get("koy"), a.get("ilce"), upper(a.get("il"))}) if (!p.empty()) place += (place.empty() ? "" : ", ") + p;
            groups[0].push_back(upper(a.get("ad").empty() ? text(c.branch->title) : a.get("ad")) + " (" + what + ")");
            if (plan_ && !plan_->title.empty()) groups[0].push_back(plan_->title);
            if (!place.empty()) groups[0].push_back(place);
            groups[1].push_back("Uzunluk: " + facts.length);
            groups[1].push_back("Derinlik: " + facts.low + (facts.high == "0 m" ? "" : ", " + facts.high));
            if (!facts.branch.empty()) groups[1].push_back("Ana kol sonu: " + facts.branch);
            std::string grade = a.get("bcra").empty() ? "" : "BCRA " + a.get("bcra");
            if (!a.get("tarih").empty()) grade += (grade.empty() ? "" : ", ") + a.get("tarih");
            if (!grade.empty()) groups[2].push_back("Ölçüm: " + grade);
            if (!a.get("olcenler").empty()) groups[2].push_back((grade.empty() ? "Ölçüm: " : "") + a.get("olcenler"));
            if (!a.get("cizenler").empty()) groups[3].push_back("Çizim: " + a.get("cizenler"));
            if (!facts.x.empty() || !facts.y.empty()) groups[4].push_back("X: " + facts.x + ", Y: " + facts.y + (facts.z.empty() ? "" : ", Z: " + facts.z) + (facts.datum.empty() ? "" : " (" + facts.datum + ")"));
            else if (!facts.z.empty()) groups[4].push_back("Rakım: " + facts.z);
            std::string number = a.get("pafta").empty() ? "" : "Pafta: " + a.get("pafta");
            if (!a.get("arsiv").empty()) number += (number.empty() ? "" : ", ") + std::string("Arşiv no: ") + a.get("arsiv");
            if (!number.empty()) groups[4].push_back(number);
            groups[5] = style.notes;
            for (auto &g : groups) for (auto &t : g) t = say(style.rename, t);
            std::vector<std::pair<double, std::string>> lines;   // height and text
            double z = 3.8 * u, used_ = 0;
            for (;; z *= 0.95) {
                lines.clear();
                used_ = 0;
                for (auto &g : groups) {
                    if (g.empty()) continue;
                    if (!lines.empty()) used_ += 0.75 * z;
                    for (auto &t : g) {
                        std::string line;
                        for (size_t i = 0; i <= t.size();) {
                            const size_t e = std::min(t.size(), t.find(' ', i));
                            const std::string word = t.substr(i, e - i);
                            if (!line.empty() && textWidth(line + " " + word, z) > w) { used_ += 1.25 * z; lines.push_back({used_, line}); line = word; }
                            else line += (i ? " " : "") + word;
                            i = e + 1;
                        }
                        used_ += 1.25 * z;
                        lines.push_back({used_, line});
                    }
                }
                if (used_ <= room || z < 2 * u) break;
            }
            o.open("title-block", "Künye");
            for (auto &l : lines) o.write(x, at + l.first - 0.25 * z, z, l.second);
            o.close();
            at += room + 4 * u;
        }
        else if (block == "scale" && (shows("scale") || shows("north"))) {
            // Scale: two rows, halved, halved again.
            o.open("north", "Ölçek ve kuzey");
            double part = niceStep(1e-3);
            while (4 * niceStep(part * 1.01) * k <= 56 * u) part = niceStep(part * 1.01);
            if (shows("scale")) {
            o.write(x, at + 3.6 * u, 3.8 * u, "Ölçek 1:" + plain(scale) + " (m):");
            const double by = at + 7 * u, rh = 2.1 * u;
            const double from[] = {0, 1, 2}, len[] = {1, 1, 2};
            for (int row = 0; row < 2; row++) for (int i = 0; i < 3; i++) o.rect(x + from[i] * part * k, by + row * rh, len[i] * part * k, rh, std::string(" stroke=\"#1a1a1a\" stroke-width=\"0.15\" fill=\"") + ((i + row) % 2 ? "#ffffff" : "#1a1a1a") + "\"");
            for (int i : {0, 1, 2, 4}) o.write(x + i * part * k, by + 2 * rh + 4 * u, 3.4 * u, plain(i * part), i ? " text-anchor=\"middle\"" : "");
            }
            if (!views[0].section && shows("north")) {
                const std::string kind = fold(a.get("kuzey"));
                const bool magnetic = kind.empty() ? !c.branch->inherited(1 << 6) : kind == "manyetik";
                const double nx = x + w - 9 * u, ny = at + 6 * u;
                o.add("<path d=\"M" + mm(nx) + " " + mm(ny + 10.5 * u) + "V" + mm(ny) + "L" + mm(nx + 2.3 * u) + " " + mm(ny + 6 * u) + "H" + mm(nx) + "\"" + width(0.4) + "/>");
                o.write(nx, ny - 1.6 * u, 3.8 * u, magnetic ? "mK" : kind == "grid" ? "gK" : "K", " text-anchor=\"middle\"");
            }
            o.close();
            at += 23 * u;
        }
    }
    if (keyRoom()) { keyMap(x, at, w, keyRoom() - 3 * u); at += keyRoom(); }
    if (shows("legend")) legend(x, at, w, y + h - at);
}

// On a detail sheet: the course of the whole cave, with this part in bold and the numbers of the others.
void Sheet::keyMap(double x, double y, double w, double h)
{
    Vec lo(1e18, 1e18), hi(-1e18, -1e18);
    for (auto &q : plan_->key) for (auto &p : {q.a, q.b}) { lo = Vec(std::min(lo.x, p.x), std::min(lo.y, p.y)); hi = Vec(std::max(hi.x, p.x), std::max(hi.y, p.y)); }
    const double edge = 2.5 * u, s = std::min((w - 2 * edge) / std::max(1.0, hi.x - lo.x), (h - 2 * edge) / std::max(1.0, hi.y - lo.y));
    const Vec mid = (lo + hi) * 0.5;
    auto on = [&](const Vec &p) { return Vec(x + (bare ? edge + (hi.x - lo.x) * s / 2 : w / 2) + (p.x - mid.x) * s, y + h / 2 - (p.y - mid.y) * s); };
    o.open("key-map", "Yer haritası");
    if (!bare) o.rect(x, y, w, h, width(0.35));
    std::string d[2];
    std::map<int, std::vector<Vec>> middle;
    std::vector<Vec> ink;
    for (auto &q : plan_->key) {
        const Vec a = on(q.a), b = on(q.b);
        d[q.part == plan_->number] += "M" + mm(a.x) + " " + mm(a.y) + "L" + mm(b.x) + " " + mm(b.y);
        if (q.part) middle[q.part].push_back((a + b) * 0.5);
        for (int i = 0, n = 1 + (int)(norm(b - a) / 0.5); i <= n; i++) ink.push_back(a + (b - a) * ((double)i / n));
    }
    o.add("<path d=\"" + d[0] + "\" fill=\"none\" stroke=\"#808080\" stroke-width=\"0.25\" stroke-linecap=\"round\"/>");
    o.add("<path d=\"" + d[1] + "\" fill=\"none\" stroke=\"#1a1a1a\" stroke-width=\"0.9\" stroke-linecap=\"round\"/>");
    Near lines_(ink);
    std::vector<Box> taken;
    for (auto &m : middle) {
        const std::string t = str(m.first);
        const double z = (m.first == plan_->number ? 3 : 2.4) * u, tw = textWidth(t, z), th = 0.8 * z;
        double best = 1e18;
        Vec at;
        for (size_t i = 0; i < m.second.size(); i++) for (int n = 0; n < 8; n++) {
            const Vec q = m.second[i] + Vec(cos(n * M_PI / 4) * (tw / 2 + 1.2 * u), sin(n * M_PI / 4) * (th / 2 + 1.2 * u));
            const Box b = around(q, tw + 0.4 * u, th + 0.4 * u);
            double score = 0.02 * fabs((double)i - m.second.size() / 2.0) + 3 * lines_.count(b, 20) + 0.01 * n;
            for (auto &z_ : taken) score += meet(b, z_) ? 50 : 0;
            if (b.x0 < x || b.x1 > x + w || b.y0 < y || b.y1 > y + h) score += 100;
            if (score < best) { best = score; at = q; }
        }
        taken.push_back(around(at, tw + 0.4 * u, th + 0.4 * u));
        o.write(at.x, at.y + 0.36 * z, z, t, m.first == plan_->number ? " text-anchor=\"middle\" font-weight=\"bold\"" : " text-anchor=\"middle\"");
    }
    o.close();
}

// Extent of the views with the measured sides, also with --no-walls.
static void stretchViews(std::vector<View> &views)
{
    for (auto &v : views) for (auto &l : v.sc.cuts) for (auto &q : {l.left, l.right, l.up, l.down}) {
        const Vec p = v.flat(q);
        v.lo = Vec(std::min(v.lo.x, p.x), std::min(v.lo.y, p.y)); v.hi = Vec(std::max(v.hi.x, p.x), std::max(v.hi.y, p.y));
    }
}

static const double framedPages[][2] = {{297, 210}, {420, 297}, {594, 420}, {841, 594}, {1189, 841}};
static const double plainPages[][2] = {{210, 297}, {297, 210}, {297, 420}, {420, 297}, {420, 594}, {594, 420}, {594, 841}, {841, 594}, {841, 1189}, {1189, 841}};

bool detailPaper(Command &c, const Result &r, std::vector<View> &views, const Antet &a, const Style &style, CrossCuts &cuts, double scale, int most, bool shrink, double &pw, double &ph)
{
    Sheet s(c, r, views, a, style);
    s.cuts = cuts;
    s.cuts.shrink = shrink;
    SheetPlan key;
    key.key.resize(1);
    s.plan_ = &key;
    if (pw) { s.setPage(pw, ph); return s.layout(scale); }
    for (int i = 0; i < (s.bare ? 2 : 1) * (2 + most); i++) {
        const double *p = s.bare ? plainPages[i] : framedPages[i];
        s.setPage(p[0], p[1]);
        if (s.layout(scale)) { pw = p[0]; ph = p[1]; return true; }
    }
    return false;
}

int drawSheet(Command &c, const Result &r, int comp, std::vector<View> &views, const Antet &a, const Style &style, double scale, double pw, double ph, std::string &svg, SheetPlan *plan)
{
    if (c.has("legend") && c.get("legend") != "used" && c.get("legend") != "full") return c.fail("--legend is used or full", USAGE_ERROR);
    const std::string wanted_ = c.get("overview", "auto");
    if (wanted_ != "auto" && wanted_ != "on" && wanted_ != "off") return c.fail("--overview is auto, on or off", USAGE_ERROR);
    Sheet s(c, r, views, a, style);
    s.plan_ = plan;
    if (views.size() == 2 && views[0].section) std::swap(views[0], views[1]);
    s.zero = highestStation(r, comp);
    for (auto &t : r.stations) if (t.component == comp) s.up[t.id] = t.u;
    if (!a.get("giris").empty()) {
        s.zero = 0;
        for (auto &kv : s.up) if (s.name(kv.first) == a.get("giris")) s.zero = kv.first;
        if (!s.zero) return c.fail("no station " + a.get("giris") + " in this component (giris)", NOT_FOUND);
        s.entrance = true;
    }
    else c.out.diags.push_back({"info", "", "The entrance station is not known (giris in --antet, or --zero), so depths count from the highest station, " + s.name(s.zero), 0, 0});
    if (!a.get("anakolsonu").empty()) { bool found = false; for (auto &kv : s.up) found |= s.name(kv.first) == a.get("anakolsonu"); if (!found) return c.fail("no station " + a.get("anakolsonu") + " in this component (anakolsonu)", NOT_FOUND); }
    s.zeroUp = s.up[s.zero];
    stretchViews(views);
    if (plan && plan->cuts) { s.cuts = *plan->cuts; if (plan->number) s.cuts.quiet(); }   // the overview speaks for all sheets
    else if (const int code = s.cuts.find(c, r, comp, views, s.zero, c.get("cuts", "auto"))) return code;
    s.cuts.shrink = scale > 0;
    const size_t wanted = s.cuts.all.size();

    static const double scales[] = {10, 20, 25, 50, 75, 100, 125, 150, 200, 250, 300, 400, 500, 750, 1000, 1500, 2000, 2500, 5000, 10000, 20000, 25000, 50000, 100000};
    const auto *sheets = framedPages + 1;
    const auto *plainSheets = plainPages;
    auto sheet = [&](double w, double h) { s.setPage(w, h); };
    auto largest = [&] { for (double n : scales) if (s.layout(n)) return n; return 0.0; };
    auto usual = [&] {   // the scale on the page one would take first
        s.scale = 0;
        if (!s.bare) { sheet(420, 297); s.scale = largest(); return; }
        const double *best = nullptr;   // A4 or, if that gets small, A3; upright unless lying gives a larger scale
        for (int i = 0; i < 4; i++) {
            if (i == 2 && s.scale && s.scale <= 500) break;
            sheet(plainSheets[i][0], plainSheets[i][1]);
            const double n = largest();
            if (n && (!s.scale || n < s.scale)) { s.scale = n; best = plainSheets[i]; }
        }
        if (best) sheet(best[0], best[1]);
    };
    for (;;) {   // cross sections nobody asked for give way
        if (pw) { sheet(pw, ph); if (!scale) {
            s.cuts.off = true;
            const double alone = largest();
            s.cuts.off = false;
            s.scale = largest();
            if (s.scale > 1.5 * alone && s.cuts.giveWay()) continue;   // the plan does not shrink for them
            if (s.scale) break;
        } else if (s.layout(scale)) { s.scale = scale; break; } }
        else if (!scale) {
            if (!s.cuts.empty() && !s.cuts.oneRow) {   // many cross sections get a larger page, up to A1, before the plan gets much smaller
                s.cuts.off = true;
                usual();
                const double alone = s.scale;
                s.cuts.off = false;
                s.scale = 0;
                const double *best = nullptr;
                for (int i = 0; i < (s.bare ? 8 : 3) && !(s.scale && s.scale <= 1.5 * alone); i++) {
                    const double *p = s.bare ? plainSheets[i] : sheets[i];
                    sheet(p[0], p[1]);
                    const double n = largest();
                    if (n && (!s.scale || n < s.scale)) { s.scale = n; best = p; }
                }
                if (best) sheet(best[0], best[1]);
            }
            else usual();
            if (s.scale) break;
        }
        else {
            for (int i = 0; i < (s.bare ? 10 : 4); i++) { const double *p = s.bare ? plainSheets[i] : sheets[i]; sheet(p[0], p[1]); if (s.layout(scale)) { s.scale = scale; break; } }
            if (s.scale) break;
        }
        if (!s.cuts.giveWay()) {
            if (pw) sheet(pw, ph); else sheet(1189, 841);
            s.cuts.off = true;
            const bool fewer = scale ? s.layout(scale) : largest() > 0;
            s.cuts.off = false;
            const double n = largest();
            return c.fail("the drawing does not fit the page" + (n ? "; the largest scale that fits is 1:" + plain(n) : std::string()) + (s.cuts.empty() || !fewer ? "" : "; or ask for fewer cross sections (--cuts)"), USAGE_ERROR);
        }
    }
    s.layout(s.scale);
    s.k = 1000 / s.scale;
    // The walls stay thinner than the passage: a quarter of the width that a quarter of it does not reach, within what prints. Where half of
    // the passage is narrower on paper than a sign, the sheet is an overview without any.
    for (auto &v : views) if (v.quarter < 0) measure(v);
    const View &first = views[0];
    s.wall = first.quarter > 0 ? std::min(s.usualWall(), std::max(0.18, 0.25 * first.quarter * s.k)) : s.usualWall();
    s.overview = !(plan && plan->number) && (wanted_ == "on" || (wanted_ == "auto" && !first.part && first.middle > 0 && first.middle * s.k < SIGN * s.u));
    int better = 500;                          // the scale at which half of the passage has room for a sign
    for (int n : {500, 250, 200, 100}) { better = n; if (first.middle * 1000 / n >= SIGN * s.u) break; }
    if (s.wall < s.usualWall() && !s.cuts.empty()) {
        std::vector<double> narrow;
        for (auto &q : s.cuts.all) narrow.push_back(std::min(q.l + q.r, q.up + q.down) * 1000 / s.cuts.scale);
        std::sort(narrow.begin(), narrow.end());
        s.cuts.wall = std::min(s.usualWall(), std::max(s.wall, 0.12 * narrow[narrow.size() / 4]));
    }

    const double u = s.u, W = s.pw, H = s.ph, EDGE = s.edge, w = s.column(), x = style.left ? EDGE : W - EDGE - w, top = EDGE + TITLE * u;
    s.findFacts(r.components[comp - 1]);
    std::string title = upper(a.get("ad").empty() ? text(c.branch->title) : a.get("ad"));
    const std::string il = a.get("il"), ilce = a.get("ilce");
    s.o.begin(W, H, title, !style.font.empty() ? style.font : s.bare ? "'Myriad Pro', 'Open Sans', Arial, Helvetica, sans-serif" : "Arial, Helvetica, sans-serif");
    if (!il.empty() || !ilce.empty()) title += "  (" + ilce + (il.empty() || ilce.empty() ? "" : " - ") + upper(il) + ")";
    if (plan && !plan->title.empty()) title += "  " + plan->title;
    s.o.open("page", "Sayfa");
    s.o.rect(0, 0, W, H, " fill=\"#ffffff\"");
    if (!s.bare) s.o.rect(EDGE, EDGE, W - 2 * EDGE, H - 2 * EDGE, s.width(0.5));
    s.o.close();
    if (s.bare) { if (s.shows("watermark")) s.watermark(); }
    else if (s.shows("title")) {
    s.o.open("title", "Başlık");
    s.o.line(EDGE, top, W - EDGE, top, " stroke=\"#1a1a1a\" stroke-width=\"0.35\"");
    s.fit(W / 2, EDGE + 10.2 * u, 7.5 * u, W - 2 * EDGE - 20 * u, title, " text-anchor=\"middle\" font-weight=\"bold\"");
    s.o.close();
    }
    for (auto &v : views) s.plan(v);
    std::set<std::string> inCuts;
    if (!s.cuts.empty()) s.cuts.draw(s.o, s.signs, s.scale, u, inCuts);
    for (auto &e : inCuts) s.used.insert(e == "boulder" ? "ground blocks" : e == "water" ? "ground lake" : e);
    if (s.cuts.count(true)) s.used.insert("cut drawn");
    if (s.cuts.count(false)) s.used.insert("cut estimate");
    if (s.bare) { s.plainColumn(x, EDGE, w, (s.low ? s.low : H - EDGE) - EDGE); if (s.fault) return s.fault; }
    else {
    const double strip = H - EDGE - STRIP * u, block = strip - BLOCK * u, key = s.keyRoom();
    s.northAndScale();
    if (key) s.keyMap(x, block - key, w, key);
    if (s.shows("legend")) s.legend(x, top, w, block - key - top);
    if (s.shows("info")) {
    s.titleBlock(x, block, w, BLOCK * u);
    s.o.open("archive", "Arşiv no");
    s.o.rect(x, strip, w, STRIP * u, s.width(0.35));
    if (!a.get("bcra").empty()) s.o.write(x + 2 * u, strip + 5.2 * u, 2.8 * u, "BCRA " + a.get("bcra"), " font-weight=\"bold\"");
    s.fit(x + w - 2 * u, strip + 5.2 * u, 2.8 * u, w - 26 * u, "ARŞİV NO : " + a.get("arsiv"), " text-anchor=\"end\" font-weight=\"bold\"");
    s.o.close();
    }
    if (!style.notes.empty()) c.out.diags.push_back({"warning", "", "note lines of a template are only printed on the plain sheet", 0, 0});
    }
    s.o.s += "</svg>\n";
    const int code = s.signs.check(c);
    if (code) return code;
    svg = s.o.s;
    if (!style.ink.empty()) for (size_t i = 0; (i = svg.find("#1a1a1a", i)) != std::string::npos; i += 7) svg.replace(i, 7, style.ink);

    if (a.get("kuzey").empty() && !c.branch->inherited(1 << 6)) c.out.diags.push_back({"info", "", "North is marked as magnetic (mK), because the project does not derive declination from dates. If the surveys set DECL= themselves, write kuzey = cografi in --antet", 0, 0});
    if (plan) { plan->scale = s.scale; plan->pw = W; plan->ph = H; if (plan->cuts) *plan->cuts = s.cuts; }
    auto add = [&](const char *key, const std::string &v) { c.out.summary.push_back({key, v}); };
    add("format", quoted(s.bare ? "plain" : "framed"));
    add("scale", quoted("1:" + ::plain(s.scale)));
    add("page_mm", quoted(mm(W) + "x" + mm(H)));
    if (first.middle > 0) add("passage_width_on_paper_mm", num(first.middle * s.k, 1));
    if (!s.dropped.empty()) {
        std::string what;
        for (auto &d : s.dropped) what += (what.empty() ? "" : ", ") + str(d.second) + " " + d.first;
        add("overview", "true");
        c.out.diags.push_back({"info", "", "This sheet is an overview without signs" + (wanted_ == "on" ? std::string() : ": at 1:" + ::plain(s.scale) + " half of the passage is narrower than " + num(first.middle * s.k, 1) + " mm on paper, and a sign needs " + num(SIGN * u, 1) + " mm") +
            ". Left out: " + what + (plan && plan->detail ? ". They are on the detail sheets" : ". Show them on detail sheets, for example --detail 1:" + str((long)better) + ", or here with --overview off"), 0, 0});
    }
    if (s.homeless) c.out.diags.push_back({"info", "", str(s.homeless) + " signs found no room and were left out; a larger scale shows them", 0, 0});
    if (s.dry) c.out.diags.push_back({"info", "", str(s.dry) + (s.dry == 1 ? " stream was" : " streams were") + " left out: the passage is too narrow on paper for the arrows", 0, 0});
    if (first.part && first.middle > 0 && first.middle * s.k < SIGN * s.u && better < s.scale) c.out.diags.push_back({"info", "", "At 1:" + ::plain(s.scale) + " half of the passage on this sheet is narrower than a sign, so signs stand beside it; 1:" + str((long)better) + " has more room", 0, 0});
    if (s.crowded) c.out.diags.push_back({"info", "", str(s.crowded) + " names of the sketch touch something else, for lack of room", 0, 0});
    s.cuts.report(c, r, s.scale);
    if ((c.has("cuts") || !s.cuts.oneRow) && s.cuts.all.size() < wanted) c.out.diags.push_back({"info", "", str((long)(wanted - s.cuts.all.size())) + " of the cross sections chosen by the program found no room and were left out", 0, 0});
    return OK;
}
