// map: a sheet to scale with plan and section, as layered SVG for Affinity or Inkscape. One user unit is a millimetre.
#include <algorithm>
#include <math.h>
#include <set>
#include <sstream>
#include <string.h>
#include <sys/stat.h>
#include "formations.h"

std::string xml(const std::string &s)
{
    std::string o;
    for (char ch : s) { if (ch == '&') o += "&amp;"; else if (ch == '<') o += "&lt;"; else if (ch == '>') o += "&gt;"; else if (ch == '"') o += "&quot;"; else if ((unsigned char)ch >= 32) o += ch; }
    return o;
}
std::string mm(double v) { std::string s = num(v, 2); while (s.back() == '0') s.pop_back(); if (s.back() == '.') s.pop_back(); return s == "-0" ? "0" : s; }
bool slurp(const std::string &path, std::string &data)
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
std::string curve(const Line &p, bool closed)   // p in page coordinates
{
    if (p.empty()) return "";
    auto pt = [](const Vec &v) { return mm(v.x) + " " + mm(v.y); };
    std::string d = "M" + pt(p[0]);
    if (p.size() == 2) return d + "L" + pt(p[1]);
    for (size_t i = 0; i + !closed < p.size(); i++) { Vec a, b; handles(p, closed, i, a, b); d += "C" + pt(a) + " " + pt(b) + " " + pt(p[(i + 1) % p.size()]); }
    return d + (closed ? "Z" : "");
}
Line flattened(const Line &p, bool closed)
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
    {"crystal", "Crystals", "Kristal", "M-.14 .45V-.28L0 -.5L.14 -.28V.45ZM0 -.5V.45M-.14 .45L-.5 .08L-.5 -.14L-.31 -.1L-.14 .08M-.5 -.14L-.14 .27M.14 .45L.5 .14L.5 -.06L.32 -.03L.14 .13M.5 -.06L.14 .3", false},
    {"boulders", "Boulders", "Blok", "M-.5 .4L-.45 -.1L-.15 -.3L.1 0L.05 .4ZM.1 0L.25 -.45L.5 -.2L.45 .25L.05 .4", false},
    {"gravel", "Gravel", "Çakıl", "M-.35 -.25a.08 .06 0 1 0 .16 0a.08 .06 0 1 0 -.16 0M.1 -.3a.1 .07 0 1 0 .2 0a.1 .07 0 1 0 -.2 0M-.1 .05a.1 .07 0 1 0 .2 0a.1 .07 0 1 0 -.2 0M-.4 .3a.09 .07 0 1 0 .18 0a.09 .07 0 1 0 -.18 0M.2 .3a.08 .06 0 1 0 .16 0a.08 .06 0 1 0 -.16 0", false},
    {"clay", "Clay", "Kil", "M-.45 -.25H-.15M.1 -.25H.4M-.2 0H.15M-.45 .25H-.15M.1 .25H.4", false},
    {"guano", "Guano", "Yarasa gübresi (guano)", "M-0.39 -0.25a0.09 0.09 0 1 0 0.18 0a0.09 0.09 0 1 0 -0.18 0M-0.04 -0.35a0.09 0.09 0 1 0 0.18 0a0.09 0.09 0 1 0 -0.18 0M0.26 -0.1a0.09 0.09 0 1 0 0.18 0a0.09 0.09 0 1 0 -0.18 0M-0.14 0.05a0.09 0.09 0 1 0 0.18 0a0.09 0.09 0 1 0 -0.18 0M-0.44 0.2a0.09 0.09 0 1 0 0.18 0a0.09 0.09 0 1 0 -0.18 0M0.11 0.3a0.09 0.09 0 1 0 0.18 0a0.09 0.09 0 1 0 -0.18 0", false},
    {"soil", "Soil", "Toprak", "M-0.45 -0.3a0.05 0.05 0 1 0 0.10 0a0.05 0.05 0 1 0 -0.10 0ZM-0.15 -0.4a0.05 0.05 0 1 0 0.10 0a0.05 0.05 0 1 0 -0.10 0ZM0.20 -0.3a0.05 0.05 0 1 0 0.10 0a0.05 0.05 0 1 0 -0.10 0ZM0.37 0a0.05 0.05 0 1 0 0.10 0a0.05 0.05 0 1 0 -0.10 0ZM0.05 -0.05a0.05 0.05 0 1 0 0.10 0a0.05 0.05 0 1 0 -0.10 0ZM-0.30 0a0.05 0.05 0 1 0 0.10 0a0.05 0.05 0 1 0 -0.10 0ZM-0.45 0.3a0.05 0.05 0 1 0 0.10 0a0.05 0.05 0 1 0 -0.10 0ZM-0.10 0.35a0.05 0.05 0 1 0 0.10 0a0.05 0.05 0 1 0 -0.10 0ZM0.25 0.35a0.05 0.05 0 1 0 0.10 0a0.05 0.05 0 1 0 -0.10 0Z", true},
    {"water", "Water", "Su", "M-.5 -.15Q-.37 -.35 -.25 -.15T0 -.15T.25 -.15T.5 -.15M-.5 .15Q-.37 -.05 -.25 .15T0 .15T.25 .15T.5 .15", false},
    {"spring", "Spring", "Su başlangıcı, kaynak", "M-.5 0a.16 .16 0 1 0 .32 0a.16 .16 0 1 0 -.32 0M-.18 0Q-.09 -.2 0 0T.18 0T.36 0L.48 -.02M.3 -.18L.5 -.02L.34 .18", false},
    {"arrow", "Slope, downwards", "Eğim (aşağı)", "M0 -.5V.5M-.2 .2L0 .5L.2 .2", false},
    {"draught", "Air flow", "Hava akımı", "M0 .5V-.5M-.2 -.2L0 -.5L.2 -.2M-.2 .5L0 .3L.2 .5", false},
    {"entrance", "Entrance", "Giriş", "M-.4 .4L0 -.5L.4 .4Z", true},
    {"anchor", "Anchor", "Ankraj", "M-.4 0a.4 .4 0 1 0 .8 0a.4 .4 0 1 0 -.8 0M0 -.5V.5M-.5 0H.5", false},
    {"bolt", "Bolt", "Bolt", "M-.22 0a.22 .22 0 1 0 .44 0a.22 .22 0 1 0 -.44 0Z", true},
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

// The signs of the template sheets, where those differ.
static const Symbol sheetSymbols[] = {
    {"column", "", "", "M-.5 0a.5 .36 0 1 0 1 0a.5 .36 0 1 0 -1 0ZM-.36 0a.36 .23 0 1 1 .72 0a.36 .23 0 1 1 -.72 0ZM-.25 0a.25 .15 0 1 0 .5 0a.25 .15 0 1 0 -.5 0Z", true},
    {"straws", "", "", "M-.5 .3V-.2Q-.35 -.35 -.22 -.2V.3M-.22 -.2Q-.08 -.35 .05 -.2V.3M.05 -.2M.18 .3V-.2Q.3 -.35 .4 -.2V.3M.4 -.2Q.5 -.3 .56 -.2V.3", false},
    {"flowstone", "", "", "M-.5 .1L-.32 -.3L-.14 .1M.14 .1L.32 -.3L.5 .1M-.18 .45L0 .05L.18 .45", false},
    {"gours", "", "", "M-.5 -.25Q-.42 .15 -.2 .1Q-.1 .35 .1 .15Q.3 .3 .35 .02Q.5 0 .5 -.25M-.5 -.25H.5", false},
};
std::string symbolLabel(const std::string &name, bool turkish)
{
    for (auto &s : symbols) if (name == s.name) return turkish ? s.tr : s.en;
    return name;
}
const std::string &Symbols::drawing(const std::string &name)
{
    auto it = used.find(name);
    if (it != used.end()) return it->second;
    std::string g;
    auto from = [&](const Symbol &s) { if (g.empty() && name == s.name) g = std::string("<path d=\"") + s.path + "\" " + (s.filled ? "fill-rule=\"evenodd\"" : "fill=\"none\" stroke=\"#1a1a1a\" stroke-linecap=\"round\" stroke-linejoin=\"round\" stroke-width=\"@\"") + "/>"; };
    if (!ownSymbol(dir, name, g, error)) {
        if (standard_) for (auto &s : sheetSymbols) from(s);
        for (auto &s : symbols) from(s);
    }
    if (g.empty() && missing.empty()) missing = name;
    return used[name] = g;
}
void Symbols::place(Svg &o, const std::string &name, double x, double y, double size, double turn)
{
    std::string g = drawing(name);
    size_t at = g.find("stroke-width=\"@\"");
    if (at != std::string::npos) g.replace(at + 14, 1, num(0.25 / size, 4));
    o.add("<g transform=\"translate(" + mm(x) + " " + mm(y) + ")" + (turn ? " rotate(" + mm(turn) + ")" : "") + " scale(" + num(size, 4) + ")\">" + g + "</g>");
}
int Symbols::check(Command &c) const
{
    if (!error.empty()) return c.fail(error, USAGE_ERROR);
    if (missing.empty()) return OK;
    std::string m = "no symbol " + missing + (dir.empty() ? "" : " in " + dir) + "; built in are:";
    for (auto &s : symbols) m += std::string(" ") + s.name;
    return c.fail(m, NOT_FOUND);
}

// ---- ground ----

const Ground grounds[] = {{"soil", "Soil", "Toprak"}, {"gravel", "Gravel", "Çakıl"}, {"blocks", "Boulders, breakdown", "Moloz, blok"}, {"flowstone", "Flowstone floor", "Örtü damlataşı"},
    {"clay", "Clay", "Kil"}, {"guano", "Guano", "Yarasa gübresi (guano)"}, {"bedrock", "Bedrock", "Yerli kaya"}, {"lake", "Water", "Göl, su"}, {nullptr, nullptr, nullptr}};

bool insideLines(const Vec &p, const std::vector<Line> &lines)
{
    bool in = false;
    for (auto &l : lines) for (size_t i = 0, j = l.size() - 1; i < l.size(); j = i++)
        if ((l[i].y > p.y) != (l[j].y > p.y) && p.x < (l[j].x - l[i].x) * (p.y - l[i].y) / (l[j].y - l[i].y) + l[i].x) in = !in;
    return in;
}

void drawGround(Svg &o, const std::string &kind, const std::vector<std::vector<Line>> &where, double unit, const std::vector<Line> &except)
{
    Vec lo(-1e9, -1e9), hi(1e9, 1e9);
    for (auto &set : where) {
        Vec a(1e9, 1e9), b(-1e9, -1e9);
        for (auto &l : set) for (auto &p : l) { a = Vec(std::min(a.x, p.x), std::min(a.y, p.y)); b = Vec(std::max(b.x, p.x), std::max(b.y, p.y)); }
        lo = Vec(std::max(lo.x, a.x), std::max(lo.y, a.y)); hi = Vec(std::min(hi.x, b.x), std::min(hi.y, b.y));
    }
    if (where.empty() || lo.x >= hi.x || lo.y >= hi.y) return;
    std::vector<Vec> boxes;
    for (auto &l : except) { Vec a(1e9, 1e9), b(-1e9, -1e9); for (auto &p : l) { a = Vec(std::min(a.x, p.x), std::min(a.y, p.y)); b = Vec(std::max(b.x, p.x), std::max(b.y, p.y)); } boxes.push_back(a); boxes.push_back(b); }
    auto in = [&](const Vec &p) { for (auto &set : where) if (!insideLines(p, set)) return false; for (size_t n = 0; n < except.size(); n++) if (p.x >= boxes[2 * n].x && p.x <= boxes[2 * n + 1].x && p.y >= boxes[2 * n].y && p.y <= boxes[2 * n + 1].y && insideLines(p, {except[n]})) return false; return true; };
    auto pt = [](const Vec &p) { return mm(p.x) + " " + mm(p.y); };
    auto rnd = [](int i, int j, unsigned n) { uint32_t h = (uint32_t)i * 73856093U ^ (uint32_t)j * 19349663U ^ n * 83492791U; h ^= h >> 13; h *= 0x5bd1e995U; h ^= h >> 15; return (h & 65535) / 65535.0; };
    std::string d;
    if (kind == "bedrock") {   // slanting lines, cut at the edge
        const double gap = 2.2 * unit;
        for (double c0 = floor((lo.x - hi.y * 0.4) / gap) * gap; c0 < hi.x + hi.y; c0 += gap) {
            const double step = 0.25;
            bool on = false;
            for (double y = lo.y; y <= hi.y + step; y += step) {
                const Vec p(c0 + (hi.y - y) * 0.45 + lo.y * 0.4, y);
                const bool now = y <= hi.y && in(p);
                if (now != on) { d += (now ? "M" : "L") + pt(p); on = now; }
            }
        }
        if (!d.empty()) o.add("<path d=\"" + d + "\" fill=\"none\" stroke=\"#1a1a1a\" stroke-width=\"0.2\"/>");
        return;
    }
    const double cell = unit * (kind == "soil" ? 1.5 : kind == "gravel" ? 2.4 : kind == "blocks" ? 5.5 : kind == "flowstone" ? 3.2 : kind == "clay" ? 3 : kind == "guano" ? 3.4 : 4);
    auto seed = [&](int i, int j) { return Vec((i + 0.5 + 0.75 * (rnd(i, j, 1) - 0.5)) * cell, (j + 0.5 + 0.75 * (rnd(i, j, 2) - 0.5)) * cell); };
    std::string dots, hatch;
    auto dot_ = [&](const Vec &p, double r) { dots += "M" + mm(p.x - r) + " " + mm(p.y) + "a" + mm(r) + " " + mm(r) + " 0 1 0 " + mm(2 * r) + " 0a" + mm(r) + " " + mm(r) + " 0 1 0 " + mm(-2 * r) + " 0"; };
    for (int j = (int)floor(lo.y / cell) - 1; j <= hi.y / cell + 1; j++) for (int i = (int)floor(lo.x / cell) - 1; i <= hi.x / cell + 1; i++) {
        const Vec p = seed(i, j);
        if (!in(p)) continue;
        const double u = unit, a = 2 * M_PI * rnd(i, j, 3);
        auto all = [&](double r) { for (int n = 0; n < 8; n++) if (!in(p + Vec(r * cos(n * M_PI / 4), r * sin(n * M_PI / 4)))) return false; return true; };
        if (kind == "soil") { if (all(0.25 * u)) dot_(p, 0.15 * u); }
        else if (kind == "gravel") { if (!all(0.6 * u)) continue; if (rnd(i, j, 4) < 0.45) dot_(p, 0.15 * u); else { const double r = (0.3 + 0.25 * rnd(i, j, 5)) * u; d += "M" + mm(p.x - r) + " " + mm(p.y) + "a" + mm(r) + " " + mm(r * 0.75) + " 0 1 0 " + mm(2 * r) + " 0a" + mm(r) + " " + mm(r * 0.75) + " 0 1 0 " + mm(-2 * r) + " 0"; } }
        else if (kind == "flowstone") { if (all(0.8 * u)) d += "M" + pt(p + Vec(-0.6 * u, 0.4 * u)) + "L" + pt(p + Vec(0, -0.5 * u)) + "L" + pt(p + Vec(0.6 * u, 0.4 * u)); }
        else if (kind == "clay") { if (all(0.8 * u)) d += "M" + pt(p - Vec(0.7 * u, 0)) + "h" + mm(1.4 * u); }
        else if (kind == "guano") { if (all(u)) for (int n = 0; n < 7; n++) dot_(p + Vec(cos(a + n * 0.9), sin(a + n * 0.9)) * (n ? 0.75 * u : 0), 0.14 * u); }
        else if (kind == "lake") { if (in(p - Vec(1.6 * u, 0)) && in(p + Vec(1.6 * u, 0)) && in(p - Vec(0, 0.5 * u)) && in(p + Vec(0, 0.5 * u)) && in(p - Vec(0.8 * u, 0)) && in(p + Vec(0.8 * u, 0))) d += "M" + pt(p - Vec(1.6 * u, 0)) + "q" + mm(0.4 * u) + " " + mm(-0.6 * u) + " " + mm(0.8 * u) + " 0t" + mm(0.8 * u) + " 0t" + mm(0.8 * u) + " 0t" + mm(0.8 * u) + " 0"; }
        else {   // blocks: the piece of floor nearer to this point than to any other
            Line poly{p + Vec(-cell, -cell), p + Vec(cell, -cell), p + Vec(cell, cell), p + Vec(-cell, cell)};
            for (int dj = -2; dj <= 2; dj++) for (int di = -2; di <= 2; di++) {
                if (!di && !dj) continue;
                const Vec q = seed(i + di, j + dj), m = (p + q) * 0.5, n = q - p;
                Line cut;
                for (size_t e = 0; e < poly.size(); e++) {
                    const Vec x = poly[e], y = poly[(e + 1) % poly.size()];
                    const double s = dot(x - m, n), t = dot(y - m, n);
                    if (s <= 0) cut.push_back(x);
                    if ((s < 0) != (t < 0) && fabs(s - t) > 1e-12) cut.push_back(x + (y - x) * (s / (s - t)));
                }
                poly = cut;
                if (poly.size() < 3) break;
            }
            if (poly.size() < 3) continue;
            bool whole = true;
            const double size = 0.8 + 0.14 * rnd(i, j, 6);
            for (auto &x : poly) x = p + (x - p) * size;
            for (size_t n = 0; n < poly.size(); n++) { const Vec x = poly[n], e = (x + poly[(n + 1) % poly.size()]) * 0.5; whole &= in(x) && in(e) && in((x + p) * 0.5) && in((e + p) * 0.5); }
            if (!whole) {   // along the wall: a smaller stone, if there is room
                if (!all(0.22 * cell)) continue;
                for (size_t n = 0; n < poly.size(); n++) { const double l = norm(poly[n] - p); poly[n] = p + (poly[n] - p) * (std::min(l, 0.22 * cell) / std::max(l, 1e-6)); }
            }
            for (size_t n = 0; n < poly.size(); n++) d += (n ? "L" : "M") + pt(poly[n]);
            d += "Z";
            const double h = whole ? 0.17 * cell : 0;
            const Vec along(cos(a) * h, sin(a) * h), over(-sin(a) * 0.09 * cell, cos(a) * 0.09 * cell);
            if (h) for (int n = -1; n <= 1; n++) hatch += "M" + pt(p + over * n - along * (1 - 0.2 * abs(n))) + "L" + pt(p + over * n + along * (1 - 0.2 * abs(n)));
        }
    }
    if (!dots.empty()) o.add("<path d=\"" + dots + "\"/>");
    if (!d.empty()) o.add("<path d=\"" + d + "\" fill=\"" + (kind == "blocks" || kind == "gravel" ? "#ffffff" : "none") + "\" stroke=\"#1a1a1a\" stroke-width=\"0.18\" stroke-linejoin=\"round\" stroke-linecap=\"round\"/>");
    if (!hatch.empty()) o.add("<path d=\"" + hatch + "\" fill=\"none\" stroke=\"#1a1a1a\" stroke-width=\"0.12\"/>");
}

void drawSteps(Svg &o, const Line &page, bool closed)
{
    const Line q = flattened(page, closed);
    std::string d;
    double run = 0.5;
    for (size_t n = 1; n < q.size(); n++) {
        const Vec e = q[n] - q[n - 1];
        const double l = norm(e);
        if (l < 1e-9) continue;
        for (; run <= l; run += 1.6) { Vec p = q[n - 1] + e * (run / l); d += "M" + mm(p.x) + " " + mm(p.y) + "l" + mm(-e.y / l * 1.3) + " " + mm(e.x / l * 1.3); }
        run -= l;
    }
    if (!d.empty()) o.add("<path d=\"" + d + "\"/>");
}

std::string boulderMarks(const Line &page, double u)
{
    Vec m;
    double least = 1e9;
    for (auto &p : page) m = m + p * (1.0 / page.size());
    for (auto &p : flattened(page, true)) least = std::min(least, norm(p - m));
    const double h = std::min(0.45 * least, 1.6 * u), gap = std::min(0.22 * least, 0.7 * u);
    std::string d;
    for (int n = -1; n <= 1; n++) { const Vec a = m + Vec(-0.8, 0.6) * h + Vec(0.6, 0.8) * (n * gap), b = m + Vec(0.8, -0.6) * h + Vec(0.6, 0.8) * (n * gap); d += "M" + mm(a.x) + " " + mm(a.y) + "L" + mm(b.x) + " " + mm(b.y); }
    return d;
}

// Running water: short wavy arrows along the line, pointing where it goes.
void drawStream(Svg &o, const Line &page, double u, const std::string &style, const std::function<bool(const Vec &)> &free_, std::vector<Vec> *drawn)
{
    const Line q = flattened(page, false);
    std::vector<double> run{0};
    for (size_t n = 1; n < q.size(); n++) run.push_back(run.back() + norm(q[n] - q[n - 1]));
    auto at = [&](double l, Vec &dir) {
        size_t n = 1;
        while (n + 1 < q.size() && run[n] < l) n++;
        const double part = run[n] - run[n - 1];
        dir = part > 1e-9 ? (q[n] - q[n - 1]) * (1 / part) : Vec(1, 0);
        return q[n - 1] + dir * (l - run[n - 1]);
    };
    if (q.size() < 2 || run.back() < 1e-6) return;
    const int count = std::max(1, (int)(run.back() / (9 * u)));
    const double each = run.back() / count, len = std::min(5.5 * u, each * 0.9);
    if (free_ && len < 2.5 * u) return;
    std::string d;
    for (int i = 0; i < count; i++) {
        const double from = each * i + (each - len) / 2;
        if (free_) {
            bool ok = true;
            Vec dir;
            for (int k = 0; k <= 16 && ok; k++) { const Vec p = at(from + len * k / 16, dir); for (int s : {-1, 0, 1}) ok &= free_(p + Vec(-dir.y, dir.x) * (0.8 * s * u)); }
            if (!ok) continue;
            if (drawn) for (int k = 0; k <= 16; k++) { const Vec p = at(from + len * k / 16, dir); for (int s : {-1, 0, 1}) drawn->push_back(p + Vec(-dir.y, dir.x) * (0.6 * s * u)); }
        }
        Vec dir, p;
        for (int k = 0; k <= 16; k++) {
            p = at(from + len * k / 16, dir);
            const double off = 0.55 * u * sin(k / 16.0 * 4 * M_PI) * (k < 14 ? 1 : 0.4);
            p = p + Vec(-dir.y, dir.x) * off;
            d += (k ? "L" : "M") + mm(p.x) + " " + mm(p.y);
        }
        const Vec tip = at(from + len, dir), side(-dir.y, dir.x);
        for (int s : {-1, 1}) { const Vec b = tip - dir * (1.2 * u) + side * (s * 0.75 * u); d += "M" + mm(b.x) + " " + mm(b.y) + "L" + mm(tip.x) + " " + mm(tip.y); }
    }
    if (!d.empty()) o.add("<path d=\"" + d + "\" fill=\"none\" stroke-linecap=\"round\" stroke-linejoin=\"round\"" + style + "/>");
}

// ---- sketch ----

bool imageData(const std::string &path, std::string &uri, double &w, double &h)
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

static const char *const lineKinds[] = {"wall", "presumed", "line", "contour", "ceiling", "step", "water", "block", "rope", "sling", "stream", "boulder"};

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
    struct Pin { Vec s, v; bool wall = false; };
    std::vector<Pin> pins;
    std::vector<std::vector<bool>> pixel;
    std::string at;                            // the station of a cut
    int code = OK;
    auto bad = [&](const std::string &m) { code = c.fail(path + " line " + str(n) + ": " + m, USAGE_ERROR); };
    // "x,y" in sketch coordinates (y down) or "STATION:dx,dy" in metres from a station (dy up)
    std::map<std::string, long> ids;
    for (auto &kv : sc.at) ids[text(stationName(r, kv.first))] = kv.first;
    auto point = [&](const std::string &w, Vec &v, bool &px, long *of = nullptr) {
        size_t colon = w.rfind(':');
        std::string num = colon == std::string::npos ? w : w.substr(colon + 1);
        int used = 0;
        if (sscanf(num.c_str(), "%lf,%lf%n", &v.x, &v.y, &used) != 2 || used != (int)num.size()) return false;
        px = colon == std::string::npos;
        if (px) return true;
        if (current == "cut" && w.substr(0, colon) != at) return false;
        auto it = station.find(w.substr(0, colon));
        if (it == station.end()) return false;
        if (current == "cut") return true;
        if (of) *of = ids[it->first];
        v = it->second + Vec(v.x, v.y);
        return true;
    };
    while (code == OK && std::getline(file, raw)) {
        n++;
        const size_t first = raw.find_first_not_of(" \t");
        if (first != std::string::npos && raw.compare(first, 5, "text ")) for (size_t h = first + 1; (h = raw.find('#', h)) != std::string::npos; h++) if (isspace((unsigned char)raw[h - 1])) { raw.resize(h); break; }   // a comment; a text may have a # of its own
        std::istringstream in(raw);
        std::string kind, w;
        if (!(in >> kind) || kind[0] == '#') continue;
        if (kind == "view") { if (!(in >> current) || (current != "plan" && current != "section" && current != "cut") || (current == "cut" && !(in >> at))) bad("view is plan, section or cut STATION"); else if (current == "cut" && !station.count(at)) {
                bool other = false;   // in a part of the cave that is not on this sheet
                for (auto &s : r.stations) other |= text(stationName(r, s.id)) == at;
                if (!other) bad("no station " + at);
                current = "elsewhere";
            }
            continue;
        }
        if (current != view) continue;
        if (view == "cut") {
            bool fits = false;
            for (const char *k : {"wall", "presumed", "line", "boulder", "water", "symbol", "text"}) fits |= kind == k;
            if (!fits) { bad("a cut has only wall presumed line boulder water symbol text, not " + kind); break; }
        }
        if (kind == "station") {
            std::string name;
            Pin p;
            if (!(in >> name >> w) || sscanf(w.c_str(), "%lf,%lf", &p.s.x, &p.s.y) != 2) { bad("expected: station NAME x,y"); break; }
            p.s.y = -p.s.y;
            const size_t colon = name.rfind(':');
            const std::string side = colon == std::string::npos ? "" : name.substr(colon + 1);
            static const char *const sides[] = {"left", "right", "up", "down"};
            int d = 0;
            while (d < 4 && side != sides[d]) d++;
            if (d < 4 && !station.count(name)) {   // where the measured wall is
                name.resize(colon);
                if ((d < 2) == section) { bad(section ? "a section has STATION:up and STATION:down" : "a plan has STATION:left and STATION:right"); break; }
                for (auto &l : sc.cuts) if (!p.wall && l.known[d] && text(stationName(r, l.station)) == name) { p.v = flat(d == 0 ? l.left : d == 1 ? l.right : d == 2 ? l.up : l.down); p.wall = true; }
                if (!p.wall) { bad(station.count(name) ? "\"" + side + "\" was not measured at station " + name : "no station " + name); break; }
                pins.push_back(p);
                continue;
            }
            if (!station.count(name)) { bad("no station " + name); break; }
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
        if (view == "cut") it.at = at;
        std::vector<bool> px;
        auto take = [&](const std::string &s) { Vec v; bool p; long of = 0; if (!point(s, v, p, &of) || (p && view == "cut")) { bad(view == "cut" ? "\"" + s + "\" is not " + at + ":dx,dy, metres to the right and up from the station" : "\"" + s + "\" is not x,y or STATION:dx,dy with a known station"); return; } it.p.push_back(v); it.of.push_back(of); if (of) it.from = flat(sc.at.at(of)); px.push_back(p); };
        bool isLine = false;
        for (const char *k : lineKinds) isLine |= kind == k;
        if (isLine) {
            while (code == OK && in >> w) { if (w == "closed") it.closed = true; else take(w); }
            if (code == OK && it.p.size() < (it.closed || kind == "water" || kind == "block" || kind == "boulder" ? 3u : 2u)) bad(kind + " needs more points");
            if (kind == "water" || kind == "block" || kind == "boulder") it.closed = true;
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
        else if (kind == "area" || kind == "floor") {
            if (!(in >> it.name)) it.name = "nothing";
            bool known = false;
            std::string all;
            for (const Ground *g = grounds; g->name; g++) { known |= it.name == g->name; all += std::string(" ") + g->name; }
            if (!known) { bad(kind + " needs one of:" + all); break; }
            while (code == OK && in >> w) take(w);
            it.closed = true;
            if (code == OK && (kind == "area" ? it.p.size() < 3 : !it.p.empty())) bad(kind == "area" ? "an area needs at least 3 points" : "floor covers the whole passage and takes no points");
        }
        else if (kind == "climate") {
            double t, h;
            if (!(in >> w)) { bad("expected: climate x,y TEMPERATURE HUMIDITY"); break; }
            take(w);
            if (!(in >> t >> h) || h < 0 || h > 100) bad("expected: climate x,y TEMPERATURE HUMIDITY");
            it.size = t; it.turn = h;
        }
        else {
            std::string m = "unknown word " + kind + "; choose from view station image symbol text area floor climate";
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
    size_t placed = 0;
    for (auto &p : pins) placed += !p.wall;
    if (placed < 2) return c.fail(path + ": the " + view + " view needs at least two \"station NAME x,y\" lines to place the sketch", USAGE_ERROR);

    // Turn, scale and shift the sketch to fit the stations, then bend it by what is left over.
    Vec ms, mv;
    for (auto &p : pins) if (!p.wall) { ms = ms + p.s; mv = mv + p.v; }
    ms = ms * (1.0 / placed); mv = mv * (1.0 / placed);
    double a = 0, b = 0, q = 0, spread = 0;
    for (auto &p : pins) if (!p.wall) { Vec s = p.s - ms, v = p.v - mv; a += s.x * v.x + s.y * v.y; b += s.x * v.y - s.y * v.x; q += dot(s, s); spread += dot(v, v); }
    if (q < 1e-9 || hypot(a, b) < 1e-9) return c.fail(path + ": the stations of the " + view + " view lie on one point", USAGE_ERROR);
    a /= q; b /= q;
    auto fit = [&](const Vec &s) { Vec d = s - ms; return mv + Vec(a * d.x - b * d.y, b * d.x + a * d.y); };
    double err = 0;
    for (auto &p : pins) if (!p.wall) { Vec d = p.v - fit(p.s); err += dot(d, d); }
    sk.rms = sqrt(err / placed);
    if (err > 0.15 * spread) c.out.diags.push_back({"warning", path, "The stations of the " + view + " sketch fit the survey badly (" + num(sk.rms, 1) + " m on average). Are names swapped, or is this another view or --section direction?", 0, 0});
    // What is left over is spread as smoothly as possible: a sum of distances to the pins plus a shift, exact at every pin.
    // No shear or stretch of the whole: stations nearly on one line would make it run wild.
    const size_t np = pins.size(), nq = np + 1;
    const double unit = sqrt(q / placed);
    std::vector<std::vector<double>> m(nq, std::vector<double>(nq + 2));
    for (size_t i = 0; i < np; i++) {
        const Vec left = pins[i].v - fit(pins[i].s);
        for (size_t j = 0; j < np; j++) m[i][j] = norm(pins[i].s - pins[j].s) / unit;
        m[i][i] = -1e-6;   // two pins in one place: the mean of both
        m[i][np] = m[np][i] = 1;
        m[i][nq] = left.x; m[i][nq + 1] = left.y;
    }
    for (size_t i = 0; i < nq; i++) {
        size_t top = i;
        for (size_t j = i + 1; j < nq; j++) if (fabs(m[j][i]) > fabs(m[top][i])) top = j;
        std::swap(m[i], m[top]);
        if (fabs(m[i][i]) < 1e-14) continue;
        for (size_t j = 0; j < nq; j++) if (j != i) { const double f = m[j][i] / m[i][i]; if (f) for (size_t k = i; k < nq + 2; k++) m[j][k] -= f * m[i][k]; }
    }
    auto weight = [&](size_t i) { return fabs(m[i][i]) < 1e-14 ? Vec(0, 0) : Vec(m[i][nq] / m[i][i], m[i][nq + 1] / m[i][i]); };
    auto bend = [&](const Vec &s) {
        Vec sum = weight(np);
        for (size_t i = 0; i < np; i++) sum = sum + weight(i) * (norm(s - pins[i].s) / unit);
        return fit(s) + sum;
    };
    for (size_t i = 0; i < sk.items.size(); i++) for (size_t k = 0; k < sk.items[i].p.size(); k++) if (pixel[i][k]) sk.items[i].p[k] = bend(Vec(sk.items[i].p[k].x, -sk.items[i].p[k].y));
    sk.po = fit(Vec(0, 0));
    sk.px = fit(Vec(1, 0)) - sk.po;
    sk.py = fit(Vec(0, -1)) - sk.po;
    return OK;
}

// ---- sheet ----

struct Paper { const char *name; double w, h; };
static const Paper papers[] = {{"A5", 210, 148}, {"A4", 297, 210}, {"A3", 420, 297}, {"A2", 594, 420}, {"A1", 841, 594}, {"A0", 1189, 841}};
static const double MARGIN = 10, HEAD = 18, FOOT = 40, GAP = 6, PAD = 14;

// Places the panels; false if they do not fit at 1:n.
static bool arrange(std::vector<View> &v, CrossCuts &cuts, double W, double H, double n)
{
    const double k = 1000 / n, aw = W - 2 * MARGIN, full = H - 2 * MARGIN - HEAD - FOOT, PAD = std::max(::PAD, cuts.empty() ? 0 : cuts.markRoom(1));
    auto need = [&](const View &p, double &w, double &h) { w = (p.hi.x - p.lo.x) * k + 2 * PAD; h = (p.hi.y - p.lo.y) * k + 2 * PAD + 4; };
    for (bool beside : {true, false}) {
        double sum = GAP * (v.size() - 1), most = 0;
        for (auto &p : v) { double w, h; need(p, w, h); sum += beside ? w : h; most = std::max(most, beside ? h : w); }
        if (!cuts.pack(n, aw, full - (beside ? most : sum) - GAP, 1)) continue;   // the cross sections below all others
        const double ah = cuts.empty() ? full : full - cuts.height - GAP;
        cuts.x = MARGIN; cuts.w = aw; cuts.y = MARGIN + HEAD + ah + GAP;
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

double niceStep(double least) { for (double p = 0.01;; p *= 10) for (double m : {1, 2, 5}) if (p * m >= least * 0.999) return p * m; }
std::string plain(double v) { char b[40]; snprintf(b, sizeof(b), "%.10g", v); return b; }
double textWidth(const std::string &s, double size) { double n = 0; for (unsigned char ch : s) n += (ch & 0xC0) != 0x80; return n * size * 0.56; }

void Svg::begin(double w, double h, const std::string &title, const std::string &font)
{
    s = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" "
        "xmlns:inkscape=\"http://www.inkscape.org/namespaces/inkscape\" xmlns:serif=\"http://www.serif.com/\" width=\"" + mm(w) + "mm\" height=\"" + mm(h) +
        "mm\" viewBox=\"0 0 " + mm(w) + " " + mm(h) + "\" font-family=\"" + font + "\" fill=\"#1a1a1a\">\n  <title>" + xml(title) + "</title>\n";
}

static int writeSheet(Command &c, const std::string &path, const std::string &svg)
{
    if (isDrawing(path)) return writeDrawing(c, svg, "", path);
    FILE *f = fopen(path.c_str(), "wb");
    if (!f) return c.fail("cannot create " + path, FAILURE);
    const bool ok = fwrite(svg.data(), 1, svg.size(), f) == svg.size();
    if (fclose(f) || !ok) return c.fail("cannot write " + path, FAILURE);
    return OK;
}

int readPlanSketch(Command &c, const Result &r, const Scene &plan, Sketch &sk) { return readSketch(c, "plan", r, plan, false, sk); }
int readCutSketch(Command &c, const Result &r, const Scene &sc, Sketch &sk) { return readSketch(c, "cut", r, sc, false, sk); }

struct Sizes { std::string path; double scale, pw, ph, detail, dw, dh; };

// --detail: an overview and the parts of the cave at a larger scale, each a file of its own. --around: only the part at these stations.
static int writeDetails(Command &c, const Result &r, int comp, std::vector<View> &views, const Antet &antet, const Style &style, const Sizes &z)
{
    if (views.size() == 2 && views[0].section) std::swap(views[0], views[1]);
    const Scene plan = views[0].sc;
    auto name = [&](long id) { return text(stationName(r, id)); };
    auto idOf = [&](const std::string &s) { for (auto &kv : plan.at) if (name(kv.first) == s) return kv.first; return 0L; };
    long zero = highestStation(r, comp);
    if (!antet.get("giris").empty() && !(zero = idOf(antet.get("giris")))) return c.fail("no station " + antet.get("giris") + " in this component (giris)", NOT_FOUND);
    CrossCuts cuts;
    int code = cuts.find(c, r, comp, views, zero, c.get("cuts", "auto"));
    if (code) return code;
    // One part: its views, and the cross sections that lie on it under the letters they have on the overview.
    auto cutsOf = [&](const Stations &s) {
        CrossCuts q = cuts;
        q.all.clear();
        for (auto &e : cuts.all) if (s.count(e.station)) { q.all.push_back(e); q.all.back().asked = true; }
        q.oneRow &= q.all.size() > 1;
        q.scale = q.height = 0;
        return q;
    };
    auto viewsOf = [&](const std::vector<Stations> &parts, size_t n, double scale, bool quick) { std::vector<View> v; for (auto &f : views) v.push_back(partView(f, parts, n, scale, quick)); return v; };
    auto quiet = [&](const std::function<int()> &f) {   // each sheet would say the same again
        std::vector<Diag> kept;
        kept.swap(c.out.diags);
        const auto summary = c.out.summary;
        const int code = f();
        for (auto &d : c.out.diags) { bool twice = false; for (auto &k : kept) twice |= k.message == d.message; if (!twice) kept.push_back(d); }
        kept.swap(c.out.diags);
        c.out.summary = summary;
        return code;
    };
    auto listed = [&](const Stations &s) { std::string t; for (long id : s) t += (t.empty() ? "" : " ") + name(id); return t; };

    if (c.has("around")) {
        const double scale = z.scale ? z.scale : 500;
        std::vector<long> way;
        std::string ends;
        std::istringstream in(c.get("around"));
        for (std::string s; std::getline(in, s, ',');) { way.push_back(idOf(s)); if (!way.back()) return c.fail("--around: no station " + s, NOT_FOUND); }
        if (way.empty()) return c.fail("--around takes stations, for example 12,20", USAGE_ERROR);
        const std::vector<Stations> parts{stretch(plan, way, 0.04 * scale)};
        std::vector<View> v = viewsOf(parts, 0, scale, false);
        CrossCuts q = cutsOf(parts[0]);
        SheetPlan p;
        p.title = "Detay: " + name(way[0]) + (way.size() > 1 ? " - " + name(way.back()) : "");
        p.number = 1;
        p.cuts = &q;
        for (auto &l : plan.legs) p.key.push_back({v[0].flat(l.a), v[0].flat(l.b), parts[0].count(l.from) && parts[0].count(l.to) ? 1 : 0});
        std::string svg;
        if ((code = drawSheet(c, r, comp, v, antet, style, scale, z.pw, z.ph, svg, &p)) || (code = writeSheet(c, z.path, svg))) return code;
        c.out.summary.insert(c.out.summary.begin(), {"file", quoted(z.path)});
        c.out.summary.push_back({"stations", quoted(listed(parts[0]))});
        return OK;
    }

    // The parts: as few as fit the paper. They are chosen by the survey and the LRUDs; the walls may need more, then again with a margin.
    std::vector<Stations> parts;
    std::string stuck;
    struct Page { std::vector<View> v; double w, h; };
    std::vector<Page> pages;
    int most = 0;
    bool shrink = false, fit = false;
    double spare = 0;
    for (int n = 0; n < 6 && !fit; n++) {
        most = n % 3; shrink = n > 2;
        parts = splitCave(r, plan, zero, [&](const Stations &s) {
            std::vector<View> v = viewsOf({s}, 0, z.detail, true);
            for (auto &e : v) { e.lo = e.lo - Vec(spare, spare); e.hi = e.hi + Vec(spare, spare); }
            CrossCuts q = cutsOf(s);
            double w = z.dw, h = z.dh;
            return detailPaper(c, r, v, antet, style, q, z.detail, most, shrink, w, h);
        }, stuck);
        if (parts.empty() || (!z.dw && parts.size() > 12 && n < 5)) continue;
        if (parts.size() > 99) break;
        fit = true;
        pages.clear();
        for (size_t i = 0; i < parts.size() && fit; i++) {
            Page e{viewsOf(parts, i, z.detail, false), z.dw, z.dh};
            CrossCuts q = cutsOf(parts[i]);
            fit = detailPaper(c, r, e.v, antet, style, q, z.detail, z.dw ? 3 : most, shrink, e.w, e.h);
            pages.push_back(e);
        }
        if (!fit && spare < 0.02 * z.detail) { spare += 0.005 * z.detail; n--; } else if (!fit) spare = 0;
    }
    if (parts.empty()) return c.fail("the passage between " + stuck + " does not fit " + (z.dw ? "this paper" : "A1") + " at 1:" + plain(z.detail) + "; use a smaller scale" + (z.dw ? " or a larger --detail-page" : ""), USAGE_ERROR);
    if (!fit && parts.size() <= 99) return c.fail("the parts do not fit " + std::string(z.dw ? "this paper" : "A1") + " at 1:" + plain(z.detail) + "; use a smaller scale" + (z.dw ? " or a larger --detail-page" : ""), USAGE_ERROR);
    if (parts.size() > 99) return c.fail("that would be " + str((long)parts.size()) + " detail sheets; use a smaller scale or larger paper (--detail-page)", USAGE_ERROR);
    const size_t dot = z.path.rfind('.');
    auto file = [&](size_t n) { return z.path.substr(0, dot) + "-" + str((long)n) + z.path.substr(dot); };
    struct stat st;
    for (size_t n = 1; n <= parts.size(); n++) if (!stat(file(n).c_str(), &st) && !c.has("force")) return c.fail(file(n) + " exists; add --force to replace it", FAILURE);

    SheetPlan p;
    p.cuts = &cuts;
    p.detail = z.detail;
    for (size_t n = 0; n < parts.size(); n++) { const View q = partView(views[0], parts, n, z.detail, true); views[0].frames.push_back({q.lo, q.hi, (int)n + 1}); }
    std::string svg;
    if ((code = drawSheet(c, r, comp, views, antet, style, z.scale, z.pw, z.ph, svg, &p)) || (code = writeSheet(c, z.path, svg))) return code;
    c.out.summary.insert(c.out.summary.begin(), {"file", quoted(z.path)});
    Table t{"details", {"file", "#sheet", "scale", "page_mm", "#length_m", "cross_sections", "stations"}, {}};
    for (size_t n = 0; n < parts.size(); n++) {
        std::vector<View> &v = pages[n].v;
        CrossCuts q = cutsOf(parts[n]);
        SheetPlan d;
        d.title = "Detay " + str((long)n + 1) + "/" + str((long)parts.size());
        d.number = (int)n + 1;
        d.cuts = &q;
        double length = 0;
        for (auto &l : plan.legs) {
            int of = 0;
            for (size_t i = 0; i < parts.size(); i++) if (parts[i].count(l.from) && (!of || i == n)) of = (int)i + 1;
            d.key.push_back({v[0].flat(l.a), v[0].flat(l.b), of});
            if (parts[n].count(l.from) && parts[n].count(l.to)) length += norm(l.b - l.a);
        }
        const double w = pages[n].w, h = pages[n].h;
        if ((code = quiet([&] { return drawSheet(c, r, comp, v, antet, style, z.detail, w, h, svg, &d); })) || (code = writeSheet(c, file(n + 1), svg))) return code;
        std::string on;
        for (auto &e : q.all) on += (on.empty() ? "" : ", ") + (q.byStation ? e.name : e.name + "=" + name(e.station));
        t.rows.push_back({file(n + 1), str((long)n + 1), "1:" + plain(z.detail), mm(w) + "x" + mm(h), num(length, 1), on, listed(parts[n])});
    }
    c.out.tables.push_back(t);
    c.out.summary.push_back({"detail_sheets", str((long)parts.size())});
    if (!stat(file(parts.size() + 1).c_str(), &st)) c.out.diags.push_back({"warning", "", file(parts.size() + 1) + " is from an earlier run with more sheets; delete it", 0, 0});
    return OK;
}

int cmdMap(Command &c)
{
    const std::string path = c.arg(1);
    if (!isDrawing(path) && (path.size() < 5 || strcasecmp(path.c_str() + path.size() - 4, ".svg"))) return c.fail("the output is an .svg, .pdf, .png, .eps or .emf file", USAGE_ERROR);
    for (const char *o : {"dpi", "tile", "overlap"}) if (c.has(o) && !isDrawing(path)) return c.fail(std::string("--") + o + " does not apply to .svg", USAGE_ERROR);
    struct stat st;
    if (!stat(path.c_str(), &st) && !c.has("force")) return c.fail(path + " exists; add --force to replace it", FAILURE);
    if ((c.get("format") == "framed" || c.get("format") == "plain") && !c.has("encoding")) turkish = true;
    if (const int code = mapFacts(c, {"format", "cuts", "cut-content", "sketch", "views", "section", "start", "scale", "page", "legend", "slope", "overview"})) return code;
    std::string format = c.get("format", "speleokit");
    Style style;
    if (format != "speleokit" && format != "framed" && format != "plain") {
        if (const int code = readStyle(c, format, style)) return code;
        for (auto &o : style.options) if (!c.has(o.first.c_str())) c.opts[o.first] = o.second;
        c.opts["format"] = format = style.base;
        if (!c.has("encoding")) turkish = true;
        c.out.summary.push_back({"template", quoted(style.file)});
    }
    const bool titled = format != "speleokit", bare = format == "plain";   // plain: the same content without frames
    for (const char *o : {"antet", "legend", "slope", "survey-line", "overview", "detail", "detail-page", "around"}) if (c.has(o) && !titled) return c.fail(std::string("--") + o + " needs --format framed or plain", USAGE_ERROR);
    for (const char *o : {"grid", "place"}) if (c.has(o) && titled) return c.fail(std::string("--") + o + " does not apply to --format " + format + (!strcmp(o, "place") ? "; see --antet" : ""), USAGE_ERROR);
    const std::string lang = c.get("lang", titled ? "tr" : "en");
    if (titled && !c.has("encoding")) turkish = true;
    if (titled && lang != "tr") return c.fail("this format is Turkish", USAGE_ERROR);
    if (lang != "en" && lang != "tr") return c.fail("--lang is en or tr", USAGE_ERROR);
    const bool tr = lang == "tr";
    auto word = [&](const char *en, const char *t) { return std::string(tr ? t : en); };
    double scale = 0, pw = 0, ph = 0, detail = 0, dw = 0, dh = 0;
    auto readScale = [&](const char *name, double &to) {
        if (!c.has(name)) return (int)OK;
        std::string s = c.get(name);
        if (!s.compare(0, 2, "1:")) s.erase(0, 2);
        to = atof(s.c_str());
        return to >= 1 && to <= 1e6 ? (int)OK : c.fail(std::string("--") + name + " is 1:N, for example 1:200", USAGE_ERROR);
    };
    auto readPaper = [&](const std::string &name, double &pw, double &ph) {
        if (!c.has(name.c_str())) return (int)OK;
        const std::string wrong = "--" + name + " is A0 to A5, with -portrait if wanted, or WxH in mm";
        bool portrait = false;
        std::string s = c.get(name.c_str());
        size_t dash = s.find('-');
        if (dash != std::string::npos) { std::string o = s.substr(dash + 1); if (o != "portrait" && o != "landscape") return c.fail(wrong, USAGE_ERROR); portrait = o == "portrait"; s.resize(dash); }
        for (auto &p : papers) if (!strcasecmp(p.name, s.c_str())) { pw = p.w; ph = p.h; }
        if (!pw && sscanf(s.c_str(), "%lfx%lf", &pw, &ph) != 2) return c.fail(wrong, USAGE_ERROR);
        if (portrait) std::swap(pw, ph);
        if (!(pw >= 100 && ph >= 100 && pw <= 5000 && ph <= 5000)) return c.fail("the page must be between 100 and 5000 mm on each side", USAGE_ERROR);
        return (int)OK;
    };
    for (int e : {readScale("scale", scale), readScale("detail", detail), readPaper("page", pw, ph), readPaper("detail-page", dw, dh)}) if (e) return e;
    if (c.has("detail-page") && !detail) return c.fail("--detail-page goes with --detail", USAGE_ERROR);
    if (c.has("around") && detail) return c.fail("--around makes one sheet; it does not go with --detail (see --scale)", USAGE_ERROR);

    Antet antet;
    std::set<std::string> fromSettings;
    int code = c.loadProjectArg();
    if (code || (code = loadSettings(c)) || (titled && (code = readAntet(c, antet)))) return code;
    for (auto &d : style.antet) if (antet.get(d.first.c_str()).empty()) antet.v[d.first] = d.second;
    std::map<std::string, const Setting *> shown;
    if (!titled) for (auto *s : settingsFor(c, "sheet")) {   // what the default sheet shows too
        for (auto &o : {std::make_pair("title", "ad"), std::make_pair("date", "tarih"), std::make_pair("team", "olcenler")})
            if (s->name == o.second && (!c.has(o.first) || fromSettings.count(o.first))) { c.opts[o.first] = s->value; fromSettings.insert(o.first); shown[o.first] = s; }
    }
    for (auto &s : shown) usedSetting(c, *s.second);
    for (auto &p : {Vec(pw, ph), Vec(dw, dh)}) {
        if (titled && !bare && p.x && p.x < p.y) return c.fail("the framed format is landscape: A4 to A0", USAGE_ERROR);
        if (titled && p.x && (std::max(p.x, p.y) < 290 || std::min(p.x, p.y) < 200)) return c.fail("this format needs at least A4", USAGE_ERROR);
    }
    CompileOptions co;
    Result r;
    if ((code = c.compile(co, r))) return code;
    const int comp = (int)c.number("component", 1);
    if (comp < 1 || comp > (int)r.components.size()) return c.fail("There is no component " + c.get("component", "1"), NOT_FOUND);
    if (titled && antet.get("tarih").empty()) {   // from #DATE
        std::string first, last;
        for (auto &s : r.shots) {
            bool here = false;
            if (s.fixed || s.date.size() != 10) continue;
            for (auto &x : r.stations) if (x.id == s.to) { here = x.component == comp; break; }
            if (here && (first.empty() || s.date < first)) first = s.date;
            if (here && s.date > last) last = s.date;
        }
        auto day = [](const std::string &d) { return d.substr(8, 2) + "." + d.substr(5, 2) + "." + d.substr(0, 4); };
        if (!first.empty()) { antet.v["tarih"] = day(first) + (first == last ? "" : " - " + day(last)); c.out.diags.push_back({"info", "", "The survey date in the title block, " + antet.get("tarih") + ", is that of the shots (#DATE)", 0, 0}); }
    }
    std::string entrance;
    if (const Setting *s = settingFor(c, "entrance")) {   // often in another survey than the one on this sheet
        bool here = false;
        for (auto &x : r.stations) if (x.component == comp && stationKey(text(stationName(r, x.id))) == stationKey(s->value)) { here = true; entrance = text(stationName(r, x.id)); }
        if (here && antet.get("giris").empty() && !c.has("zero")) { antet.v["giris"] = entrance; if (!titled) c.opts["zero"] = entrance; usedSetting(c, *s); }
    }
    if (r.components.size() > 1) c.out.diags.push_back({"info", "", "Only component " + str(comp) + " of " + str((long)r.components.size()) + " is on the sheet (see --component)", 0, 0});

    // Views
    std::vector<View> views;
    double azimuth = 90;                       // of the section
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
            const std::string first = c.get("start", titled ? c.get("zero", antet.get("giris")) : "");
            v.unrolled = true;
            if (!first.empty()) {
                start = 0;
                for (auto &s : r.stations) if (s.component == comp && text(stationName(r, s.id)) == first) start = s.id;
                if (!start) return c.fail("no station " + first + " in this component", NOT_FOUND);
            }
            v.sc = makeScene(r, comp, 90, start);
            v.title = word("Unrolled section from ", "Açılmış kesit, başlangıç: ") + text(stationName(r, start));
        }
        else {
            char *e = nullptr;
            double az = dir.empty() ? round(mainAzimuth(r, comp)) : strtod(dir.c_str(), &e);
            if (!dir.empty() && (*e || az < 0 || az > 360)) return c.fail("--section is a direction in degrees, or unrolled", USAGE_ERROR);
            azimuth = az;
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
    const std::string which = c.get("formations", titled ? "notes" : "none");
    if (which != "notes" && which != "none") return c.fail("--formations is notes or none; only a model has invented ones", USAGE_ERROR);
    std::vector<NoteSign> noted, hidden;
    const bool told = !c.has("formations") && !settingsFor(c, "formation").empty();
    if ((which == "notes" || told) && (code = noteSigns(c, r, views[0].sc, noted, &hidden, which == "notes"))) return code;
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
            const Vec zeroAt = fieldOrigin(v.sc.tubes);
            f.build(shifted(v.sc.tubes, zeroAt * -1), outlineCell(v.sc.tubes, size));
            v.walls = f.outline(v.section ? 1 : 2, std::max(size / 1500, 0.02));
            for (auto &l : v.walls) for (auto &p : l) { p = p + v.flat(zeroAt); grow(p); }
        }
        if (c.has("sketch")) {
            if ((code = readSketch(c, v.id, r, v.sc, v.section, v.sk))) return code;
            for (auto &i : v.sk.items) { for (auto &p : i.p) grow(p); sketchWalls |= i.kind == "wall"; }
            if (titled) for (auto &i : v.sk.items) if (i.kind == "stream") followSurvey(v.sc, v.section, i);
            if (v.sk.rms >= 0) c.out.summary.push_back({v.id == "plan" ? "plan_sketch_misfit_m" : "section_sketch_misfit_m", num(v.sk.rms, 2)});
        }
        hiddenButSketched(c, r, v.sc, v.section, v.sk.items, hidden);
        addNoteSigns(c, v, noted, r, v.section ? azimuth : 90);
    }

    if (titled && (detail || c.has("around"))) return writeDetails(c, r, comp, views, antet, style, {path, scale, pw, ph, detail, dw, dh});
    if (titled) {
        std::string svg;
        if ((code = drawSheet(c, r, comp, views, antet, style, scale, pw, ph, svg))) return code;
        code = writeSheet(c, path, svg);
        if (code == OK) c.out.summary.insert(c.out.summary.begin(), {"file", quoted(path)});
        return code;
    }

    CrossCuts cuts;
    {
        long from = highestStation(r, comp);
        for (auto &s : r.stations) if (s.component == comp && text(stationName(r, s.id)) == c.get("zero")) from = s.id;
        if ((code = cuts.find(c, r, comp, views, from, c.get("cuts", "drawn")))) return code;
    }
    cuts.shrink = scale > 0;
    const size_t wanted = cuts.all.size();

    // Scale and page
    static const double scales[] = {10, 20, 25, 50, 100, 200, 250, 500, 1000, 2000, 2500, 5000, 10000, 20000, 25000, 50000, 100000};
    auto fits = [&](double w, double h, double s) { return arrange(views, cuts, w, h, s); };
    auto largest = [&](double w, double h) { for (double s : scales) if (fits(w, h, s)) return s; return 0.0; };
    const double page[] = {pw, ph}, asked = scale;
    for (;; pw = page[0], ph = page[1], scale = asked) {   // cross sections nobody asked for give way
        std::string error;
        auto fewer = [&](double w, double h) { if (cuts.empty()) return ""; cuts.off = true; const bool would = scale ? fits(w, h, scale) : largest(w, h) > 0; cuts.off = false; return would ? "; or ask for fewer cross sections (--cuts)" : ""; };
        auto usual = [&] {
            const double a = largest(420, 297), b = largest(297, 420);
            const bool up = b && (!a || b < a);
            pw = up ? 297 : 420; ph = up ? 420 : 297; scale = up ? b : a;
            for (bool tall : {false, true}) if (scale && pw > 210 && ph > 210 && fits(tall ? 210 : 297, tall ? 297 : 210, scale)) { pw = tall ? 210 : 297; ph = tall ? 297 : 210; }
        };
        if (!pw && scale) {
            for (auto &p : papers) if (!pw) { if (fits(p.w, p.h, scale)) { pw = p.w; ph = p.h; } else if (fits(p.h, p.w, scale)) { pw = p.h; ph = p.w; } }
            if (!pw) error = "the drawing is larger than A0 at 1:" + plain(scale) + "; use a smaller scale, --views plan, or --page WxH in mm" + fewer(1189, 841);
        }
        else if (!pw) {
            cuts.off = true;
            usual();
            const double alone = scale;
            cuts.off = false;
            if (!cuts.empty()) {
                usual();
                for (int i = 3; i < 5 && !(scale && scale <= 1.5 * alone); i++) for (bool tall : {false, true}) {   // rather a larger page, up to A1, than a much smaller plan
                    const double w = tall ? papers[i].h : papers[i].w, h = tall ? papers[i].w : papers[i].h, n = largest(w, h);
                    if (n && (!scale || n < scale)) { scale = n; pw = w; ph = h; }
                }
            }
        }
        else if (!scale) scale = largest(pw, ph);
        if (error.empty() && (!scale || !fits(pw, ph, scale))) {
            const double s = largest(pw, ph);
            error = "the drawing does not fit the page" + (s ? "; the largest scale that fits is 1:" + plain(s) : std::string()) + fewer(pw, ph);
        }
        if (error.empty()) break;
        if (!cuts.giveWay()) return c.fail(error, USAGE_ERROR);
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
    o.begin(pw, ph, title);
    o.open("page", word("Page", "Sayfa"));
    o.add("<rect width=\"" + mm(pw) + "\" height=\"" + mm(ph) + "\" fill=\"#ffffff\"/>");
    o.close();

    long omitted = 0;
    std::map<std::string, bool> lines;         // line kinds on the sheet
    Symbols signs(c.get("symbols"));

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
        const double side = v.section && fabs(v.lo.x) > 5000 ? floor(v.lo.x / grid) * grid : 0;   // distances along a section mean nothing far from 0
        Svg g;
        g.depth = 4;
        for (double i = ceil(x0 / grid); i * grid <= x1; i++) { double x = ox + i * grid * k; o.line(x, v.y, x, v.y + v.h); if (x > v.x + 12 && x < v.x + v.w - 4) g.write(x, v.y + v.h - 1.2, 1.9, plain(i * grid - side), " text-anchor=\"middle\""); }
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
            for (auto &i : v.sk.items) if (i.kind == "area" || i.kind == "floor") {
                std::vector<std::vector<Line>> where;
                std::vector<Line> outline;
                for (auto &l : v.walls) { Line q; for (auto &p : l) q.push_back(on(p)); outline.push_back(q); }
                if (i.kind == "area") { Line q; for (auto &p : i.p) q.push_back(on(p)); where.push_back({flattened(q, true)}); }
                else if (outline.empty()) continue;
                if (!outline.empty()) where.push_back(outline);
                drawGround(o, i.name, where, 1);
                lines["ground " + i.name] = true;
            }
            for (auto &i : v.sk.items) if (i.kind == "climate") { Vec p = on(i.p[0]); o.write(p.x, p.y, 2.2, plain(i.size) + " °C, " + plain(i.turn) + " %", " stroke=\"none\" fill=\"#1a1a1a\" text-anchor=\"middle\""); }
            for (auto &i : v.sk.items) if (i.kind == "water" || i.kind == "block") { o.add("<path d=\"" + path(i.p, true) + "\" " + (i.kind == "water" ? "fill=\"#cfe3f1\" stroke=\"#3b7ba8\"" : "fill=\"#ffffff\"") + "/>"); lines[i.kind] = true; }
            for (auto &i : v.sk.items) {
                if (i.kind == "symbol" || i.kind == "text" || i.kind == "water" || i.kind == "block" || i.kind == "area" || i.kind == "floor" || i.kind == "climate") continue;
                if (i.kind == "stream") { Line q; for (auto &p : i.p) q.push_back(on(p)); drawStream(o, q, 1, " stroke=\"#3b7ba8\" stroke-width=\"0.25\""); lines[i.kind] = true; continue; }
                if (i.kind == "boulder") { Line q; for (auto &p : i.p) q.push_back(on(p)); o.add("<path d=\"" + curve(q, true) + boulderMarks(q, 1) + "\"/>"); lines[i.kind] = true; continue; }
                const char *style = i.kind == "wall" ? " stroke-width=\"0.5\"" : i.kind == "presumed" ? " stroke-width=\"0.5\" stroke-dasharray=\"2 1.2\"" : i.kind == "contour" ? " stroke=\"#8a6d3b\" stroke-width=\"0.15\"" :
                                    i.kind == "sling" ? " stroke=\"#e2001a\" stroke-width=\"0.3\"" : i.kind == "ceiling" ? " stroke-dasharray=\"0.1 0.8\" stroke-width=\"0.3\"" : "";
                o.add("<path d=\"" + path(i.p, i.closed) + "\"" + style + "/>");
                lines[i.kind] = true;
                if (i.kind != "step") continue;
                Line q;
                for (auto &p : i.p) q.push_back(on(p));
                drawSteps(o, q, i.closed);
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
        std::vector<Box> taken;
        auto hits = [&](const Box &a) { int n = 0; for (auto &b : taken) n += a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1; return n; };
        for (auto &i : v.sk.items) if (i.kind == "symbol") for (auto &q : i.p) {
            Vec p = on(q);
            const double z = i.size > 0 ? i.size : i.big ? 5.3 : 4;
            if (i.loose) {   // not on top of another one from the same note
                std::vector<Line> inside;
                for (auto &l : v.walls) { Line o_; for (auto &w : l) o_.push_back(on(w)); inside.push_back(o_); }
                int best = 1000;
                Vec at = p;
                for (double f : {0.0, 4.8, 7.0}) for (int n = 0; n < (f > 0 ? 8 : 1); n++) {
                    const Vec m = p + Vec(f * cos(n * M_PI / 4), f * sin(n * M_PI / 4));
                    const int score = 10 * hits({m.x - z / 2, m.y - z / 2, m.x + z / 2, m.y + z / 2}) + (f > 0 && !inside.empty() && !insideLines(m, inside) ? 5 : 0);
                    if (score < best) { best = score; at = m; }
                }
                p = at;
            }
            signs.place(o, i.name, p.x, p.y, z, i.turn);
            taken.push_back({p.x - z / 2, p.y - z / 2, p.x + z / 2, p.y + z / 2});
        }
        o.close();

        // Names and depths, where there is room.
        const size_t below = o.s.size();
        o.open(v.id + "-labels", word("Station labels", "İstasyon etiketleri"));
        for (auto &i : v.sk.items) if (i.kind == "text") { Vec p = on(i.p[0]); double w = textWidth(i.words, 2.6); taken.push_back({p.x - w / 2, p.y - 2.6, p.x + w / 2, p.y + 0.8}); }
        for (auto &kv : v.sc.at) { Vec p = on(flat(kv.second)); taken.push_back({p.x - 0.6, p.y - 0.6, p.x + 0.6, p.y + 0.6}); }
        std::vector<Vec> ink;
        for (auto &l : v.sc.legs) { Vec a = on(flat(l.a)), b = on(flat(l.b)); int n = std::min(200, (int)norm(b - a) + 1); for (int i = 0; i <= n; i++) ink.push_back(a + (b - a) * ((double)i / n)); }
        for (auto &l : v.sc.cuts) { Vec a = on(flat(v.section ? l.down : l.left)), b = on(flat(v.section ? l.up : l.right)); int n = std::min(200, (int)norm(b - a) + 1); for (int i = 0; i <= n; i++) ink.push_back(a + (b - a) * ((double)i / n)); }
        auto trace = [&](const Line &l, bool closed) { Line q; for (auto &p : l) q.push_back(on(p)); Vec last(-1e9, 0); for (auto &p : flattened(q, closed)) if (norm(p - last) > 0.8) { ink.push_back(p); last = p; } };
        for (auto &l : v.walls) trace(l, true);
        for (auto &i : v.sk.items) if (i.kind != "symbol" && i.kind != "text" && i.kind != "area" && i.kind != "floor" && i.kind != "climate") trace(i.p, i.closed);
        if (!v.section && !cuts.empty()) {
            std::vector<Line> walls;
            for (auto &i : v.sk.items) if (i.kind == "wall") { Line q; for (auto &p : i.p) q.push_back(on(p)); walls.push_back(flattened(q, i.closed)); }
            taken.push_back({v.x, v.y, v.x + 4 + textWidth(v.title, 3.2), v.y + 6.5});
            taken.push_back({v.x + v.w - 12, v.y + 4, v.x + v.w - 4, v.y + 19});
            Svg m;
            m.depth = o.depth - 1;
            cuts.marks(m, v, on, 1, walls, ink, taken);
            o.s.insert(below, m.s);
        }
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
                if (!cuts.empty() && !v.section) {   // nor should its line run through the name of a cross section
                    const Vec e = Vec(std::min(b.x1, std::max(b.x0, p.x)), std::min(b.y1, std::max(b.y0, p.y))) - p;
                    for (auto &t : taken) for (int i = 5; norm(e) > 2.5 && i <= 20; i++) { const Vec q = p + e * (i / 20.0); if (q.x > t.x0 && q.x < t.x1 && q.y > t.y0 && q.y < t.y1 && !(p.x >= t.x0 && p.x <= t.x1 && p.y >= t.y0 && p.y <= t.y1)) { score += 6; break; } }
                }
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
    std::set<std::string> inCuts;
    if (!cuts.empty()) cuts.draw(o, signs, scale, 1, inCuts);
    for (auto &e : inCuts) if (e != "line" && e.compare(0, 7, "symbol ")) lines[e] = true;
    if (!cuts.empty()) lines["cut"] = true;
    if (cuts.count(true)) lines["cut drawn"] = true;
    if (cuts.count(false)) lines[cuts.count(true) ? "cut estimate" : "cut only estimate"] = true;
    if ((code = signs.check(c))) return code;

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
        {"stream", "Stream", "Su akışı", "stroke=\"#3b7ba8\" stroke-width=\"0.25\""},
        {"boulder", "Boulder", "Blok", "stroke=\"#1a1a1a\" stroke-width=\"0.2\""},
        {"rope", "Rope", "İp", "stroke=\"#1a1a1a\" stroke-width=\"0.2\""}, {"sling", "Sling, natural anchor", "Doğal bağlantı, perlon", "stroke=\"#e2001a\" stroke-width=\"0.3\""},
        {"splay", "Wall shot", "Duvar atışı", "stroke=\"#6c5aa8\" stroke-width=\"0.25\" stroke-dasharray=\"0.8 0.6\""}};
    double lx = MARGIN + third + 2, ly = fy + 6;
    const double letters = !cuts.empty() && lines.size() + signs.used.size() > 5 ? std::min(2.3, (third / 2 - 11) / 13) : 2.3;   // two columns on a narrow page
    auto entry = [&](const std::string &label) { o.write(lx + 10, ly + 0.8, letters, label); ly += 4.6; if (ly > fy + fh - 2) { ly = fy + 6; lx += third / 2; } };
    o.line(lx, ly, lx + 8, ly, " stroke=\"#c0392b\" stroke-width=\"0.25\"");
    o.add("<circle cx=\"" + mm(lx + 4) + "\" cy=\"" + mm(ly) + "\" r=\"0.6\" fill=\"#c0392b\"/>");
    entry(word("Survey shots and stations", "Ölçüm hattı ve istasyonlar"));
    for (auto &e : keys) if (lines.count(e.kind)) {
        o.line(lx, ly, lx + 8, ly, std::string(" ") + e.draw);
        if (!strcmp(e.kind, "step")) for (int i = 0; i < 5; i++) o.line(lx + 0.8 + i * 1.6, ly, lx + 0.8 + i * 1.6, ly + 1.3, " stroke=\"#1a1a1a\" stroke-width=\"0.2\"");
        entry(word(e.en, e.tr));
    }
    if (lines.count("cut")) {
        const std::string t = cuts.byStation ? cuts.all[0].name : "A", style = " text-anchor=\"middle\" font-weight=\"bold\"";
        const double z = std::min(2.0, 3.6 / textWidth(t + "'", 1));
        o.line(lx, ly + 1, lx + 2.6, ly + 1, " stroke=\"#1a1a1a\" stroke-width=\"0.4\"");
        o.line(lx + 5.4, ly + 1, lx + 8, ly + 1, " stroke=\"#1a1a1a\" stroke-width=\"0.4\"");
        o.write(lx + 1.3, ly + 0.2, z, t, style);
        o.write(lx + 6.7, ly + 0.2, z, t + "'", style);
        entry(cuts.byStation ? word("Section, by station", "Kesit, istasyon adıyla") : word("Place of a section", "Kesit yeri"));
    }
    for (auto &e : {std::make_pair("cut drawn", " fill=\"none\" stroke=\"#1a1a1a\" stroke-width=\"0.5\""), std::make_pair("cut estimate", " fill=\"none\" stroke=\"#1a1a1a\" stroke-width=\"0.3\" stroke-dasharray=\"1.2 0.8\""),
                    std::make_pair("cut only estimate", " fill=\"#f1ede3\" stroke=\"#1a1a1a\" stroke-width=\"0.5\"")}) if (lines.count(e.first)) {
        o.add("<path transform=\"translate(" + mm(lx + 4) + " " + mm(ly) + ")\" d=\"M-3 .3C-3 -1.4 -.8 -2 .8 -1.7S3 -.3 3 .8S.8 1.9 -.6 1.7S-3 1.4 -3 .3Z\"" + e.second + "/>");
        entry(!strcmp(e.first, "cut drawn") ? word("Section from the sketch", "Kesit (krokiden)") : word("Section, LRUD estimate", "Kesit (LRUD tahmini)"));
    }
    for (const Ground *g = grounds; g->name; g++) if (lines.count(std::string("ground ") + g->name)) {
        const double y = ly;
        drawGround(o, g->name, {{{{lx, y - 1.9}, {lx + 8, y - 1.9}, {lx + 8, y + 1.9}, {lx, y + 1.9}}}}, 0.7);
        o.rect(lx, y - 1.9, 8, 3.8, " fill=\"none\" stroke=\"#1a1a1a\" stroke-width=\"0.15\"");
        entry(word(g->en, g->tr));
    }
    for (auto &kv : std::map<std::string, std::string>(signs.used)) {
        signs.place(o, kv.first, lx + 4, ly, 3.4, 0);
        entry(symbolLabel(kv.first, tr));
    }
    o.close();
    o.s += "</svg>\n";

    if ((code = writeSheet(c, path, o.s))) return code;
    if (!c.branch->inherited(1 << 6)) c.out.diags.push_back({"info", "", "The project does not derive declination from dates, so north on the sheet is magnetic unless the surveys set DECL= themselves", 0, 0});
    if (omitted) c.out.diags.push_back({"info", "", str(omitted) + " station labels were left out for lack of room; a larger scale shows more", 0, 0});
    auto add = [&](const char *key, const std::string &v) { c.out.summary.push_back({key, v}); };
    add("file", quoted(path));
    add("scale", quoted("1:" + plain(scale)));
    add("page_mm", quoted(mm(pw) + "x" + mm(ph)));
    add("grid_m", plain(grid));
    for (auto &v : views) add(v.section ? "section" : "plan", quoted(v.title));
    cuts.report(c, r, scale);
    if (cuts.all.size() < wanted) c.out.diags.push_back({"info", "", str((long)(wanted - cuts.all.size())) + " of the cross sections chosen by the program found no room and were left out", 0, 0});
    return OK;
}
