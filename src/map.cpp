// map: a sheet to scale with plan and section, as layered SVG for Affinity or Inkscape. One user unit is a millimetre.
#include <algorithm>
#include <math.h>
#include <sstream>
#include <string.h>
#include <sys/stat.h>
#include "output.h"
#include "shape.h"

typedef std::vector<Vec> Line;

static std::string xml(const std::string &s)
{
    std::string o;
    for (char ch : s) { if (ch == '&') o += "&amp;"; else if (ch == '<') o += "&lt;"; else if (ch == '>') o += "&gt;"; else if (ch == '"') o += "&quot;"; else if ((unsigned char)ch >= 32) o += ch; }
    return o;
}
static std::string mm(double v) { std::string s = num(v, 2); while (s.back() == '0') s.pop_back(); if (s.back() == '.') s.pop_back(); return s == "-0" ? "0" : s; }
static bool slurp(const std::string &path, std::string &data)
{
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) data.append(buf, n);
    fclose(f);
    return true;
}

// Control points of a smooth curve through p: for each piece, the two handles.
static void handles(const Line &p, bool closed, size_t i, Vec &h1, Vec &h2)
{
    const size_t n = p.size();
    auto at = [&](long k) { return closed ? p[(k + 2 * n) % n] : p[std::min((long)n - 1, std::max(0L, k))]; };
    auto slope = [&](long k) { Vec d = at(k + 1) - at(k - 1); double l = norm(d); return l > 1e-9 ? d * (1 / l) : Vec(); };
    Vec a = at(i), b = at(i + 1);
    double l = norm(b - a) / 3;
    h1 = a + slope(i) * l;
    h2 = b - slope(i + 1) * l;
}
static std::string curve(const Line &p, bool closed)   // p in page coordinates
{
    if (p.empty()) return "";
    auto pt = [](const Vec &v) { return mm(v.x) + " " + mm(v.y); };
    std::string d = "M" + pt(p[0]);
    if (p.size() == 2) return d + "L" + pt(p[1]);
    for (size_t i = 0; i + !closed < p.size(); i++) { Vec a, b; handles(p, closed, i, a, b); d += "C" + pt(a) + " " + pt(b) + " " + pt(p[(i + 1) % p.size()]); }
    return d + (closed ? "Z" : "");
}
static Line flattened(const Line &p, bool closed)
{
    Line out;
    for (size_t i = 0; i + !closed < p.size(); i++) {
        Vec a, b, c = p[i], d = p[(i + 1) % p.size()];
        handles(p, closed, i, a, b);
        for (int k = 0; k < 12; k++) { double t = k / 12.0, u = 1 - t; out.push_back(c * (u * u * u) + a * (3 * u * u * t) + b * (3 * u * t * t) + d * (t * t * t)); }
    }
    if (!closed && !p.empty()) out.push_back(p.back());
    return out;
}

// ---- symbols ----

// In a box from -0.5 to 0.5, y down. f: filled.
struct Symbol { const char *name, *en, *tr, *path; bool filled; };
static const Symbol symbols[] = {
    {"stalactite", "Stalactites", "Sarkıt", "M0 .5V-.05L-.35 -.5M0 -.05L.35 -.5", false},
    {"stalagmite", "Stalagmites", "Dikit", "M0 -.5V.05L-.35 .5M0 .05L.35 .5", false},
    {"column", "Column", "Sütun", "M0 -.18V.18L-.32 .5M0 .18L.32 .5M0 -.18L-.32 -.5M0 -.18L.32 -.5", false},
    {"flowstone", "Flowstone", "Akmataş", "M-.5 -.3Q-.33 0 -.17 -.3Q0 0 .17 -.3Q.33 0 .5 -.3M-.5 0Q-.33 .3 -.17 0Q0 .3 .17 0Q.33 .3 .5 0M-.33 .3Q-.17 .6 0 .3Q.17 .6 .33 .3", false},
    {"curtain", "Curtain", "Perde", "M-.5 -.4H.5M-.4 -.4Q-.2 0 -.35 .4M0 -.4Q.2 0 .05 .4M.4 -.4Q.6 0 .45 .4", false},
    {"straws", "Soda straws", "Makarna sarkıt", "M-.3 -.5V.3M0 -.5V.5M.3 -.5V.2M-.45 -.5H.45", false},
    {"gours", "Rimstone pools", "Traverten havuzu", "M-.5 -.2Q-.25 .1 0 -.2Q.25 .1 .5 -.2M-.5 .15Q-.25 .45 0 .15Q.25 .45 .5 .15", false},
    {"boulders", "Boulders", "Blok", "M-.5 .4L-.45 -.1L-.15 -.3L.1 0L.05 .4ZM.1 0L.25 -.45L.5 -.2L.45 .25L.05 .4", false},
    {"gravel", "Gravel", "Çakıl", "M-.35 -.25a.08 .06 0 1 0 .16 0a.08 .06 0 1 0 -.16 0M.1 -.3a.1 .07 0 1 0 .2 0a.1 .07 0 1 0 -.2 0M-.1 .05a.1 .07 0 1 0 .2 0a.1 .07 0 1 0 -.2 0M-.4 .3a.09 .07 0 1 0 .18 0a.09 .07 0 1 0 -.18 0M.2 .3a.08 .06 0 1 0 .16 0a.08 .06 0 1 0 -.16 0", false},
    {"clay", "Clay", "Kil", "M-.45 -.25H-.15M.1 -.25H.4M-.2 0H.15M-.45 .25H-.15M.1 .25H.4", false},
    {"water", "Water", "Su", "M-.5 -.15Q-.37 -.35 -.25 -.15T0 -.15T.25 -.15T.5 -.15M-.5 .15Q-.37 -.05 -.25 .15T0 .15T.25 .15T.5 .15", false},
    {"arrow", "Slope, downwards", "Eğim (aşağı)", "M0 -.5V.5M-.2 .2L0 .5L.2 .2", false},
    {"draught", "Air flow", "Hava akımı", "M0 .5V-.5M-.2 -.2L0 -.5L.2 -.2M-.2 .5L0 .3L.2 .5", false},
    {"entrance", "Entrance", "Giriş", "M-.4 .4L0 -.5L.4 .4Z", true},
    {"anchor", "Anchor", "Ankraj", "M-.4 0a.4 .4 0 1 0 .8 0a.4 .4 0 1 0 -.8 0M0 -.5V.5M-.5 0H.5", false},
    {"pit", "Pit", "Kuyu", "M-.5 0a.5 .5 0 1 0 1 0a.5 .5 0 1 0 -1 0M0 -.5V-.25M0 .5V.25M-.5 0H-.25M.5 0H.25M-.35 -.35L-.18 -.18M.35 -.35L.18 -.18M-.35 .35L-.18 .18M.35 .35L.18 .18", false},
    {"continues", "Goes on", "Devam ediyor", "M-.22 -.22Q-.22 -.5 .02 -.5Q.25 -.5 .25 -.25Q.25 -.08 .02 .05V.2M.02 .4V.46", false},
};

static std::string tagValue(const std::string &tag, const std::string &name)
{
    size_t i = tag.find(" " + name + "=");
    if (i == std::string::npos) i = tag.find("\n" + name + "=");
    if (i == std::string::npos) return "";
    i += name.size() + 2;
    char q = i < tag.size() ? tag[i] : 0;
    size_t j = q == '"' || q == '\'' ? tag.find(q, i + 1) : std::string::npos;
    return j == std::string::npos ? "" : tag.substr(i + 1, j - i - 1);
}

// A drawing file as a group whose content is centred and one unit in size.
static bool ownSymbol(const std::string &dir, const std::string &name, std::string &group, std::string &error)
{
    std::string s;
    if (dir.empty() || name.find('/') != std::string::npos || !slurp(dir + "/" + name + ".svg", s)) return false;
    size_t a = s.find("<svg"), b = a == std::string::npos ? a : s.find('>', a), e = s.rfind("</svg>");
    if (b == std::string::npos || e == std::string::npos || e < b) { error = dir + "/" + name + ".svg is not an SVG drawing"; return false; }
    const std::string tag = s.substr(a, b - a);
    double x = 0, y = 0, w = 0, h = 0;
    std::string box = tagValue(tag, "viewBox");
    for (char &ch : box) if (ch == ',') ch = ' ';
    if (sscanf(box.c_str(), "%lf %lf %lf %lf", &x, &y, &w, &h) != 4) { x = y = 0; w = atof(tagValue(tag, "width").c_str()); h = atof(tagValue(tag, "height").c_str()); }
    if (!(w > 0 && h > 0)) { error = dir + "/" + name + ".svg has no size (viewBox)"; return false; }
    std::string body = s.substr(b + 1, e - b - 1), spaces;
    for (size_t i = 0; (i = tag.find("xmlns:", i)) != std::string::npos; i++) {
        size_t q = tag.find('=', i), end = q == std::string::npos || q + 1 >= tag.size() ? std::string::npos : tag.find(tag[q + 1], q + 2);
        if (end == std::string::npos) break;
        spaces += " " + tag.substr(i, end + 1 - i);
    }
    // Names inside must not clash with those of other symbols.
    std::vector<std::string> ids;
    for (size_t i = 0; (i = body.find(" id=\"", i)) != std::string::npos; i++) { size_t q = body.find('"', i + 5); if (q != std::string::npos) ids.push_back(body.substr(i + 5, q - i - 5)); }
    auto all = [&](const std::string &from, const std::string &to) { for (size_t i = 0; (i = body.find(from, i)) != std::string::npos; i += to.size()) body.replace(i, from.size(), to); };
    for (auto &id : ids) { const std::string n = name + "-" + id; all(" id=\"" + id + "\"", " id=\"" + n + "\""); all("url(#" + id + ")", "url(#" + n + ")"); all("href=\"#" + id + "\"", "href=\"#" + n + "\""); }
    all("cls-", name + "-cls-");
    const std::string style = tagValue(tag, "style");
    group = "<g" + spaces + (style.empty() ? "" : " style=\"" + style + "\"") + " transform=\"scale(" + num(1 / std::max(w, h), 6) + ") translate(" + num(-x - w / 2, 3) + " " + num(-y - h / 2, 3) + ")\">" + body + "</g>";
    return true;
}

// ---- sketch ----

struct Item { std::string kind, name, words; Line p; bool closed = false; double size = 0, turn = 0; long line; };
struct Sketch {   // of one view
    std::vector<Item> items;
    std::string image;           // data URI
    double iw = 0, ih = 0;       // its size in sketch coordinates
    Vec px, py, po;              // where the picture goes: view = po + px * x + py * y
    double rms = -1;
};

static bool imageData(const std::string &path, std::string &uri, double &w, double &h)
{
    std::string s;
    if (!slurp(path, s) || s.size() < 32) return false;
    auto u = [&](size_t i) { return (unsigned)(unsigned char)s[i]; };
    const char *type = nullptr;
    if (!s.compare(1, 3, "PNG")) { type = "png"; w = u(16) << 24 | u(17) << 16 | u(18) << 8 | u(19); h = u(20) << 24 | u(21) << 16 | u(22) << 8 | u(23); }
    else if (u(0) == 0xFF && u(1) == 0xD8) {
        for (size_t i = 2; i + 9 < s.size() && u(i) == 0xFF;) {
            unsigned m = u(i + 1);
            if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) { h = u(i + 5) << 8 | u(i + 6); w = u(i + 7) << 8 | u(i + 8); type = "jpeg"; break; }
            i += 2 + (u(i + 2) << 8 | u(i + 3));
        }
    }
    if (!type || !(w > 0 && h > 0)) return false;
    static const char code[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    uri = std::string("data:image/") + type + ";base64,";
    for (size_t i = 0; i < s.size(); i += 3) {
        unsigned v = u(i) << 16 | (i + 1 < s.size() ? u(i + 1) << 8 : 0) | (i + 2 < s.size() ? u(i + 2) : 0);
        uri += code[v >> 18]; uri += code[v >> 12 & 63]; uri += i + 1 < s.size() ? code[v >> 6 & 63] : '='; uri += i + 2 < s.size() ? code[v & 63] : '=';
    }
    return true;
}

static const char *const lineKinds[] = {"wall", "presumed", "line", "contour", "ceiling", "step", "water", "block"};

// Reads the sketch file for one view and puts everything in view coordinates (metres).
static int readSketch(Command &c, const std::string &view, const Result &r, const Scene &sc, bool section, Sketch &sk)
{
    const std::string path = c.get("sketch");
    std::string all;
    if (!slurp(path, all)) return c.fail("cannot read " + path, FAILURE);
    std::istringstream file(all);
    std::string raw, current = "plan", imagePath;
    long n = 0;
    auto flat = [&](const Vec &v) { return section ? Vec(v.x, v.z) : Vec(v.x, v.y); };
    std::map<std::string, Vec> station;
    for (auto &kv : sc.at) station[text(stationName(r, kv.first))] = flat(kv.second);
    struct Pin { Vec s, v; };
    std::vector<Pin> pins;
    struct Loose { std::vector<bool> pixel; };
    std::vector<std::vector<bool>> pixel;
    int code = OK;
    auto bad = [&](const std::string &m) { code = c.fail(path + " line " + str(n) + ": " + m, USAGE_ERROR); };
    // "x,y" in sketch coordinates (y down) or "STATION:dx,dy" in metres from a station (dy up)
    auto point = [&](const std::string &w, Vec &v, bool &px) {
        size_t colon = w.rfind(':');
        std::string num = colon == std::string::npos ? w : w.substr(colon + 1);
        int used = 0;
        if (sscanf(num.c_str(), "%lf,%lf%n", &v.x, &v.y, &used) != 2 || used != (int)num.size()) return false;
        px = colon == std::string::npos;
        if (px) return true;
        auto it = station.find(w.substr(0, colon));
        if (it == station.end()) return false;
        v = it->second + Vec(v.x, v.y);
        return true;
    };
    while (code == OK && std::getline(file, raw)) {
        n++;
        std::istringstream in(raw);
        std::string kind, w;
        if (!(in >> kind) || kind[0] == '#') continue;
        if (kind == "view") { if (!(in >> current) || (current != "plan" && current != "section")) bad("view is plan or section"); continue; }
        if (current != view) continue;
        if (kind == "station") {
            std::string name;
            Pin p;
            if (!(in >> name >> w) || sscanf(w.c_str(), "%lf,%lf", &p.s.x, &p.s.y) != 2) { bad("expected: station NAME x,y"); break; }
            if (!station.count(name)) { bad("no station " + name); break; }
            p.s.y = -p.s.y;
            p.v = station[name];
            pins.push_back(p);
            continue;
        }
        if (kind == "image") {
            if (!(in >> imagePath)) { bad("expected: image FILE [WIDTHxHEIGHT]"); break; }
            if (imagePath[0] != '/') { size_t s = path.rfind('/'); if (s != std::string::npos) imagePath = path.substr(0, s + 1) + imagePath; }
            if (!imageData(imagePath, sk.image, sk.iw, sk.ih)) { bad("cannot read " + imagePath + " as PNG or JPEG"); break; }
            if (in >> w && sscanf(w.c_str(), "%lfx%lf", &sk.iw, &sk.ih) != 2) bad("the size is WIDTHxHEIGHT");
            continue;
        }
        Item it;
        it.kind = kind;
        it.line = n;
        std::vector<bool> px;
        auto take = [&](const std::string &s) { Vec v; bool p; if (!point(s, v, p)) { bad("\"" + s + "\" is not x,y or STATION:dx,dy with a known station"); return; } it.p.push_back(v); px.push_back(p); };
        bool isLine = false;
        for (const char *k : lineKinds) isLine |= kind == k;
        if (isLine) {
            while (code == OK && in >> w) { if (w == "closed") it.closed = true; else take(w); }
            if (code == OK && it.p.size() < (it.closed || kind == "water" || kind == "block" ? 3u : 2u)) bad(kind + " needs more points");
            if (kind == "water" || kind == "block") it.closed = true;
        }
        else if (kind == "symbol") {
            if (!(in >> it.name >> w)) { bad("expected: symbol NAME x,y [size=MM] [turn=DEG]"); break; }
            take(w);
            while (code == OK && in >> w) {
                if (!w.compare(0, 5, "size=")) it.size = atof(w.c_str() + 5);
                else if (!w.compare(0, 5, "turn=")) it.turn = atof(w.c_str() + 5);
                else if (w.find(',') != std::string::npos) take(w);   // more of the same
                else bad("unexpected " + w);
            }
        }
        else if (kind == "text") {
            if (!(in >> w)) { bad("expected: text x,y WORDS"); break; }
            take(w);
            std::getline(in, it.words);
            it.words = text(it.words.substr(std::min(it.words.size(), it.words.find_first_not_of(" \t"))));
            if (it.words.empty()) bad("the text is empty");
        }
        else {
            std::string m = "unknown word " + kind + "; choose from view station image symbol text";
            for (const char *k : lineKinds) m += std::string(" ") + k;
            bad(m);
        }
        sk.items.push_back(it);
        pixel.push_back(px);
    }
    if (code) return code;
    bool needs = !sk.image.empty();
    for (auto &v : pixel) for (bool b : v) needs |= b;
    if (!needs) return OK;
    if (pins.size() < 2) return c.fail(path + ": the " + view + " view needs at least two \"station NAME x,y\" lines to place the sketch", USAGE_ERROR);

    // Turn, scale and shift the sketch to fit the stations, then bend it by what is left over.
    Vec ms, mv;
    for (auto &p : pins) { ms = ms + p.s; mv = mv + p.v; }
    ms = ms * (1.0 / pins.size()); mv = mv * (1.0 / pins.size());
    double a = 0, b = 0, q = 0, spread = 0;
    for (auto &p : pins) { Vec s = p.s - ms, v = p.v - mv; a += s.x * v.x + s.y * v.y; b += s.x * v.y - s.y * v.x; q += dot(s, s); spread += dot(v, v); }
    if (q < 1e-9 || hypot(a, b) < 1e-9) return c.fail(path + ": the stations of the " + view + " view lie on one point", USAGE_ERROR);
    a /= q; b /= q;
    auto fit = [&](const Vec &s) { Vec d = s - ms; return mv + Vec(a * d.x - b * d.y, b * d.x + a * d.y); };
    double err = 0;
    for (auto &p : pins) { Vec d = p.v - fit(p.s); err += dot(d, d); }
    sk.rms = sqrt(err / pins.size());
    if (err > 0.15 * spread) c.out.diags.push_back({"warning", path, "The stations of the " + view + " sketch fit the survey badly (" + num(sk.rms, 1) + " m on average). Are names swapped, or is this another view or --section direction?", 0, 0});
    auto bend = [&](const Vec &s) {
        Vec sum;
        double total = 0;
        for (auto &p : pins) { Vec d = s - p.s; double w = 1 / (dot(d, d) + 1e-6); sum = sum + (p.v - fit(p.s)) * w; total += w; }
        return fit(s) + sum * (1 / total);
    };
    for (size_t i = 0; i < sk.items.size(); i++) for (size_t k = 0; k < sk.items[i].p.size(); k++) if (pixel[i][k]) sk.items[i].p[k] = bend(Vec(sk.items[i].p[k].x, -sk.items[i].p[k].y));
    sk.po = fit(Vec(0, 0));
    sk.px = fit(Vec(1, 0)) - sk.po;
    sk.py = fit(Vec(0, -1)) - sk.po;
    return OK;
}

// ---- sheet ----

struct View {
    std::string id, title;
    bool section = false;
    Scene sc;
    std::vector<Line> walls;
    Sketch sk;
    Vec lo, hi;      // extent in metres
    double x = 0, y = 0, w = 0, h = 0;   // panel on the page
};

struct Paper { const char *name; double w, h; };
static const Paper papers[] = {{"A5", 210, 148}, {"A4", 297, 210}, {"A3", 420, 297}, {"A2", 594, 420}, {"A1", 841, 594}, {"A0", 1189, 841}};
static const double MARGIN = 10, HEAD = 18, FOOT = 40, GAP = 6, PAD = 14;

// Places the panels; false if they do not fit at 1:n.
static bool arrange(std::vector<View> &v, double W, double H, double n)
{
    const double k = 1000 / n, aw = W - 2 * MARGIN, ah = H - 2 * MARGIN - HEAD - FOOT;
    auto need = [&](const View &p, double &w, double &h) { w = (p.hi.x - p.lo.x) * k + 2 * PAD; h = (p.hi.y - p.lo.y) * k + 2 * PAD + 4; };
    for (bool beside : {true, false}) {
        double sum = GAP * (v.size() - 1), most = 0;
        for (auto &p : v) { double w, h; need(p, w, h); sum += beside ? w : h; most = std::max(most, beside ? h : w); }
        const double room = beside ? aw : ah, other = beside ? ah : aw;
        if (sum > room || most > other) continue;
        const double extra = (room - sum) / v.size();
        double at = beside ? MARGIN : MARGIN + HEAD;
        for (auto &p : v) {
            double w, h;
            need(p, w, h);
            if (beside) { p.x = at; p.y = MARGIN + HEAD; p.w = w + extra; p.h = ah; at += p.w + GAP; }
            else { p.x = MARGIN; p.y = at; p.w = aw; p.h = h + extra; at += p.h + GAP; }
        }
        return true;
    }
    return false;
}

static double niceStep(double least) { for (double p = 0.01;; p *= 10) for (double m : {1, 2, 5}) if (p * m >= least * 0.999) return p * m; }
static std::string plain(double v) { char b[40]; snprintf(b, sizeof(b), "%g", v); return b; }
static double textWidth(const std::string &s, double size) { double n = 0; for (unsigned char ch : s) n += (ch & 0xC0) != 0x80; return n * size * 0.56; }

struct Svg {
    std::string s;
    int depth = 1;
    void add(const std::string &l) { s += std::string(depth * 2, ' ') + l + "\n"; }
    void open(const std::string &id, const std::string &label, const std::string &more = "")
    {
        add("<g id=\"" + id + "\" inkscape:groupmode=\"layer\" inkscape:label=\"" + xml(label) + "\" serif:id=\"" + xml(label) + "\"" + more + ">");
        depth++;
    }
    void close() { depth--; add("</g>"); }
    void write(double x, double y, double size, const std::string &t, const std::string &more = "") { add("<text x=\"" + mm(x) + "\" y=\"" + mm(y) + "\" font-size=\"" + mm(size) + "\"" + more + ">" + xml(t) + "</text>"); }
    void line(double x1, double y1, double x2, double y2, const std::string &more = "") { add("<line x1=\"" + mm(x1) + "\" y1=\"" + mm(y1) + "\" x2=\"" + mm(x2) + "\" y2=\"" + mm(y2) + "\"" + more + "/>"); }
};

int cmdMap(Command &c)
{
    const std::string path = c.arg(1);
    if (!isDrawing(path) && (path.size() < 5 || strcasecmp(path.c_str() + path.size() - 4, ".svg"))) return c.fail("the output is an .svg, .pdf, .png, .eps or .emf file", USAGE_ERROR);
    for (const char *o : {"dpi", "tile", "overlap"}) if (c.has(o) && !isDrawing(path)) return c.fail(std::string("--") + o + " does not apply to .svg", USAGE_ERROR);
    struct stat st;
    if (!stat(path.c_str(), &st) && !c.has("force")) return c.fail(path + " exists; add --force to replace it", FAILURE);
    const std::string lang = c.get("lang", "en");
    if (lang != "en" && lang != "tr") return c.fail("--lang is en or tr", USAGE_ERROR);
    const bool tr = lang == "tr";
    auto word = [&](const char *en, const char *t) { return std::string(tr ? t : en); };
    double scale = 0, pw = 0, ph = 0;
    if (c.has("scale")) {
        std::string s = c.get("scale");
        if (!s.compare(0, 2, "1:")) s.erase(0, 2);
        scale = atof(s.c_str());
        if (!(scale >= 1 && scale <= 1e6)) return c.fail("--scale is 1:N, for example 1:200", USAGE_ERROR);
    }
    bool portrait = false;
    if (c.has("page")) {
        std::string s = c.get("page");
        size_t dash = s.find('-');
        if (dash != std::string::npos) { std::string o = s.substr(dash + 1); if (o != "portrait" && o != "landscape") return c.fail("--page is A0 to A5, with -portrait if wanted, or WxH in mm", USAGE_ERROR); portrait = o == "portrait"; s.resize(dash); }
        for (auto &p : papers) if (!strcasecmp(p.name, s.c_str())) { pw = p.w; ph = p.h; }
        if (!pw && sscanf(s.c_str(), "%lfx%lf", &pw, &ph) != 2) return c.fail("--page is A0 to A5, with -portrait if wanted, or WxH in mm", USAGE_ERROR);
        if (portrait) std::swap(pw, ph);
        if (!(pw >= 100 && ph >= 100 && pw <= 5000 && ph <= 5000)) return c.fail("the page must be between 100 and 5000 mm on each side", USAGE_ERROR);
    }

    CompileOptions co;
    Result r;
    int code = c.loadProjectArg();
    if (code || (code = c.compile(co, r))) return code;
    const int comp = (int)c.number("component", 1);
    if (comp < 1 || comp > (int)r.components.size()) return c.fail("There is no component " + c.get("component", "1"), NOT_FOUND);
    if (r.components.size() > 1) c.out.diags.push_back({"info", "", "Only component " + str(comp) + " of " + str((long)r.components.size()) + " is on the sheet (see --component)", 0, 0});

    // Views
    std::vector<View> views;
    std::string list = c.get("views", "plan,section");
    if (list != "plan,section" && list != "plan" && list != "section" && list != "section,plan") return c.fail("--views is plan,section or one of them", USAGE_ERROR);
    if (list == "section" ? false : true) { View v; v.id = "plan"; v.title = word("Plan", "Plan"); v.sc = makeScene(r, comp, 90, 0); views.push_back(std::move(v)); }
    if (list != "plan") {
        View v;
        v.id = "section";
        v.section = true;
        const std::string dir = c.get("section");
        if (dir == "unrolled") {
            long start = highestStation(r, comp);
            if (c.has("start")) {
                start = 0;
                for (auto &s : r.stations) if (s.component == comp && text(stationName(r, s.id)) == c.get("start")) start = s.id;
                if (!start) return c.fail("no station " + c.get("start") + " in this component", NOT_FOUND);
            }
            v.sc = makeScene(r, comp, 90, start);
            v.title = word("Unrolled section from ", "Açılmış kesit, başlangıç: ") + text(stationName(r, start));
        }
        else {
            char *e = nullptr;
            double az = dir.empty() ? round(mainAzimuth(r, comp)) : strtod(dir.c_str(), &e);
            if (!dir.empty() && (*e || az < 0 || az > 360)) return c.fail("--section is a direction in degrees, or unrolled", USAGE_ERROR);
            v.sc = makeScene(r, comp, az, 0);
            static const char *const en[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"}, *const t[] = {"K", "KD", "D", "GD", "G", "GB", "B", "KB"};
            const int to = (int)lround(az / 45) & 7;
            v.title = word("Projected section ", "İzdüşüm kesit ") + (tr ? t : en)[(to + 4) & 7] + "–" + (tr ? t : en)[to] + " (" + plain(fmod(az, 360)) + "°)";
        }
        views.push_back(std::move(v));
    }
    if (c.has("start") && c.get("section") != "unrolled") return c.fail("--start goes with --section unrolled", USAGE_ERROR);
    bool noLruds = !views[0].sc.measured;
    if (noLruds) c.out.diags.push_back({"warning", "", "No passage dimensions (LRUD) or wall shots: the sheet shows the centreline without an estimated outline", 0, 0});
    bool sketchWalls = false;
    for (auto &v : views) {
        auto flat = [&](const Vec &p) { return v.section ? Vec(p.x, p.z) : Vec(p.x, p.y); };
        v.lo = Vec(1e18, 1e18); v.hi = Vec(-1e18, -1e18);
        auto grow = [&](const Vec &p) { v.lo = Vec(std::min(v.lo.x, p.x), std::min(v.lo.y, p.y)); v.hi = Vec(std::max(v.hi.x, p.x), std::max(v.hi.y, p.y)); };
        for (auto &kv : v.sc.at) grow(flat(kv.second));
        for (auto &l : v.sc.legs) { grow(flat(l.a)); grow(flat(l.b)); }
        for (auto &s : v.sc.splays) grow(flat(s.b));
        if (!noLruds && !c.has("no-walls")) {
            Field f;
            const double size = std::max(v.hi.x - v.lo.x, v.hi.y - v.lo.y);
            f.build(v.sc.tubes, std::min(1.0, std::max(0.05, size / 250)));
            v.walls = f.outline(v.section ? 1 : 2, std::max(size / 1500, 0.02));
            for (auto &l : v.walls) for (auto &p : l) grow(p);
        }
        if (c.has("sketch")) {
            if ((code = readSketch(c, v.id, r, v.sc, v.section, v.sk))) return code;
            for (auto &i : v.sk.items) { for (auto &p : i.p) grow(p); sketchWalls |= i.kind == "wall"; }
            if (v.sk.rms >= 0) c.out.summary.push_back({v.id == "plan" ? "plan_sketch_misfit_m" : "section_sketch_misfit_m", num(v.sk.rms, 2)});
        }
    }

    // Scale and page
    static const double scales[] = {10, 20, 25, 50, 100, 200, 250, 500, 1000, 2000, 2500, 5000, 10000, 20000, 25000, 50000, 100000};
    auto largest = [&](double w, double h) { for (double s : scales) if (arrange(views, w, h, s)) return s; return 0.0; };
    if (!pw && scale) {
        for (auto &p : papers) if (!pw) { if (arrange(views, p.w, p.h, scale)) { pw = p.w; ph = p.h; } else if (arrange(views, p.h, p.w, scale)) { pw = p.h; ph = p.w; } }
        if (!pw) return c.fail("the drawing is larger than A0 at 1:" + plain(scale) + "; use a smaller scale, --views plan, or --page WxH in mm", USAGE_ERROR);
    }
    else if (!pw) {
        const double a = largest(420, 297), b = largest(297, 420);
        const bool up = b && (!a || b < a);
        pw = up ? 297 : 420; ph = up ? 420 : 297; scale = up ? b : a;
        for (bool tall : {false, true}) if (scale && pw > 210 && ph > 210 && arrange(views, tall ? 210 : 297, tall ? 297 : 210, scale)) { pw = tall ? 210 : 297; ph = tall ? 297 : 210; }
    }
    else if (!scale) scale = largest(pw, ph);
    if (!scale || !arrange(views, pw, ph, scale)) {
        const double s = largest(pw, ph);
        return c.fail("the drawing does not fit the page" + (s ? "; the largest scale that fits is 1:" + plain(s) : std::string()), USAGE_ERROR);
    }
    const double k = 1000 / scale;
    const double grid = c.has("grid") ? c.number("grid", 0) : niceStep(18 / k);
    if (!(grid * k >= 2)) return c.fail("--grid must be at least " + plain(niceStep(2 / k)) + " m at this scale", USAGE_ERROR);

    const long top = highestStation(r, comp);
    double topUp = 0, low = 1e18;
    long zero = top;
    if (c.has("zero")) {
        zero = 0;
        for (auto &s : r.stations) if (s.component == comp && text(stationName(r, s.id)) == c.get("zero")) zero = s.id;
        if (!zero) return c.fail("no station " + c.get("zero") + " in this component", NOT_FOUND);
    }
    double highest = -1e18;
    for (auto &s : r.stations) if (s.component == comp) { if (s.id == zero) topUp = s.u; low = std::min(low, s.u); highest = std::max(highest, s.u); }
    std::map<long, std::string> notes;
    for (auto &n : r.notes) { auto &t = notes[n.station]; t += (t.empty() ? "" : "; ") + text(n.text); }

    Svg o;
    const std::string title = c.get("title", text(c.branch->title));
    o.s = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" "
          "xmlns:inkscape=\"http://www.inkscape.org/namespaces/inkscape\" xmlns:serif=\"http://www.serif.com/\" width=\"" + mm(pw) + "mm\" height=\"" + mm(ph) +
          "mm\" viewBox=\"0 0 " + mm(pw) + " " + mm(ph) + "\" font-family=\"Arial, Helvetica, sans-serif\" fill=\"#1a1a1a\">\n  <title>" + xml(title) + "</title>\n";
    o.open("page", word("Page", "Sayfa"));
    o.add("<rect width=\"" + mm(pw) + "\" height=\"" + mm(ph) + "\" fill=\"#ffffff\"/>");
    o.close();

    long omitted = 0;
    std::map<std::string, std::string> used;   // symbols on the sheet -> how to draw them
    std::map<std::string, bool> lines;         // line kinds on the sheet
    const std::string dir = c.get("symbols");
    std::string symbolError, missing;
    auto drawing = [&](const std::string &name) -> const std::string & {
        auto it = used.find(name);
        if (it != used.end()) return it->second;
        std::string g;
        if (!ownSymbol(dir, name, g, symbolError))
            for (auto &s : symbols) if (name == s.name) g = std::string("<path d=\"") + s.path + "\" " + (s.filled ? "" : "fill=\"none\" stroke=\"#1a1a1a\" stroke-linecap=\"round\" stroke-linejoin=\"round\" stroke-width=\"@\"") + "/>";
        if (g.empty() && missing.empty()) missing = name;
        return used[name] = g;
    };
    auto place = [&](const std::string &name, double x, double y, double size, double turn) {
        std::string g = drawing(name);
        size_t at = g.find("stroke-width=\"@\"");
        if (at != std::string::npos) g.replace(at + 14, 1, num(0.25 / size, 4));
        o.add("<g transform=\"translate(" + mm(x) + " " + mm(y) + ")" + (turn ? " rotate(" + mm(turn) + ")" : "") + " scale(" + num(size, 4) + ")\">" + g + "</g>");
    };

    for (auto &v : views) {
        // Centre the drawing in its panel, below the panel title.
        const double ox = v.x + v.w / 2 - (v.lo.x + v.hi.x) / 2 * k, oy = v.y + 4 + (v.h - 4) / 2 + (v.lo.y + v.hi.y) / 2 * k;
        auto on = [&](const Vec &p) { return Vec(ox + p.x * k, oy - p.y * k); };
        auto flat = [&](const Vec &p) { return v.section ? Vec(p.x, p.z) : Vec(p.x, p.y); };
        auto path = [&](const Line &l, bool closed) { Line q; for (auto &p : l) q.push_back(on(p)); return curve(q, closed); };
        const std::string clip = v.id + "-frame";
        o.open(v.id, v.title);
        o.add("<defs><clipPath id=\"" + clip + "\"><rect x=\"" + mm(v.x) + "\" y=\"" + mm(v.y) + "\" width=\"" + mm(v.w) + "\" height=\"" + mm(v.h) + "\"/></clipPath></defs>");

        o.open(v.id + "-grid", word("Grid", "Izgara"), " stroke=\"#d5d5d5\" stroke-width=\"0.12\" fill=\"none\"");
        std::string numbers;
        const double x0 = (v.x - ox) / k, x1 = (v.x + v.w - ox) / k, y0 = (oy - v.y - v.h) / k, y1 = (oy - v.y) / k;
        const double base = v.section ? topUp : 0;   // heights count from the zero station
        Svg g;
        g.depth = 4;
        for (double i = ceil(x0 / grid); i * grid <= x1; i++) { double x = ox + i * grid * k; o.line(x, v.y, x, v.y + v.h); if (x > v.x + 12 && x < v.x + v.w - 4) g.write(x, v.y + v.h - 1.2, 1.9, plain(i * grid), " text-anchor=\"middle\""); }
        for (double i = ceil((y0 - base) / grid); i * grid + base <= y1; i++) { double y = oy - (i * grid + base) * k; o.line(v.x, y, v.x + v.w, y); if (y > v.y + 9 && y < v.y + v.h - 5) g.write(v.x + 1, y - 0.5, 1.9, plain(i * grid) + (v.section ? " m" : "")); }
        o.add("<rect x=\"" + mm(v.x) + "\" y=\"" + mm(v.y) + "\" width=\"" + mm(v.w) + "\" height=\"" + mm(v.h) + "\" stroke=\"#1a1a1a\" stroke-width=\"0.25\"/>");
        o.add("<g fill=\"#8a8a8a\" stroke=\"none\">");
        o.s += g.s;
        o.add("</g>");
        o.close();

        if (!v.sk.image.empty()) {   // a picture has y down; so has the page
            Vec a = on(v.sk.po), dx = v.sk.px * k, dy = v.sk.py * k;
            o.open(v.id + "-photo", word("Sketch photo", "Kroki fotoğrafı"), " opacity=\"0.35\" clip-path=\"url(#" + clip + ")\"");
            o.add("<image width=\"" + mm(v.sk.iw) + "\" height=\"" + mm(v.sk.ih) + "\" preserveAspectRatio=\"none\" transform=\"matrix(" + num(dx.x, 6) + " " + num(-dx.y, 6) + " " + num(dy.x, 6) + " " + num(-dy.y, 6) + " " + num(a.x) + " " + num(a.y) + ")\" xlink:href=\"" + v.sk.image + "\"/>");
            o.close();
        }
        bool drawn = false;
        for (auto &i : v.sk.items) drawn |= i.kind == "wall";
        if (!v.walls.empty()) {
            std::string d;
            for (auto &l : v.walls) d += path(l, true);
            o.open(v.id + "-outline", word("Outline from LRUD", "LRUD duvar tahmini"));
            o.add("<path d=\"" + d + "\" fill-rule=\"evenodd\" " + (drawn ? "fill=\"none\" stroke=\"#9a9a9a\" stroke-width=\"0.2\" stroke-dasharray=\"1.2 0.8\"/>" : "fill=\"#f1ede3\" stroke=\"#1a1a1a\" stroke-width=\"0.5\" stroke-linejoin=\"round\"/>"));
            o.close();
            lines[drawn ? "estimate" : "outline"] = true;
        }
        if (!v.sk.items.empty()) {
            o.open(v.id + "-sketch", word("Sketch", "Kroki çizimi"), " fill=\"none\" stroke=\"#1a1a1a\" stroke-width=\"0.2\" stroke-linecap=\"round\" stroke-linejoin=\"round\"");
            for (auto &i : v.sk.items) if (i.kind == "water" || i.kind == "block") { o.add("<path d=\"" + path(i.p, true) + "\" " + (i.kind == "water" ? "fill=\"#cfe3f1\" stroke=\"#3b7ba8\"" : "fill=\"#ffffff\"") + "/>"); lines[i.kind] = true; }
            for (auto &i : v.sk.items) {
                if (i.kind == "symbol" || i.kind == "text" || i.kind == "water" || i.kind == "block") continue;
                const char *style = i.kind == "wall" ? " stroke-width=\"0.5\"" : i.kind == "presumed" ? " stroke-width=\"0.5\" stroke-dasharray=\"2 1.2\"" : i.kind == "contour" ? " stroke=\"#8a6d3b\" stroke-width=\"0.15\"" :
                                    i.kind == "ceiling" ? " stroke-dasharray=\"0.1 0.8\" stroke-width=\"0.3\"" : "";
                o.add("<path d=\"" + path(i.p, i.closed) + "\"" + style + "/>");
                lines[i.kind] = true;
                if (i.kind != "step") continue;
                Line q;   // ticks to the right of the drawing direction: the low side
                for (auto &p : i.p) q.push_back(on(p));
                q = flattened(q, i.closed);
                std::string d;
                double run = 0.5;
                for (size_t n = 1; n < q.size(); n++) {
                    Vec e = q[n] - q[n - 1];
                    double l = norm(e);
                    if (l < 1e-9) continue;
                    for (; run <= l; run += 1.6) { Vec p = q[n - 1] + e * (run / l); d += "M" + mm(p.x) + " " + mm(p.y) + "l" + mm(-e.y / l * 1.3) + " " + mm(e.x / l * 1.3); }
                    run -= l;
                }
                if (!d.empty()) o.add("<path d=\"" + d + "\"/>");
            }
            o.close();
        }
        o.open(v.id + "-lrud", word("Measured LRUD", "Ölçülen LRUD"), " stroke=\"#3a9a8f\" stroke-width=\"0.15\" fill=\"none\"");
        for (auto &l : v.sc.cuts) { Vec a = on(flat(v.section ? l.down : l.left)), b = on(flat(v.section ? l.up : l.right)); if (norm(b - a) > 0.05) o.line(a.x, a.y, b.x, b.y); }
        o.close();
        o.open(v.id + "-centreline", word("Centreline", "Poligon hattı"), " stroke=\"#c0392b\" stroke-width=\"0.25\" fill=\"none\"");
        for (auto &l : v.sc.legs) { Vec a = on(flat(l.a)), b = on(flat(l.b)); o.line(a.x, a.y, b.x, b.y); }
        for (auto &l : v.sc.splays) { Vec a = on(flat(l.a)), b = on(flat(l.b)); o.line(a.x, a.y, b.x, b.y, " stroke=\"#6c5aa8\" stroke-dasharray=\"0.8 0.6\""); lines["splay"] = true; }
        o.close();
        o.open(v.id + "-stations", word("Stations", "İstasyonlar"), " fill=\"#c0392b\" stroke=\"#ffffff\" stroke-width=\"0.12\"");
        for (auto &kv : v.sc.at) { Vec p = on(flat(kv.second)); o.add("<circle cx=\"" + mm(p.x) + "\" cy=\"" + mm(p.y) + "\" r=\"0.6\"/>"); }
        o.close();

        o.open(v.id + "-symbols", word("Symbols", "Semboller"));
        struct Box { double x0, y0, x1, y1; };
        std::vector<Box> taken;
        auto hits = [&](const Box &a) { int n = 0; for (auto &b : taken) n += a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1; return n; };
        for (auto &i : v.sk.items) if (i.kind == "symbol") for (auto &q : i.p) {
            Vec p = on(q);
            const double z = i.size > 0 ? i.size : 4;
            place(i.name, p.x, p.y, z, i.turn);
            taken.push_back({p.x - z / 2, p.y - z / 2, p.x + z / 2, p.y + z / 2});
        }
        o.close();

        // Names and depths, where there is room.
        o.open(v.id + "-labels", word("Station labels", "İstasyon etiketleri"));
        for (auto &i : v.sk.items) if (i.kind == "text") { Vec p = on(i.p[0]); double w = textWidth(i.words, 2.6); taken.push_back({p.x - w / 2, p.y - 2.6, p.x + w / 2, p.y + 0.8}); }
        for (auto &kv : v.sc.at) { Vec p = on(flat(kv.second)); taken.push_back({p.x - 0.6, p.y - 0.6, p.x + 0.6, p.y + 0.6}); }
        std::vector<Vec> ink;
        for (auto &l : v.sc.legs) { Vec a = on(flat(l.a)), b = on(flat(l.b)); int n = std::min(200, (int)norm(b - a) + 1); for (int i = 0; i <= n; i++) ink.push_back(a + (b - a) * ((double)i / n)); }
        for (auto &l : v.sc.cuts) { Vec a = on(flat(v.section ? l.down : l.left)), b = on(flat(v.section ? l.up : l.right)); int n = std::min(200, (int)norm(b - a) + 1); for (int i = 0; i <= n; i++) ink.push_back(a + (b - a) * ((double)i / n)); }
        auto trace = [&](const Line &l, bool closed) { Line q; for (auto &p : l) q.push_back(on(p)); Vec last(-1e9, 0); for (auto &p : flattened(q, closed)) if (norm(p - last) > 0.8) { ink.push_back(p); last = p; } };
        for (auto &l : v.walls) trace(l, true);
        for (auto &i : v.sk.items) if (i.kind != "symbol" && i.kind != "text") trace(i.p, i.closed);
        for (auto &kv : v.sc.at) {
            Vec p = on(flat(kv.second));
            double up = 0;
            for (auto &s : r.stations) if (s.id == kv.first) up = s.u;
            const std::string name = text(stationName(r, kv.first)), depth = num(up - topUp, 1), note = notes.count(kv.first) ? notes[kv.first] : "";
            const double w1 = textWidth(name, 2.3) + 0.8 + textWidth(depth, 1.8), w = std::max(w1, textWidth(note, 1.8)), h = note.empty() ? 2.4 : 4.6;
            double best = 1e9, bx = 0, by = 0;
            for (double far_ : {1.2, 5.0, 10.0}) for (int a = 0; a < 8; a++) {
                static const double ux[] = {1, 1, 1, 0, -1, -1, -1, 0}, uy[] = {0, -1, 1, -1, 0, -1, 1, 1};
                const double f = (ux[a] && uy[a] ? 0.8 : 1) * far_;
                double x = p.x + ux[a] * f - (ux[a] < 0 ? w : ux[a] ? 0 : w / 2), y = p.y + uy[a] * f - (uy[a] < 0 ? h : uy[a] ? 0 : h / 2);
                Box b{x, y, x + w, y + h};
                if (x < v.x + 1 || y < v.y + 7 || x + w > v.x + v.w - 1 || y + h > v.y + v.h - 4 || hits(b)) continue;
                double score = far_ * 0.6 + a * 0.05;
                for (auto &q : ink) score += q.x > b.x0 - 0.3 && q.x < b.x1 + 0.3 && q.y > b.y0 - 0.3 && q.y < b.y1 + 0.3;
                if (score < best) { best = score; bx = x; by = y; }
            }
            if (best > 1e8) { omitted++; continue; }
            taken.push_back({bx, by, bx + w, by + h});
            const double nx = std::min(bx + w, std::max(bx, p.x)), ny = std::min(by + h, std::max(by, p.y));
            if (hypot(nx - p.x, ny - p.y) > 2.5) o.line(p.x, p.y, nx, ny, " stroke=\"#9a9a9a\" stroke-width=\"0.12\"");
            o.add("<text x=\"" + mm(bx) + "\" y=\"" + mm(by + 2) + "\" font-size=\"2.3\" font-weight=\"bold\">" + xml(name) + " <tspan font-size=\"1.8\" font-weight=\"normal\" fill=\"#666666\">" + depth + "</tspan></text>");
            if (!note.empty()) o.write(bx, by + 4.1, 1.8, note, " font-style=\"italic\"");
        }
        o.close();
        bool texts = false;
        for (auto &i : v.sk.items) texts |= i.kind == "text";
        if (texts) {
            o.open(v.id + "-texts", word("Texts", "Yazılar"), " text-anchor=\"middle\"");
            for (auto &i : v.sk.items) if (i.kind == "text") { Vec p = on(i.p[0]); o.write(p.x, p.y, 2.6, i.words); }
            o.close();
        }
        o.write(v.x + 2, v.y + 5, 3.2, v.title, " font-weight=\"bold\"");
        if (!v.section) {
            const double nx = v.x + v.w - 8, ny = v.y + 5;
            o.open("north", word("North arrow", "Kuzey oku"));
            o.add("<path d=\"M" + mm(nx) + " " + mm(ny) + "l2.6 9l-2.6 -2l-2.6 2z\"/>");
            o.write(nx, ny + 12.5, 3.2, word("N", "K"), " text-anchor=\"middle\" font-weight=\"bold\"");
            o.close();
        }
        o.close();
    }
    if (!symbolError.empty()) return c.fail(symbolError, USAGE_ERROR);
    if (!missing.empty()) {
        std::string m = "no symbol " + missing + (dir.empty() ? "" : " in " + dir) + "; built in are:";
        for (auto &s : symbols) m += std::string(" ") + s.name;
        return c.fail(m, NOT_FOUND);
    }

    // Title block
    const double fy = ph - MARGIN - FOOT + GAP, fh = FOOT - GAP, third = (pw - 2 * MARGIN) / 3;
    o.open("title-block", word("Title block", "Künye"));
    o.write(MARGIN, MARGIN + 7, 7, title, " font-weight=\"bold\"");
    std::string under = c.get("place");
    for (auto &p : {c.get("date"), c.get("team")}) if (!p.empty()) under += (under.empty() ? "" : "  ·  ") + p;
    if (!under.empty()) o.write(MARGIN, MARGIN + 12.5, 3.2, under, " fill=\"#555555\"");
    o.add("<rect x=\"" + mm(MARGIN) + "\" y=\"" + mm(fy) + "\" width=\"" + mm(pw - 2 * MARGIN) + "\" height=\"" + mm(fh) + "\" fill=\"none\" stroke=\"#1a1a1a\" stroke-width=\"0.25\"/>");
    double bar = niceStep(8 / k);   // five parts
    const double bx = MARGIN + 5, by = fy + 14, part = bar * k;
    o.write(bx, fy + 7, 3.2, word("Scale 1:", "Ölçek 1:") + plain(scale), " font-weight=\"bold\"");
    const int parts = std::max(2, std::min(5, (int)((third - 14) / part)));
    for (int i = 0; i < parts; i++) o.add("<rect x=\"" + mm(bx + i * part) + "\" y=\"" + mm(by) + "\" width=\"" + mm(part) + "\" height=\"1.8\" stroke=\"#1a1a1a\" stroke-width=\"0.2\" fill=\"" + (i % 2 ? "#ffffff" : "#1a1a1a") + "\"/>");
    for (int i = 0; i <= parts; i++) o.write(bx + i * part, by + 5, 2.2, plain(i * bar) + (i == parts ? " m" : ""), " text-anchor=\"middle\"");
    o.write(bx, by + 10.5, 2, word("Right at this paper size only: ", "Yalnızca bu sayfa boyutunda doğru: ") + mm(pw) + " x " + mm(ph) + " mm", " fill=\"#777777\"");

    struct Fact { std::string k, v; };
    const Component &cp = r.components[comp - 1];
    std::vector<Fact> facts{{word("Length", "Uzunluk"), num(cp.length, 1) + " m"}, {word("Vertical extent", "Düşey fark"), num(highest - low, 1) + " m" + (zero == top ? "" : " (+" + num(highest - topUp, 1) + " / " + num(low - topUp, 1) + ")") + ", " + text(stationName(r, zero)) + " = 0"},
                            {word("Stations", "İstasyon"), str((long)views[0].sc.at.size())}};
    if (!r.datum.empty() && cp.fixed) facts.push_back({word("Datum", "Datum"), r.datum + ", UTM " + str(abs(r.zone)) + (r.zone < 0 ? "S" : "N")});
    for (auto &f : {Fact{word("Surveyors", "Ölçenler"), c.get("team")}, Fact{word("Date", "Tarih"), c.get("date")}, Fact{word("Place", "Yer"), c.get("place")}}) if (!f.v.empty()) facts.push_back(f);
    double ty = fy + 6;
    const double fx = MARGIN + 2 * third + 4;
    for (auto &f : facts) { o.write(fx, ty, 2.4, f.k, " fill=\"#777777\""); o.write(fx + 24, ty, 2.4, f.v); ty += 4.1; }
    o.close();

    o.open("legend", word("Legend", "Lejant"));
    struct Key { const char *kind, *en, *tr, *draw; };
    static const Key keys[] = {
        {"outline", "Walls, estimated from LRUD", "Duvar (LRUD'dan tahmin)", "stroke=\"#1a1a1a\" stroke-width=\"0.5\""}, {"wall", "Walls", "Duvar", "stroke=\"#1a1a1a\" stroke-width=\"0.5\""},
        {"presumed", "Presumed walls", "Tahmini duvar", "stroke=\"#1a1a1a\" stroke-width=\"0.5\" stroke-dasharray=\"2 1.2\""}, {"estimate", "Outline from LRUD", "LRUD duvar tahmini", "stroke=\"#9a9a9a\" stroke-width=\"0.2\" stroke-dasharray=\"1.2 0.8\""},
        {"step", "Step, ticks on the low side", "Basamak (çentik alçak tarafta)", "stroke=\"#1a1a1a\" stroke-width=\"0.2\""}, {"ceiling", "Ceiling step", "Tavan basamağı", "stroke=\"#1a1a1a\" stroke-width=\"0.3\" stroke-dasharray=\"0.1 0.8\" stroke-linecap=\"round\""},
        {"contour", "Contour", "Eş yükselti", "stroke=\"#8a6d3b\" stroke-width=\"0.15\""}, {"water", "Water", "Su", "stroke=\"#3b7ba8\" stroke-width=\"1.6\" opacity=\"0.4\""},
        {"splay", "Wall shot", "Duvar atışı", "stroke=\"#6c5aa8\" stroke-width=\"0.25\" stroke-dasharray=\"0.8 0.6\""}};
    double lx = MARGIN + third + 2, ly = fy + 6;
    auto entry = [&](const std::string &label) { o.write(lx + 10, ly + 0.8, 2.3, label); ly += 4.6; if (ly > fy + fh - 2) { ly = fy + 6; lx += third / 2; } };
    o.line(lx, ly, lx + 8, ly, " stroke=\"#c0392b\" stroke-width=\"0.25\"");
    o.add("<circle cx=\"" + mm(lx + 4) + "\" cy=\"" + mm(ly) + "\" r=\"0.6\" fill=\"#c0392b\"/>");
    entry(word("Survey shots and stations", "Ölçüm hattı ve istasyonlar"));
    for (auto &e : keys) if (lines.count(e.kind)) {
        o.line(lx, ly, lx + 8, ly, std::string(" ") + e.draw);
        if (!strcmp(e.kind, "step")) for (int i = 0; i < 5; i++) o.line(lx + 0.8 + i * 1.6, ly, lx + 0.8 + i * 1.6, ly + 1.3, " stroke=\"#1a1a1a\" stroke-width=\"0.2\"");
        entry(word(e.en, e.tr));
    }
    for (auto &kv : std::map<std::string, std::string>(used)) {
        std::string label = kv.first;
        for (auto &s : symbols) if (kv.first == s.name) label = word(s.en, s.tr);
        place(kv.first, lx + 4, ly, 3.4, 0);
        entry(label);
    }
    o.close();
    o.s += "</svg>\n";

    if (isDrawing(path)) {
        int code = writeDrawing(c, o.s, "", path);
        if (code) return code;
    }
    else {
        FILE *f = fopen(path.c_str(), "wb");
        if (!f) return c.fail("cannot create " + path, FAILURE);
        bool ok = fwrite(o.s.data(), 1, o.s.size(), f) == o.s.size();
        if (fclose(f) || !ok) return c.fail("cannot write " + path, FAILURE);
    }
    if (!c.branch->inherited(1 << 6)) c.out.diags.push_back({"info", "", "The project does not derive declination from dates, so north on the sheet is magnetic unless the surveys set DECL= themselves", 0, 0});
    if (omitted) c.out.diags.push_back({"info", "", str(omitted) + " station labels were left out for lack of room; a larger scale shows more", 0, 0});
    auto add = [&](const char *key, const std::string &v) { c.out.summary.push_back({key, v}); };
    add("file", quoted(path));
    add("scale", quoted("1:" + plain(scale)));
    add("page_mm", quoted(mm(pw) + "x" + mm(ph)));
    add("grid_m", plain(grid));
    for (auto &v : views) add(v.section ? "section" : "plan", quoted(v.title));
    return OK;
}
