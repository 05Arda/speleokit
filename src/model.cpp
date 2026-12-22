// model: the passage as a closed surface, as a page for the browser, in glTF binary, OBJ or STL.
#include <algorithm>
#include <math.h>
#include <set>
#include <sstream>
#include <string.h>
#include <sys/stat.h>
#include "formations.h"
#include "natural.h"
#include "output.h"

static std::string f6(double v) { char b[40]; snprintf(b, sizeof(b), "%.5g", v); return b; }
static void put32(std::string &s, uint32_t v) { s.append((const char *)&v, 4); }
static void putf(std::string &s, double v) { float f = (float)v; s.append((const char *)&f, 4); }

// Rooms and formations. Positions are a station plus metres east and north of it.
static int addFeatures(Command &c, const std::string &path, const Result &r, const Scene &sc, Field &field, unsigned seed, std::vector<std::pair<std::string, Vec>> &added)
{
    FILE *f = fopen(path.c_str(), "r");
    if (!f) return c.fail("cannot read " + path, FAILURE);
    char buf[1024];
    long line = 0;
    int code = OK;
    while (code == OK && fgets(buf, sizeof(buf), f)) {
        line++;
        std::istringstream in(buf);
        std::string kind, station;
        if (!(in >> kind) || kind[0] == '#') continue;
        auto bad = [&](const std::string &m) { code = c.fail(path + " line " + str(line) + ": " + m, USAGE_ERROR); };
        double e, n, v[3];
        char comma;
        if (!(in >> station >> e >> comma >> n) || comma != ',') { bad("expected KIND STATION EAST,NORTH SIZE..."); break; }
        const int want = kind == "room" ? 3 : kind == "stalactite" || kind == "stalagmite" || kind == "crystal" ? 2 : kind == "column" || kind == "boulder" ? 1 : 0;
        if (!want) { bad("unknown kind " + kind + "; choose from room column stalactite stalagmite boulder crystal"); break; }
        for (int i = 0; i < want; i++) if (!(in >> v[i]) || !(v[i] > 0)) { bad(kind + " needs " + str(want) + " positive size" + (want > 1 ? "s" : "") + " in metres"); break; }
        std::string rest;
        if (code == OK && in >> rest) bad("unexpected " + rest);
        if (code) break;
        long id = 0;
        for (auto &s : r.stations) if (text(stationName(r, s.id)) == station && sc.at.count(s.id)) id = s.id;
        if (!id) { code = c.fail(path + " line " + str(line) + ": no station " + station, NOT_FOUND); break; }
        Vec p = sc.at.at(id) + Vec(e, n);
        added.push_back({kind == "boulder" ? "boulders" : kind, p});
        if (kind == "room") {
            field.add([&](const Vec &q) { Vec d = q - p; return (norm(Vec(d.x / v[0], d.y / v[1], d.z / v[2])) - 1) * std::min(v[0], std::min(v[1], v[2])); },
                      p - Vec(v[0], v[1], v[2]), p + Vec(v[0], v[1], v[2]));
            continue;
        }
        // Floor and roof here: from the open point nearest to the height of the station.
        const double step = field.cell;
        double open = 0;
        bool found = false;
        for (double d = 0; d < 30 && !found; d += step) for (double s : {d, -d}) if (!found && field.value(p + Vec(0, 0, s)) < 0) { found = true; open = s; }
        if (!found) { bad("that point is outside the passage"); break; }
        double lo = open, hi = open;
        while (field.value(p + Vec(0, 0, lo)) < 0) lo -= step;
        while (field.value(p + Vec(0, 0, hi)) < 0) hi += step;
        const double rad = v[want - 1];
        if (kind == "crystal") {
            Formation g;
            g.kind = Formation::CRYSTAL;
            g.seed = seed * 131 + (unsigned)line;
            g.height = v[0]; g.radius = rad;
            g.base = p + Vec(0, 0, lo);
            if (g.thin() < 1.2 * step) c.out.diags.push_back({"warning", path, "Crystals of this size are too thin for the grid of " + num(step, 2) + " m; use a smaller --cell", line, 0});
            field.remove([&](const Vec &q) { return g.solid(q); }, g.base - Vec(1.3 * rad, 1.3 * rad, 0.5 * rad + step), g.base + Vec(1.3 * rad, 1.3 * rad, g.height));
            continue;
        }
        if (rad < 1.5 * step) c.out.diags.push_back({"warning", path, "A radius of " + num(rad, 2) + " m is too small for the grid of " + num(step, 2) + " m; use a smaller --cell", line, 0});
        double z0 = p.z + lo - step, z1 = p.z + hi + step;
        std::function<double(const Vec &)> solid;
        if (kind == "column") solid = [=](const Vec &q) {
            double h = std::min(1.0, std::max(0.0, (q.z - z0) / (z1 - z0))), w = rad * (1 + 0.8 * pow(fabs(2 * h - 1), 3));
            return std::max(hypot(q.x - p.x, q.y - p.y) - w, std::max(z0 - q.z, q.z - z1));
        };
        else if (kind == "boulder") { Vec m = p + Vec(0, 0, lo + rad * 0.4); solid = [=](const Vec &q) { Vec d = q - m; d.z *= 1.4; return norm(d) - rad; }; z0 = m.z - rad; z1 = m.z + rad; }
        else {
            const bool down = kind == "stalactite";
            const double base = down ? z1 : z0, h = v[0] + step;
            solid = [=](const Vec &q) {
                double s = (down ? base - q.z : q.z - base) / h, w = rad * (1 - std::max(0.0, s));
                return std::max((hypot(q.x - p.x, q.y - p.y) - w) * h / hypot(h, rad), std::max(-s, s - 1) * h);
            };
            if (down) z0 = z1 - h; else z1 = z0 + h;
        }
        field.remove(solid, Vec(p.x - 2 * rad, p.y - 2 * rad, z0), Vec(p.x + 2 * rad, p.y + 2 * rad, z1));
    }
    fclose(f);
    return code;
}

// Formations that somebody saw. Where they are comes from the notes and the sketch; how big they are, nobody wrote down.
// radius: of a boulder with an outline, else 0; any: one of an area of blocks; station: somewhere at the station, not just at this point
struct Seen { std::string sign; Vec at; bool big, station; double radius; bool any = false; std::string who = ""; double tall = 0, wide = 0; bool placed = false; };   // who: STATION=SIGN; tall, wide, placed: from a fact
static bool stands(const std::string &sign) { for (const char *s : {"stalactite", "stalagmite", "straws", "column", "boulders", "crystal"}) if (sign == s) return true; return false; }

// What the output says about them: "" or a list.
struct Report {
    long lost = 0, assumed = 0;
    std::string cut, sized, gone, moved, columns;
    static void add(std::string &list, const std::string &s) { list += (list.empty() ? "" : "; ") + s; }
};

static void collectSketch(const Sketch &sk, const Scene &sc, unsigned seed, std::vector<Seen> &out)
{
    // The height of the survey line nearest to a point of the plan
    auto lift = [&](const Vec &p) {
        double best = 1e18, z = 0;
        for (auto &l : sc.legs) {
            const Vec d(l.b.x - l.a.x, l.b.y - l.a.y), w(p.x - l.a.x, p.y - l.a.y);
            const double dd = dot(d, d), s = dd > 0 ? std::min(1.0, std::max(0.0, dot(w, d) / dd)) : 0, far_ = norm(w - d * s);
            if (far_ < best) { best = far_; z = l.a.z + (l.b.z - l.a.z) * s; }
        }
        return Vec(p.x, p.y, z);
    };
    auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0; };
    for (auto &i : sk.items) {
        if (i.kind == "symbol") for (auto &p : i.p) out.push_back({i.name, lift(p), false, false, 0});
        if (i.kind != "boulder" && !(i.kind == "area" && i.name == "blocks")) continue;
        const Line l = flattened(i.p, true);
        double area = 0;
        Vec lo(1e18, 1e18), hi(-1e18, -1e18), m;
        for (size_t n = 0; n < l.size(); n++) {
            const Vec &a = l[n], &b = l[(n + 1) % l.size()];
            area += ((a.x - l[0].x) * (b.y - l[0].y) - (b.x - l[0].x) * (a.y - l[0].y)) / 2;
            m = m + a * (1.0 / l.size());
            lo = Vec(std::min(lo.x, a.x), std::min(lo.y, a.y)); hi = Vec(std::max(hi.x, a.x), std::max(hi.y, a.y));
        }
        area = fabs(area);
        if (i.kind == "boulder") { out.push_back({"boulders", lift(m), false, false, sqrt(area / M_PI)}); continue; }
        const long want = std::min(80L, std::max(1L, (long)(area / 1.5)));
        for (long n = 0, tries = 0; n < want && tries < 40 * want; tries++) {
            const Vec p(lo.x + rnd() * (hi.x - lo.x), lo.y + rnd() * (hi.y - lo.y));
            if (!insideLines(p, {l})) continue;
            out.push_back({"boulders", lift(p), false, false, 0.2 + 0.4 * rnd(), true});
            n++;
        }
    }
}

// Puts them on the floor or the roof of the passage.
static std::vector<Formation> standUp(const std::vector<Seen> &seen, const Field &field, unsigned seed, Report &rep)
{
    std::vector<Formation> out;
    const double step = field.cell / 2;
    unsigned n = 0;
    for (auto &s : seen) {
        n++;
        const bool down = s.sign == "stalactite" || s.sign == "straws", stone = s.sign == "boulders", column = s.sign == "column", crystal = s.sign == "crystal";
        if (!stands(s.sign)) continue;
        Vec p = s.at;
        double lo = 0, hi = 0;
        auto find = [&](const Vec &q) {
            for (double d = 0; d < 6; d += step) for (double k : {d, -d}) if (field.exact(q + Vec(0, 0, k)) < 0) {
                lo = hi = k;
                while (lo > -60 && field.exact(q + Vec(0, 0, lo - step)) < 0) lo -= step;
                while (hi < 60 && field.exact(q + Vec(0, 0, hi + step)) < 0) hi += step;
                return true;
            }
            return false;
        };
        auto beside = [&](double least, double most) {   // the nearest place with a passage, on its roomier side
            for (double d = least; d <= most; d += 0.25) {
                double best = 0;
                Vec at;
                for (int k = 0; k < 16; k++) { const Vec q = s.at + Vec(d * cos(k * M_PI / 8), d * sin(k * M_PI / 8)); const double v = field.exact(q); if (v < best) { best = v; at = q; } }
                if (best < 0 && find(at)) { p = at; return true; }
            }
            return false;
        };
        if (!find(p) && !beside(0.25, 2)) { if (s.placed) Report::add(rep.gone, s.who); else rep.lost++; continue; }
        if (s.placed && norm(p - s.at) > 0.01) Report::add(rep.moved, s.who + " by " + num(norm(p - s.at), 1) + " m");
        double space = hi - lo;
        const double under = -lo, over = hi;             // from the station to floor and roof
        Formation f;
        f.seed = seed * 131 + n;
        auto aside = [&](double r) { const double floor_ = lo, roof_ = hi; const Vec was = p; if (beside(r + 0.2, r + 1.5)) { space = hi - lo; return; } p = was; lo = floor_; hi = roof_; };
        // A known height is kept: where it does not fit, the nearest place where it does; if there is none, it is cut down.
        double tall = s.tall;
        auto fitIn = [&](double r) {
            if (!(tall > 0)) return;
            auto high = [&] { return hi - lo + 2 * step >= tall; };
            const Vec was = p;
            const double lo0 = lo, hi0 = hi;
            bool good = high();
            if (!good && s.station) for (double d = std::max(0.25, r); d < r + 3 && !good; d += 0.25) for (int k = 0; k < 16 && !good; k++) {
                const Vec q = s.at + Vec(d * cos(k * M_PI / 8), d * sin(k * M_PI / 8));
                if (find(q) && lo < 1.5 && hi > -1.5 && high()) { p = q; good = true; }
            }
            if (!good && s.station && find(s.at) && high()) { p = s.at; good = true; }
            if (!good) { p = was; lo = lo0; hi = hi0; tall = hi - lo + step; Report::add(rep.cut, s.who + " to " + plain(round(tall * 100) / 100) + " m"); }
            space = hi - lo;
        };
        // A given size is the real one, whatever shape the seed makes.
        const bool known = s.tall > 0 || s.wide > 0;
        if (stone && known) {
            f.kind = Formation::BOULDER;
            f.radius = s.wide > 0 ? s.wide : s.radius > 0 ? s.radius : s.tall / 1.2;
            if (s.station && under < 1.5 * std::max(f.radius, s.tall)) aside(f.radius);
            fitIn(f.radius);
            f.height = tall > 0 ? tall : std::min(1.2 * f.radius, 0.9 * space);
            f.fit(f.radius, 1.4 * f.height);   // the rest is in the floor
            f.base = p + Vec(0, 0, lo + f.height - f.top());
        }
        else if (stone) {
            f.kind = Formation::BOULDER;
            f.radius = std::min(s.radius > 0 ? s.radius : s.big ? 1.4 : 0.45, 0.45 * space);
            if (s.station && !s.radius && under < 1.5 * f.radius) aside(f.radius);
            // On the floor, not on the slope of the wall: around it the ground is about as high.
            auto level = [&](const Vec &q) {
                for (int k = 0; k < 8; k++) {
                    const Vec e = q + Vec(f.radius * cos(k * M_PI / 4), f.radius * sin(k * M_PI / 4));
                    if (field.exact(e + Vec(0, 0, lo + 1.1 * f.radius)) >= 0 || field.exact(e + Vec(0, 0, lo - 0.9 * f.radius)) < 0) return false;
                }
                return true;
            };
            const Vec first = p;
            const double lo0 = lo, hi0 = hi;
            bool good = level(p);
            for (double d = 0.3; d < 2.6 && !good; d += 0.3) for (int k = 0; k < 12 && !good; k++) {
                const Vec q = first + Vec(d * cos(k * M_PI / 6), d * sin(k * M_PI / 6));
                if (find(q) && level(q)) { p = q; good = true; }
            }
            if (!good && s.any) continue;
            if (!good) { p = first; lo = lo0; hi = hi0; }
            f.height = f.radius;
            f.base = p + Vec(0, 0, lo + 0.35 * f.radius);
        }
        else if (column) {
            f.kind = Formation::COLUMN;
            f.radius = std::min(0.8, 0.05 + 0.06 * space) * (s.big ? 1.8 : 1);
            if (s.station) aside(1.4 * f.radius);
            f.height = hi - lo;
            f.base = p + Vec(0, 0, lo);
            if (s.wide > 0) { double mean = 0; for (int k = 0; k <= 20; k++) mean += f.width(k / 20.0) / f.radius / 21; f.radius = s.wide / mean; }
            if (s.tall > 0 && fabs(s.tall - f.height) > 0.1 * s.tall + 2 * step) Report::add(rep.columns, s.who + ", " + num(f.height, 1) + " m");
        }
        else if (crystal) {
            f.kind = Formation::CRYSTAL;
            f.height = std::min(s.big ? 0.9 : 0.35, 0.4 * space);
            f.radius = s.wide > 0 ? s.wide : 0.7 * (tall > 0 ? tall : f.height);
            if (s.station) aside(f.radius);
            fitIn(f.radius);
            if (tall > 0) { f.height = tall; if (!(s.wide > 0)) f.radius = std::min(f.radius, 0.7 * tall); }   // tall may be cut down by now
            f.base = p + Vec(0, 0, lo);
        }
        else {
            f.kind = down ? Formation::STALACTITE : Formation::STALAGMITE;
            f.height = tall > 0 ? tall : std::min(s.big ? 4.0 : 1.2, (s.big ? 0.7 : 0.4) * space);
            const double thick = down ? 0.10 : 0.16;
            const double reach = down ? over : under;
            if (s.station && p.x == s.at.x && p.y == s.at.y) {   // the station was on its tip, if that is possible
                if (tall > 0 ? fabs(reach - tall) < 0.2 * tall : reach > 0.25 && reach < 0.8 * space) f.height = tall > 0 ? tall : reach;
                else aside(std::max(0.3, s.wide > 0 ? s.wide : thick * tall));
            }
            fitIn(std::max(0.3, s.wide > 0 ? s.wide : thick * tall));
            if (tall > 0) f.height = tall;
            f.radius = std::max(0.05, thick * f.height);
            if (s.wide > 0 && s.sign != "straws") f.radius *= s.wide / f.width(0);
            f.base = p + Vec(0, 0, down ? hi : lo);
        }
        if (!known) rep.assumed++;
        else Report::add(rep.sized, s.who + " " + (s.tall > 0 && !column ? "height " + plain(round(f.height * 100) / 100) + " m" : "") + (s.wide > 0 ? (s.tall > 0 && !column ? ", radius " : "radius ") + plain(round(s.wide * 100) / 100) + " m" : ""));
        if (s.sign != "straws") { out.push_back(f); continue; }
        for (int k = 0; k < 6; k++) {
            Formation g = f;
            g.seed += k * 17;
            g.radius = 0.015;
            g.height = (tall > 0 ? tall / 0.99 : std::min(0.5, 0.4 * space)) * (0.6 + 0.13 * (k * 5 % 4));
            const double spread = s.wide > 0 ? s.wide : 0.14;
            g.base = f.base + Vec(spread * cos(k * 2.1), spread * sin(k * 2.1));
            out.push_back(g);
        }
    }
    return out;
}

static const char viewer[] =
#include "../build/gen/viewer.inc"
;

struct Model {
    std::string title;
    std::vector<Mesh> meshes;
    std::vector<std::pair<Vec, Vec>> lines, splays;
    std::vector<std::pair<std::string, Vec>> stations;
    std::vector<Vec> stand;             // where to look around at each station: not with the nose on the wall
    Vec origin, lo, hi;
    bool natural = false;
    int forms = 0;                      // 1: formations from notes and sketch, 2: invented ones
    double length = 0;
};

static std::string glb(const Model &m)   // glTF: y up, x east, z south
{
    std::string bin, views, accessors, meshes, nodes, kids, top;
    int count = 0;
    auto acc = [&](const std::function<void()> &fill, int type, size_t n, const char *shape, bool bounds, bool index = false) {
        const size_t from = bin.size();
        fill();
        views += (count ? "," : "") + std::string("{\"buffer\":0,\"byteOffset\":") + str((long)from) + ",\"byteLength\":" + str((long)(bin.size() - from)) + ",\"target\":" + (index ? "34963" : "34962") + "}";
        accessors += (count ? "," : "") + std::string("{\"bufferView\":") + str(count) + ",\"componentType\":" + str(type) + ",\"count\":" + str((long)n) + ",\"type\":\"" + shape + "\"";
        if (bounds) {   // exact single precision, as the format requires
            float mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f}, q[3];
            for (size_t i = 0; i < n; i++) { memcpy(q, bin.data() + from + 12 * i, 12); for (int k = 0; k < 3; k++) { mn[k] = std::min(mn[k], q[k]); mx[k] = std::max(mx[k], q[k]); } }
            char s[200];
            snprintf(s, sizeof(s), ",\"min\":[%.9g,%.9g,%.9g],\"max\":[%.9g,%.9g,%.9g]", mn[0], mn[1], mn[2], mx[0], mx[1], mx[2]);
            accessors += s;
        }
        accessors += "}";
        return str(count++);
    };
    auto put = [&](const Vec &q) { putf(bin, q.x); putf(bin, q.z); putf(bin, -q.y); };
    auto vec = [](const Vec &v) { return "[" + f6(v.x) + "," + f6(v.z) + "," + f6(-v.y) + "]"; };
    int meshCount = 0, nodeCount = 0;
    auto node = [&](const std::string &name, const std::string &primitive) {
        meshes += (meshCount ? "," : "") + std::string("{\"name\":") + quoted(name) + ",\"primitives\":[" + primitive + "]}";
        nodes += (nodeCount ? "," : "") + std::string("{\"name\":") + quoted(name) + ",\"mesh\":" + str(meshCount++) + "}";
        top += (nodeCount ? "," : "") + str(nodeCount);
        nodeCount++;
    };
    for (auto &a : m.meshes) {
        const std::string p = acc([&] { for (auto &q : a.p) put(q); }, 5126, a.p.size(), "VEC3", true);
        const std::string n = acc([&] { for (auto &q : a.normal) put(q); }, 5126, a.p.size(), "VEC3", false);
        const std::string k = acc([&] { for (float v : a.rgb) putf(bin, pow(v, 2.2)); }, 5126, a.p.size(), "VEC3", false);
        const std::string i = acc([&] { for (uint32_t v : a.t) put32(bin, v); }, 5125, a.t.size(), "SCALAR", false, true);
        node(a.name, "{\"attributes\":{\"POSITION\":" + p + ",\"NORMAL\":" + n + ",\"COLOR_0\":" + k + "},\"indices\":" + i + ",\"material\":" + (a.calcite ? "2" : "0") + "}");
    }
    if (!m.lines.empty()) node("Centerline", "{\"attributes\":{\"POSITION\":" + acc([&] { for (auto &l : m.lines) { put(l.first); put(l.second); } }, 5126, m.lines.size() * 2, "VEC3", true) + "},\"mode\":1,\"material\":1}");
    for (auto &s : m.stations) { nodes += ",{\"name\":" + quoted("Station " + s.first) + ",\"translation\":" + vec(s.second) + "}"; kids += (kids.empty() ? "" : ",") + str(nodeCount++); }
    std::string js = "{\"asset\":{\"version\":\"2.0\",\"generator\":\"speleokit\",\"extras\":{\"origin_east_north_up\":[" + num(m.origin.x) + "," + num(m.origin.y) + "," + num(m.origin.z) + "]" +
        (m.natural ? ",\"note\":\"Only stations, shots and LRUD points are measured. Relief is invented, and so are the formations in the mesh of that name.\"" : "") + "}},\"scene\":0,\"scenes\":[{\"name\":" + quoted(m.title) + ",\"nodes\":[" + top + "," + str(nodeCount) + "]}],\"nodes\":[" +
        nodes + ",{\"name\":\"Stations\",\"children\":[" + kids + "]}],\"materials\":[{\"name\":\"Rock\",\"doubleSided\":true,\"pbrMetallicRoughness\":{\"metallicFactor\":0,\"roughnessFactor\":0.9}},"
        "{\"name\":\"Line\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.8,0.1,0.1,1],\"metallicFactor\":0}},{\"name\":\"Calcite\",\"doubleSided\":true,\"pbrMetallicRoughness\":{\"metallicFactor\":0,\"roughnessFactor\":0.45}}],\"meshes\":[" +
        meshes + "],\"accessors\":[" + accessors + "],\"bufferViews\":[" + views + "],\"buffers\":[{\"byteLength\":" + str((long)bin.size()) + "}]}";
    while (js.size() % 4) js += ' ';
    std::string data = "glTF";
    put32(data, 2);
    put32(data, (uint32_t)(28 + js.size() + bin.size()));
    put32(data, (uint32_t)js.size());
    data += "JSON" + js;
    put32(data, (uint32_t)bin.size());
    return data + std::string("BIN\0", 4) + bin;
}

static std::string base64(const std::string &s)
{
    static const char *k = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    o.reserve(s.size() * 4 / 3 + 4);
    for (size_t i = 0; i < s.size(); i += 3) {
        uint32_t v = 0;
        for (size_t n = 0; n < 3; n++) v = v << 8 | (i + n < s.size() ? (unsigned char)s[i + n] : 0);
        for (size_t n = 0; n < 4; n++) o += n <= std::min<size_t>(3, s.size() - i) ? k[v >> (18 - 6 * n) & 63] : '=';
    }
    return o;
}

// One page with the model and everything needed to show it: no network, no other files.
static std::string page(const Model &m, const std::string &lang)
{
    auto vec = [](const Vec &v) { return num(v.x) + "," + num(v.y) + "," + num(v.z); };
    std::string js = "{\"title\":" + quoted(m.title) + ",\"lang\":" + quoted(lang) + ",\"natural\":" + (m.natural ? "true" : "false") + ",\"forms\":" + str((long)m.forms) + ",\"length\":" + num(m.length, 1) +
        ",\"lo\":[" + vec(m.lo) + "],\"hi\":[" + vec(m.hi) + "],\"stations\":[";
    for (size_t i = 0; i < m.stations.size(); i++) js += (i ? "," : "") + std::string("[") + quoted(m.stations[i].first) + "," + vec(m.stations[i].second) + "," + vec(m.stand[i]) + "]";
    for (auto l : {std::make_pair("lines", &m.lines), std::make_pair("splays", &m.splays)}) {
        js += std::string("],\"") + l.first + "\":[";
        for (size_t i = 0; i < l.second->size(); i++) js += (i ? "," : "") + vec((*l.second)[i].first) + "," + vec((*l.second)[i].second);
    }
    js += "],\"meshes\":[";
    for (size_t i = 0; i < m.meshes.size(); i++) {
        const Mesh &a = m.meshes[i];
        std::string p, n, k, t;
        const Vec d = m.hi - m.lo;
        auto u16 = [&](double v, double lo, double size) { const unsigned w = (unsigned)lround(std::min(1.0, std::max(0.0, size > 0 ? (v - lo) / size : 0)) * 65535); p += (char)w; p += (char)(w >> 8); };
        for (auto &q : a.p) { u16(q.x, m.lo.x, d.x); u16(q.y, m.lo.y, d.y); u16(q.z, m.lo.z, d.z); }
        for (auto &q : a.normal) for (double v : {q.x, q.y, q.z}) n += (char)(signed char)lround(v * 127);
        for (float v : a.rgb) k += (char)lround(std::min(1.0f, std::max(0.0f, v)) * 255);
        for (uint32_t v : a.t) put32(t, v);
        js += (i ? "," : "") + std::string("{\"calcite\":") + (a.calcite ? "true" : "false") + ",\"p\":\"" + base64(p) + "\",\"n\":\"" + base64(n) + "\",\"c\":\"" + base64(k) + "\",\"i\":\"" + base64(t) + "\"}";
    }
    js += "]}";
    std::string safe;   // no tag may end the script
    for (char ch : js) { if (ch == '<') safe += "\\u003c"; else safe += ch; }
    std::string title;
    for (char ch : m.title) { if (ch == '<') title += "&lt;"; else if (ch == '&') title += "&amp;"; else title += ch; }
    std::string out = viewer;
    auto fill = [&](const char *what, const std::string &with) { const size_t at = out.find(what); if (at != std::string::npos) out.replace(at, strlen(what), with); };
    fill("%TITLE%", title);
    fill("%DATA%", safe);
    return out;
}

// What an agent has to know about the shape: what is a guess, and where the ground is not where somebody stood.
// Under a station on a ledge or a block the measured depth is open beside it: finds the roomiest place within 4 m where the ground lies there.
static bool depthBeside(const Field &field, const Vec &p, Vec &at)
{
    const Vec up(0, 0, std::max(0.25, field.cell));
    double most = 0;
    for (int i = 0; i < 12; i++) for (double d = 0.4; d < 4; d += 0.4) {
        const Vec q = p + Vec(d * cos(i * M_PI / 6), d * sin(i * M_PI / 6));
        const double v = std::max(field.exact(q + up), field.exact(q + up * 3));
        if (field.exact(q + up) < 0 && field.exact(q - up) > 0 && (!most || v < most)) { most = std::min(v, -1e-9); at = q; }
    }
    return most < 0;
}

static void shapeReport(Command &c, const Result &r, const Scene &sc, const Field &field)
{
    auto name = [&](long id) { return text(stationName(r, id)); };
    auto list = [&](const std::vector<std::string> &v, size_t most) { std::string s; for (size_t i = 0; i < v.size() && i < most; i++) s += (i ? "; " : "") + v[i]; return s + (v.size() > most ? "; and " + str((long)(v.size() - most)) + " more" : ""); };
    auto add = [&](const char *k, long v) { c.out.summary.push_back({k, str(v)}); };
    auto say = [&](const char *severity, const std::string &m) { c.out.diags.push_back({severity, "", m, 0, 0}); };
    std::map<long, double> down;
    for (auto &k : sc.cuts) if (k.known[3]) { double &d = down.emplace(k.station, 0).first->second; d = std::max(d, sc.at.at(k.station).z - k.down.z); }
    const std::set<long> hanging(r.hanging.begin(), r.hanging.end());
    std::set<long> pitches(sc.pitches.begin(), sc.pitches.end());
    if (sc.splays.empty()) for (auto &l : sc.legs) if (fabs(l.a.z - l.b.z) > std::max(1.0, 0.7 * norm(l.b - l.a))) pitches.insert(l.a.z > l.b.z ? l.from : l.to);
    std::vector<std::pair<double, std::string>> off;
    long tested = 0;
    const double step = std::min(0.1, field.cell / 2);
    for (auto &d : down) {
        if (hanging.count(d.first) || pitches.count(d.first) || !sc.at.count(d.first)) continue;
        const Vec p = sc.at.at(d.first);
        const double want = groundUnder(d.second);
        double z = 0;
        if (field.exact(p) < 0) while (z < 200 && field.exact(p - Vec(0, 0, z + step)) < 0) z += step;
        else {   // on the wall: from the nearest open point over or under it
            double up = 0, low = 0;
            while (up < 3 && field.exact(p + Vec(0, 0, up)) >= 0) up += step;
            while (low < 3 && field.exact(p - Vec(0, 0, low)) >= 0) low += step;
            if (up <= low && up < 3) z = -up; else if (low < 3) { z = low; while (z < 200 && field.exact(p - Vec(0, 0, z + step)) < 0) z += step; }
        }
        tested++;
        if (fabs(z - want) > 1) off.push_back({-fabs(z - want), name(d.first) + " " + num(fabs(z - want), 1) + " m too " + (z > want ? "low" : "high")});
    }
    std::sort(off.begin(), off.end());
    std::vector<std::string> v;
    for (auto &o : off) v.push_back(o.second);
    if (sc.halls) add("halls_from_wall_shots", sc.halls);
    add("stations_with_ground_tested", tested);
    add("stations_with_ground_over_1_m_off", (long)off.size());
    if (!v.empty()) say("warning", "The ground of the model is more than 1 m from D of these stations: " + list(v, 12));
    v.clear();
    for (long id : sc.ledges) v.push_back(name(id));
    if (!v.empty()) say("info", "Estimated: a ledge or a block of rock under these stations, " + num(LEDGE, 2) + " m below them where D is well over 2 m, else at D. The measured depth is open beside it: " + list(v, 40) + ". For a station measured from the rope store: fact PROJECT \"station NAME\" hanging");
    v.clear();
    for (long id : sc.pitches) v.push_back(name(id));
    if (!v.empty()) say("info", "No ledge under these stations, because a shot goes down right there: " + list(v, 40));
    v.clear();
    for (auto &l : sc.legs) {   // somebody went there, so it has to be open
        const double len = norm(l.b - l.a);
        for (double d = 0; d < len; d += 0.25) {
            const double u = d / len, low = down.count(l.from) ? down[l.from] : 1, high = down.count(l.to) ? down[l.to] : 1;   // a station on the floor lies in the wall
            const double rock = field.exact(l.a + (l.b - l.a) * u);
            if (rock <= (low + (high - low) * u < 0.3 || d < 0.5 || len - d < 0.5 ? std::max(0.25, field.cell) : 0.02)) continue;
            v.push_back(name(l.from) + " to " + name(l.to));
            break;
        }
    }
    add("shots_through_rock", (long)v.size());
    if (!v.empty()) say("warning", "The model has rock across these shots: " + list(v, 12));
    std::vector<std::pair<double, std::string>> alone, joined;
    for (auto &h : sc.heights) {
        std::string who;
        for (long id : h.stations) who += (who.empty() ? "" : " ") + name(id);
        (h.alone ? alone : joined).push_back({-h.reach, who + " " + num(h.reach, 0) + (h.down ? " m down" : " m up")});
    }
    for (auto *k : {&alone, &joined}) {
        std::sort(k->begin(), k->end());
        v.clear();
        for (auto &h : *k) v.push_back(h.second);
        if (!v.empty()) say("info", (k == &alone ? "Estimated: a chimney or pit from a single shot, so its width is a guess: " : "High or deep shots that end near each other share one gallery: ") + list(v, 24));
    }
}

int cmdModel(Command &c)
{
    const std::string path = c.arg(1), in = c.arg(0);
    auto extension = [](const std::string &p) { const size_t dot = p.rfind('.'); std::string e = dot == std::string::npos ? "" : p.substr(dot + 1); for (char &ch : e) ch = (char)tolower(ch); return e; };
    const std::string ext = extension(path);
    if (ext != "html" && ext != "glb" && ext != "obj" && ext != "stl") return c.fail("the output is an .html, .glb, .obj or .stl file", USAGE_ERROR);
    double scale = 0;
    if (c.has("scale")) {
        std::string s = c.get("scale");
        if (!s.compare(0, 2, "1:")) s.erase(0, 2);
        scale = atof(s.c_str());
        if (!(scale > 0)) return c.fail("--scale is 1:N, for example 1:100", USAGE_ERROR);
        if (ext != "stl") return c.fail("--scale is for .stl; the other formats are in metres", USAGE_ERROR);
    }
    const bool natural = c.has("natural");
    for (const char *o : {"relief", "seed"}) if (c.has(o) && !natural) return c.fail(std::string("--") + o + " needs --natural", USAGE_ERROR);
    const std::string density = c.get("formations", natural ? "few" : "notes"), lang = c.get("lang");
    if (density != "notes" && density != "none" && density != "few" && density != "many") return c.fail("--formations is notes, none, few or many", USAGE_ERROR);
    if (!natural && (density == "few" || density == "many")) return c.fail("--formations " + density + " needs --natural", USAGE_ERROR);
    bool fromNotes = density != "none";
    const bool inventing = density == "few" || density == "many";
    if (!lang.empty() && lang != "en" && lang != "tr") return c.fail("--lang is en or tr", USAGE_ERROR);
    if (lang == "tr" && !c.has("encoding")) turkish = true;
    Look look;
    look.relief = c.number("relief", 1);
    look.seed = (unsigned)c.number("seed", 1);
    if (!(look.relief >= 0 && look.relief <= 3)) return c.fail("--relief is between 0 and 3", USAGE_ERROR);
    struct stat st;
    if (!stat(path.c_str(), &st) && !c.has("force")) return c.fail(path + " exists; add --force to replace it", FAILURE);
    CompileOptions co;
    Result r;
    Model model;
    int code;
    const bool survex = extension(in) == "3d";
    if (survex) {
        std::string error;
        for (const char *o : {"branch", "check-duplicates", "float", "keep"}) if (c.has(o)) return c.fail(std::string("--") + o + " is for Walls projects", USAGE_ERROR);
        if (!loadSurvex(in, r, model.title, c.out.diags, error)) return c.fail(error, FAILURE);
    }
    else {
        if ((code = c.loadProjectArg()) || (code = mapFacts(c, {"sketch"})) || (code = c.compile(co, r))) return code;
        model.title = text(c.branch->title);
    }
    if (c.has("title")) model.title = c.get("title");
    const int comp = (int)c.number("component", 1);
    if (comp < 1 || comp > (int)r.components.size()) return c.fail("There is no component " + c.get("component", "1"), NOT_FOUND);
    Scene sc = makeScene(r, comp, 90, 0);
    const bool walls = sc.measured;
    if (!walls) {
        if (ext == "obj" || ext == "stl") return c.fail("no station of this component has passage dimensions (LRUD) or wall shots, so there is no passage to model", FAILURE);
        c.out.diags.push_back({"warning", "", std::string("There are no passage dimensions (LRUD) or wall shots") + (survex ? " in the .3d file" : "") + ", so only the survey line is shown" + (survex ? ". If the Walls project is at hand, use that" : ""), 0, 0});
    }
    if (r.components.size() > 1) c.out.diags.push_back({"info", "", "Only component " + str(comp) + " of " + str((long)r.components.size()) + " is in the model (see --component)", 0, 0});

    std::vector<Seen> seen;
    if (walls) {
        Sketch sk;
        if (c.has("sketch")) {
            if ((code = readPlanSketch(c, r, sc, sk))) return code;
            if (density != "none" || !c.has("formations")) collectSketch(sk, sc, 7, seen);
        }
        if (fromNotes || !c.has("formations")) {
            if ((code = loadSettings(c))) return code;
            const bool notes = fromNotes;
            std::vector<NoteSign> noted, hidden;
            fromNotes |= factsShow(c);
            if (fromNotes && (code = noteSigns(c, r, sc, noted, &hidden, notes))) return code;
            hiddenButSketched(c, r, sc, false, sk.items, hidden);
            const size_t drawn = seen.size();
            std::set<size_t> taken;
            std::string flat;
            for (auto &n : noted) {
                const Vec p = sc.at.at(n.station) + n.by;
                const std::string who = text(stationName(r, n.station)) + "=" + n.sign;
                const bool more = n.fact && (n.height || n.radius || n.placed || n.big);
                if (n.fact && (n.height || n.radius) && !stands(n.sign) && n.sign != "spring") Report::add(flat, who);
                if (more) {   // the one that the sketch shows gets the size
                    double best = 3;
                    size_t at = 0;
                    for (size_t i = 0; i < drawn; i++) {
                        const double d = hypot(seen[i].at.x - p.x, seen[i].at.y - p.y) - seen[i].radius;
                        if (seen[i].sign == n.sign && !seen[i].any && !taken.count(i) && d < best) { best = d; at = i; }
                    }
                    if (best < 3) {
                        Seen &s = seen[at];
                        taken.insert(at);
                        s.who = who; s.big |= n.big; s.tall = n.height; s.wide = n.radius; s.placed = n.placed;
                        if (n.placed) s.at = p;
                        continue;
                    }
                }
                else if (sketched(sk.items, n.sign, Vec(p.x, p.y))) continue;
                seen.push_back({n.sign, p, n.big, !n.placed, 0, false, who, n.height, n.radius, n.placed});
            }
            if (!flat.empty()) c.out.diags.push_back({"info", "", "These have a size but no shape in the model, only a sign on the map: " + flat, 0, 0});
        }
    }

    Vec lo(1e18, 1e18, 1e18), hi(-1e18, -1e18, -1e18);
    auto grow = [&](const Vec &p) { lo = Vec(std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)); hi = Vec(std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)); };
    for (auto &kv : sc.at) grow(kv.second);
    // Near the origin, because the formats hold single precision: subtract whole metres.
    Vec origin(floor((lo.x + hi.x) / 2), floor((lo.y + hi.y) / 2), floor(lo.z));
    if (norm(Vec(origin.x, origin.y)) < 1000 && fabs(origin.z) < 1000) origin = Vec();
    auto shift = [&](Vec &v) { v = v - origin; };
    for (auto &kv : sc.at) shift(kv.second);
    for (auto &t : sc.tubes) { shift(t.a); shift(t.b); }
    for (auto &l : sc.legs) { shift(l.a); shift(l.b); }
    for (auto &s : seen) shift(s.at);
    for (auto &s : sc.splays) { shift(s.a); shift(s.b); }
    for (auto &k : sc.cuts) { shift(k.left); shift(k.right); shift(k.up); shift(k.down); }

    lo = lo - origin; hi = hi - origin;
    if (natural) for (auto &s : sc.splays) grow(s.b);
    double want = std::min(0.5, std::max(0.05, norm(hi - lo) / 250));
    if (natural) want = std::min(0.35, std::max(0.07, norm(hi - lo) / 400));
    if (c.has("cell")) want = c.number("cell", 0);
    if (!(want >= 0.01 && want <= 10)) return c.fail("--cell is between 0.01 and 10 metres", USAGE_ERROR);
    Field field;
    long stalactites = 0, others = 0, real = 0;
    std::vector<std::pair<std::string, Vec>> features;
    Report rep;
    std::vector<uint32_t> *surface = nullptr;
    double volume = 0, area = 0;
    bool closed = true;
    if (walls) {
        if (natural) naturalShape(sc, look);
        field.build(sc.tubes, want, natural ? &look : nullptr);
        if (sc.halls) {
            std::vector<std::pair<Vec, Vec>> lines;
            std::vector<Vec> points;
            for (auto &l : sc.legs) lines.push_back({l.a, l.b});
            for (auto &s : sc.splays) { lines.push_back({s.a, s.b}); points.push_back(s.b); }
            const std::set<long> ledges(sc.ledges.begin(), sc.ledges.end());
            for (auto &k : sc.cuts) {
                const Vec *p[4] = {&k.left, &k.right, &k.up, &k.down}, from = sc.at.at(k.station);
                for (int i = 0; i < 4; i++) if (k.has[i]) {
                    Vec q = *p[i];
                    if (i == 3 && ledges.count(k.station)) { if (depthBeside(field, *p[3], q)) lines.push_back({q + Vec(0, 0, 0.6 * (from.z - q.z)), q}); }
                    else lines.push_back({from, q});
                    points.push_back(q);
                }
                if (k.has[3]) points.push_back(from - Vec(0, 0, groundUnder(from.z - k.down.z)));
            }
            field.soften(sc.tubes, lines, points);
        }
        if (c.has("cell") && field.cell > want * 1.01) c.out.diags.push_back({"warning", "", "The cave is too large for that grid; " + num(field.cell, 2) + " m is used", 0, 0});
        if (c.has("features") && (code = addFeatures(c, c.get("features"), r, sc, field, look.seed, features))) return code;
        std::string twice;
        for (auto &f : features) {   // --features go before facts, notes and sketch
            double best = 3;
            size_t at = 0;
            for (size_t i = 0; i < seen.size(); i++) { const double d = hypot(seen[i].at.x - f.second.x, seen[i].at.y - f.second.y); if (seen[i].sign == f.first && !seen[i].any && d < best) { best = d; at = i; } }
            if (best >= 3) continue;
            Report::add(twice, seen[at].who.empty() ? seen[at].sign + " of the sketch" : seen[at].who);
            seen.erase(seen.begin() + at);
        }
        if (!twice.empty()) c.out.diags.push_back({"info", "", "Taken from --features instead: " + twice, 0, 0});
        model.meshes.emplace_back();
        model.meshes[0].name = "Passage";
        auto &p = model.meshes[0].p;
        auto &t = model.meshes[0].t;
        field.mesh(p, t);
        if ((natural || sc.halls) && features.empty()) dropBubbles(model.meshes[0]);
        if (sc.halls) smoothMesh(p, t, 0.3 * field.cell);
        if (t.empty()) return c.fail("the passage is too small for the grid; use a smaller --cell", FAILURE);
        const std::vector<Formation> standing = standUp(seen, field, look.seed, rep);
        real = (long)standing.size();
        for (int turn = 0; turn < 2; turn++) {   // first the real ones, then the invented ones around them
            if (turn && !(natural && inventing)) break;
            std::vector<Formation> all = standing;
            if (turn) {
                all.clear();
                for (auto &f : formations(sc, field, model.meshes[0], density == "few" ? 0.25 : 1.2, look.seed)) {
                    bool room = true;
                    for (auto &g : standing) room &= hypot(f.base.x - g.base.x, f.base.y - g.base.y) > 1.3 * (f.radius + g.radius) + 0.1 || fabs(f.base.z - g.base.z) > 8;
                    if (room) all.push_back(f);
                }
                for (auto &f : all) (f.kind == Formation::STALACTITE ? stalactites : others)++;
            }
            if (ext == "stl") {   // printed in one piece
                long thin = 0;
                for (auto &f : all) {
                    if (f.thin() < 1.2 * field.cell) { thin++; continue; }
                    const double w = 2 * f.radius * std::max(1.0, std::max(f.stretch.x, f.stretch.z)), h = f.kind == Formation::BOULDER ? w : f.height, over = f.kind == Formation::BOULDER ? w : 0.5 * f.radius + 0.3;
                    const bool down = f.kind == Formation::STALACTITE;
                    field.remove([&](const Vec &q) { return f.solid(q); }, f.base - Vec(w, w, down ? h : over), f.base + Vec(w, w, down ? over : h));
                }
                if (thin) c.out.diags.push_back({"info", "", str(thin) + " formations are too thin for the grid and left out; a smaller --cell keeps more", 0, 0});
                p.clear(); t.clear();
                field.mesh(p, t);
                if (sc.halls) smoothMesh(p, t, 0.3 * field.cell);
            }
            else if (!all.empty()) {
                Mesh m;
                m.name = turn ? "Formations (invented)" : "Formations (from notes and sketch)";
                m.calcite = true;
                for (auto &f : all) addMesh(f, f.kind == Formation::BOULDER ? 0 : 0.6 * f.radius + field.cell, m);
                model.meshes.push_back(std::move(m));
            }
        }
        Mesh &m = model.meshes[0];
        surface = &m.t;
        m.normal.resize(m.p.size());
        lo = hi = m.p[0];
        for (auto &q : m.p) grow(q);
        std::unordered_map<uint64_t, int> edges;
        for (size_t i = 0; i < m.t.size(); i += 3) {
            const Vec &a = m.p[m.t[i]], &b = m.p[m.t[i + 1]], &d = m.p[m.t[i + 2]];
            const Vec n = cross(b - a, d - a);
            volume += dot(a, cross(b, d)) / 6;
            area += norm(n) / 2;
            for (int k = 0; k < 3; k++) { m.normal[m.t[i + k]] = m.normal[m.t[i + k]] + n; edges[(uint64_t)m.t[i + k] << 32 | m.t[i + (k + 1) % 3]]++; }
        }
        for (auto &e : edges) { auto o = edges.find(e.first << 32 | e.first >> 32); closed &= o != edges.end() && o->second == e.second; }
        for (auto &n : m.normal) { const double l = norm(n); n = l > 0 ? n * (1 / l) : Vec(0, 0, 1); }
        for (size_t i = 0; i < m.p.size(); i++) {
            double rgb[3];
            if (natural) rockColor(m.p[i], m.normal[i], look.seed, rgb);
            else {   // blue at the bottom, over green, to warm at the top
                static const double ramp[5][3] = {{0.13, 0.22, 0.45}, {0.15, 0.45, 0.60}, {0.40, 0.65, 0.50}, {0.85, 0.72, 0.42}, {0.80, 0.45, 0.28}};
                const double h = hi.z > lo.z ? (m.p[i].z - lo.z) / (hi.z - lo.z) * 4 : 0;
                const int k = std::min(3, (int)h);
                for (int n = 0; n < 3; n++) rgb[n] = ramp[k][n] + (ramp[k + 1][n] - ramp[k][n]) * (h - k);
            }
            for (double v : rgb) m.rgb.push_back((float)v);
        }
        for (size_t k = 1; k < model.meshes.size(); k++) for (auto &q : model.meshes[k].p) grow(q);
    }
    for (auto &s : sc.splays) grow(s.b);
    model.natural = natural && walls;
    model.forms = (real ? 1 : 0) + (stalactites + others ? 2 : 0);
    model.origin = origin; model.lo = lo; model.hi = hi;
    for (auto &l : sc.legs) { model.lines.push_back({l.a, l.b}); model.length += norm(l.b - l.a); }
    for (auto &s : sc.splays) model.splays.push_back({s.a, s.b});
    for (auto &kv : sc.at) {
        model.stations.push_back({text(stationName(r, kv.first)), kv.second});
        Vec best = kv.second;
        auto around = [&](const Vec &p) {   // the way to the nearest wall, up to 2 m
            for (double d = 0; d < 2; d += 0.1) for (int i = 0; i < 8; i++) if (field.exact(p + Vec(d * cos(i * M_PI / 4), d * sin(i * M_PI / 4))) >= 0) return d;
            return 2.0;
        };
        double room = walls ? around(best) : 0;
        for (auto &k : sc.cuts) if (k.station == kv.first) {
            const Vec middle = k.left * 0.35 + k.right * 0.35 + k.up * 0.2 + k.down * 0.1, d = middle - kv.second;
            for (double s : {0.25, 0.5, 0.75, 1.0}) { const Vec p = kv.second + d * s; if (field.exact(p) >= 0) break; const double v = around(p); if (v > room) { room = v; best = p; } }
        }
        model.stand.push_back(best);
    }

    std::string data;
    if (ext == "stl") {
        const Mesh &m = model.meshes[0];
        char head[80] = "speleokit";
        data.assign(head, 80);
        put32(data, (uint32_t)(m.t.size() / 3));
        const double k = scale ? 1000 / scale : 1;
        for (size_t i = 0; i < m.t.size(); i += 3) {
            Vec n = cross(m.p[m.t[i + 1]] - m.p[m.t[i]], m.p[m.t[i + 2]] - m.p[m.t[i]]);
            double l = norm(n);
            if (l > 0) n = n * (1 / l);
            putf(data, n.x); putf(data, n.y); putf(data, n.z);
            for (int j = 0; j < 3; j++) { const Vec &q = m.p[m.t[i + j]]; putf(data, q.x * k); putf(data, q.y * k); putf(data, q.z * k); }
            data.append(2, '\0');
        }
        if (scale) { Vec s = (hi - lo) * k; c.out.summary.push_back({"printed_size_mm", quoted(num(s.x, 0) + " x " + num(s.y, 0) + " x " + num(s.z, 0))}); }
    }
    else if (ext == "obj") {
        data = "# " + model.title + " - x east, y north, z up, metres\n";
        char b[160];
        size_t base = 1;
        for (auto &m : model.meshes) {
            data += "o " + m.name + "\n";
            for (size_t i = 0; i < m.p.size(); i++) { snprintf(b, sizeof(b), "v %.3f %.3f %.3f %.3f %.3f %.3f\n", m.p[i].x, m.p[i].y, m.p[i].z, m.rgb[3 * i], m.rgb[3 * i + 1], m.rgb[3 * i + 2]); data += b; }
            for (auto &n : m.normal) { snprintf(b, sizeof(b), "vn %.3f %.3f %.3f\n", n.x, n.y, n.z); data += b; }
            for (size_t i = 0; i < m.t.size(); i += 3) { const unsigned x = m.t[i] + base, y = m.t[i + 1] + base, z = m.t[i + 2] + base; snprintf(b, sizeof(b), "f %u//%u %u//%u %u//%u\n", x, x, y, y, z, z); data += b; }
            base += m.p.size();
        }
        data += "o Centerline\n";
        std::map<long, size_t> index;
        for (auto &kv : sc.at) { index[kv.first] = base + index.size(); snprintf(b, sizeof(b), "v %.3f %.3f %.3f\n", kv.second.x, kv.second.y, kv.second.z); data += b; }
        for (auto &l : sc.legs) { snprintf(b, sizeof(b), "l %u %u\n", (unsigned)index[l.from], (unsigned)index[l.to]); data += b; }
    }
    else data = ext == "html" ? page(model, lang) : glb(model);
    FILE *f = fopen(path.c_str(), "wb");
    if (!f) return c.fail("cannot create " + path, FAILURE);
    bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    if (fclose(f) || !ok) return c.fail("cannot write " + path, FAILURE);

    if (walls && !sc.assumed.empty()) {
        std::string m = "Passage dimensions nobody measured were taken from neighbouring stations:";
        for (size_t i = 0; i < sc.assumed.size() && i < 12; i++) m += " " + text(stationName(r, sc.assumed[i]));
        if (sc.assumed.size() > 12) m += " and " + str((long)sc.assumed.size() - 12) + " more";
        c.out.diags.push_back({"warning", "", m, 0, 0});
    }
    auto add = [&](const char *k, const std::string &v) { c.out.summary.push_back({k, v}); };
    add("file", quoted(path));
    if (walls) {
        add("triangles", str((long)(surface->size() / 3)));
        add("closed_surface", closed ? "true" : "false");
        add("cell_m", num(field.cell, 3));
        add("volume_m3_estimate", num(volume, 1));
        add("wall_area_m2_estimate", num(area, 1));
    }
    add("size_m", quoted(num(hi.x - lo.x, 1) + " x " + num(hi.y - lo.y, 1) + " x " + num(hi.z - lo.z, 1)));
    add("origin", quoted(num(origin.x) + "," + num(origin.y) + "," + num(origin.z)));
    if (walls) {   // does the wall go through the points that were measured?
        long points = 0, on = 0, inside = 0;
        const std::set<long> ledges(sc.ledges.begin(), sc.ledges.end());
        auto test = [&](Vec p, bool beside) {
            Vec q;
            if (beside && depthBeside(field, p, q)) { points++; on++; return; }
            const double v = field.exact(p), tolerance = std::max(0.25, field.cell); points++; if (fabs(v) <= tolerance) on++; else if (v < 0) inside++; };
        for (auto &k : sc.cuts) { const Vec *p[4] = {&k.left, &k.right, &k.up, &k.down}; for (int i = 0; i < 4; i++) if (k.has[i]) test(*p[i], i == 3 && ledges.count(k.station)); }
        for (auto &s : sc.splays) test(s.b, false);
        add("measured_wall_points", str(points));
        add("points_on_the_wall", str(on));
        add("points_inside_a_wider_part", str(inside));
        add("points_missed", str(points - on - inside));
    }
    if (!features.empty()) add("features", str((long)features.size()));
    if (c.has("sketch") || fromNotes) add("formations_from_notes_and_sketch", str(real));
    auto say = [&](const char *severity, const std::string &m) { c.out.diags.push_back({severity, "", m, 0, 0}); };
    if (rep.assumed && rep.sized.empty()) say("info", "Formations from the notes and the sketch stand where they were seen; their sizes are assumed, and so is each single stone of an area of blocks");
    else if (rep.assumed) say("info", "Formations from the notes and the sketch stand where they were seen; the sizes of " + str(rep.assumed) + " of them are assumed. The others are listed next");
    if (!rep.sized.empty()) say("info", "Sizes from facts: " + rep.sized + ". A height or radius missing here follows from the other one");
    if (!rep.cut.empty()) say("info", "Cut down, because the passage is lower there: " + rep.cut);
    if (!rep.columns.empty()) say("info", "A column reaches from floor to roof, not the height given: " + rep.columns);
    if (!rep.moved.empty()) say("warning", "Outside the modelled passage, so moved to the nearest place inside: " + rep.moved);
    if (!rep.gone.empty()) say("warning", "Left out, because the place given is outside the modelled passage: " + rep.gone + ". Check at EAST,NORTH");
    if (rep.lost) c.out.diags.push_back({"warning", "", str(rep.lost) + " formations of the sketch lie outside the modelled passage and are left out", 0, 0});
    if (walls) shapeReport(c, r, sc, field);
    if (natural && walls) {
        add("invented_stalactites", str(stalactites));
        add("invented_other_formations", str(others));
        c.out.diags.push_back({"info", "", "With --natural the walls between measured points" + std::string(inventing ? " and the formations not taken from notes or sketch" : "") + " are invented; do not take them for survey results", 0, 0});
    }
    return OK;
}
