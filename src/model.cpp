// model: the passage as a closed surface, as a page for the browser, in glTF binary, OBJ or STL.
#include <algorithm>
#include <math.h>
#include <sstream>
#include <string.h>
#include <sys/stat.h>
#include "natural.h"
#include "output.h"

static std::string f6(double v) { char b[40]; snprintf(b, sizeof(b), "%.5g", v); return b; }
static void put32(std::string &s, uint32_t v) { s.append((const char *)&v, 4); }
static void putf(std::string &s, double v) { float f = (float)v; s.append((const char *)&f, 4); }

// Rooms and formations. Positions are a station plus metres east and north of it.
static int addFeatures(Command &c, const std::string &path, const Result &r, const Scene &sc, Field &field, long &count)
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
        const int want = kind == "room" ? 3 : kind == "stalactite" || kind == "stalagmite" ? 2 : kind == "column" || kind == "boulder" ? 1 : 0;
        if (!want) { bad("unknown kind " + kind + "; choose from room column stalactite stalagmite boulder"); break; }
        for (int i = 0; i < want; i++) if (!(in >> v[i]) || !(v[i] > 0)) { bad(kind + " needs " + str(want) + " positive size" + (want > 1 ? "s" : "") + " in metres"); break; }
        std::string rest;
        if (code == OK && in >> rest) bad("unexpected " + rest);
        if (code) break;
        long id = 0;
        for (auto &s : r.stations) if (text(stationName(r, s.id)) == station && sc.at.count(s.id)) id = s.id;
        if (!id) { code = c.fail(path + " line " + str(line) + ": no station " + station, NOT_FOUND); break; }
        Vec p = sc.at.at(id) + Vec(e, n);
        count++;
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
        (m.natural ? ",\"note\":\"Only stations, shots and LRUD points are measured. Relief and formations are invented.\"" : "") + "}},\"scene\":0,\"scenes\":[{\"name\":" + quoted(m.title) + ",\"nodes\":[" + top + "," + str(nodeCount) + "]}],\"nodes\":[" +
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
    std::string js = "{\"title\":" + quoted(m.title) + ",\"lang\":" + quoted(lang) + ",\"natural\":" + (m.natural ? "true" : "false") + ",\"length\":" + num(m.length, 1) +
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
    for (const char *o : {"formations", "relief", "seed"}) if (c.has(o) && !natural) return c.fail(std::string("--") + o + " needs --natural", USAGE_ERROR);
    const std::string density = c.get("formations", "few"), lang = c.get("lang");
    if (density != "none" && density != "few" && density != "many") return c.fail("--formations is none, few or many", USAGE_ERROR);
    if (!lang.empty() && lang != "en" && lang != "tr") return c.fail("--lang is en or tr", USAGE_ERROR);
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
        if ((code = c.loadProjectArg()) || (code = c.compile(co, r))) return code;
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
    for (auto &s : sc.splays) { shift(s.a); shift(s.b); }
    for (auto &k : sc.cuts) { shift(k.left); shift(k.right); shift(k.up); shift(k.down); }

    lo = lo - origin; hi = hi - origin;
    if (natural) for (auto &s : sc.splays) grow(s.b);
    double want = std::min(0.5, std::max(0.05, norm(hi - lo) / 250));
    if (natural) want = std::min(0.35, std::max(0.07, norm(hi - lo) / 400));
    if (c.has("cell")) want = c.number("cell", 0);
    if (!(want >= 0.01 && want <= 10)) return c.fail("--cell is between 0.01 and 10 metres", USAGE_ERROR);
    Chambers chambers;
    Field field;
    long features = 0, stalactites = 0, others = 0;
    std::vector<uint32_t> *surface = nullptr;
    double volume = 0, area = 0;
    bool closed = true;
    if (walls) {
        if (natural) naturalShape(sc, look, chambers);
        field.build(sc.tubes, want, natural ? &look : nullptr);
        if (natural) openSight(sc, field);
        if (c.has("cell") && field.cell > want * 1.01) c.out.diags.push_back({"warning", "", "The cave is too large for that grid; " + num(field.cell, 2) + " m is used", 0, 0});
        if (c.has("features") && (code = addFeatures(c, c.get("features"), r, sc, field, features))) return code;
        model.meshes.emplace_back();
        model.meshes[0].name = "Passage";
        auto &p = model.meshes[0].p;
        auto &t = model.meshes[0].t;
        field.mesh(p, t);
        if (natural && !features) dropBubbles(model.meshes[0]);
        if (t.empty()) return c.fail("the passage is too small for the grid; use a smaller --cell", FAILURE);
        if (natural && density != "none") {
            const auto all = formations(sc, field, model.meshes[0], density == "few" ? 0.25 : 1.2, look.seed);
            for (auto &f : all) (f.kind == Formation::STALACTITE ? stalactites : others)++;
            if (ext == "stl") {   // printed in one piece
                long thin = 0;
                for (auto &f : all) {
                    if (f.radius < 1.2 * field.cell) { thin++; continue; }
                    const double w = 2 * f.radius, h = f.kind == Formation::BOULDER ? w : f.height, over = f.kind == Formation::BOULDER ? w : 0.5 * f.radius + 0.3;
                    const bool down = f.kind == Formation::STALACTITE;
                    field.remove([&](const Vec &q) { return f.solid(q); }, f.base - Vec(w, w, down ? h : over), f.base + Vec(w, w, down ? over : h));
                }
                if (thin) c.out.diags.push_back({"info", "", str(thin) + " formations are too thin for the grid and left out; a smaller --cell keeps more", 0, 0});
                p.clear(); t.clear();
                field.mesh(p, t);
            }
            else if (!all.empty()) {
                Mesh m;
                m.name = "Formations (invented)";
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
        auto test = [&](const Vec &p) { const double v = field.exact(p), tolerance = std::max(0.25, field.cell); points++; if (fabs(v) <= tolerance) on++; else if (v < 0) inside++; };
        for (auto &k : sc.cuts) { const Vec *p[4] = {&k.left, &k.right, &k.up, &k.down}; for (int i = 0; i < 4; i++) if (k.has[i]) test(*p[i]); }
        for (auto &s : sc.splays) test(s.b);
        add("measured_wall_points", str(points));
        add("points_on_the_wall", str(on));
        add("points_inside_a_wider_part", str(inside));
        add("points_missed", str(points - on - inside));
    }
    if (features) add("features", str(features));
    if (natural && walls) {
        add("chambers_from_wall_shots", str((long)chambers.rooms.size()));
        add("invented_stalactites", str(stalactites));
        add("invented_other_formations", str(others));
        c.out.diags.push_back({"info", "", "With --natural the walls between measured points and all formations are invented; do not take them for survey results", 0, 0});
    }
    return OK;
}
