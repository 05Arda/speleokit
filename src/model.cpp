// model: the passage as a closed surface, in glTF binary, OBJ or STL.
#include <algorithm>
#include <math.h>
#include <sstream>
#include <string.h>
#include <sys/stat.h>
#include "output.h"
#include "shape.h"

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

int cmdModel(Command &c)
{
    const std::string path = c.arg(1);
    size_t dot_ = path.rfind('.');
    std::string ext = dot_ == std::string::npos ? "" : path.substr(dot_ + 1);
    for (char &ch : ext) ch = (char)tolower(ch);
    if (ext != "glb" && ext != "obj" && ext != "stl") return c.fail("the output is a .glb, .obj or .stl file", USAGE_ERROR);
    double scale = 0;
    if (c.has("scale")) {
        std::string s = c.get("scale");
        if (!s.compare(0, 2, "1:")) s.erase(0, 2);
        scale = atof(s.c_str());
        if (!(scale > 0)) return c.fail("--scale is 1:N, for example 1:100", USAGE_ERROR);
        if (ext != "stl") return c.fail("--scale is for .stl; .glb and .obj are in metres", USAGE_ERROR);
    }
    struct stat st;
    if (!stat(path.c_str(), &st) && !c.has("force")) return c.fail(path + " exists; add --force to replace it", FAILURE);
    CompileOptions co;
    Result r;
    int code = c.loadProjectArg();
    if (code || (code = c.compile(co, r))) return code;
    const int comp = (int)c.number("component", 1);
    if (comp < 1 || comp > (int)r.components.size()) return c.fail("There is no component " + c.get("component", "1"), NOT_FOUND);
    Scene sc = makeScene(r, comp, 90, 0);
    if (!sc.measured) return c.fail("no station of this component has passage dimensions (LRUD) or wall shots, so there is no passage to model", FAILURE);
    if (r.components.size() > 1) c.out.diags.push_back({"info", "", "Only component " + str(comp) + " of " + str((long)r.components.size()) + " is in the model (see --component)", 0, 0});

    Vec lo(1e18, 1e18, 1e18), hi(-1e18, -1e18, -1e18);
    for (auto &kv : sc.at) { auto &p = kv.second; lo = Vec(std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)); hi = Vec(std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)); }
    // Near the origin, because the formats hold single precision: subtract whole metres.
    Vec origin(floor((lo.x + hi.x) / 2), floor((lo.y + hi.y) / 2), floor(lo.z));
    if (norm(Vec(origin.x, origin.y)) < 1000 && fabs(origin.z) < 1000) origin = Vec();
    for (auto &kv : sc.at) kv.second = kv.second - origin;
    for (auto &t : sc.tubes) { t.a = t.a - origin; t.b = t.b - origin; }

    const double want = c.has("cell") ? c.number("cell", 0) : std::min(0.5, std::max(0.05, norm(hi - lo) / 250));
    if (!(want >= 0.01 && want <= 10)) return c.fail("--cell is between 0.01 and 10 metres", USAGE_ERROR);
    Field field;
    field.build(sc.tubes, want);
    if (c.has("cell") && field.cell > want * 1.01) c.out.diags.push_back({"warning", "", "The cave is too large for that grid; " + num(field.cell, 2) + " m is used", 0, 0});
    long features = 0;
    if (c.has("features") && (code = addFeatures(c, c.get("features"), r, sc, field, features))) return code;
    std::vector<Vec> p;
    std::vector<uint32_t> t;
    field.mesh(p, t);
    if (t.empty()) return c.fail("the passage is too small for the grid; use a smaller --cell", FAILURE);

    std::vector<Vec> normal(p.size());
    double volume = 0, area = 0;
    lo = hi = p[0];
    for (auto &q : p) { lo = Vec(std::min(lo.x, q.x), std::min(lo.y, q.y), std::min(lo.z, q.z)); hi = Vec(std::max(hi.x, q.x), std::max(hi.y, q.y), std::max(hi.z, q.z)); }
    std::unordered_map<uint64_t, int> edges;
    for (size_t i = 0; i < t.size(); i += 3) {
        const Vec &a = p[t[i]], &b = p[t[i + 1]], &d = p[t[i + 2]];
        Vec n = cross(b - a, d - a);
        volume += dot(a, cross(b, d)) / 6;
        area += norm(n) / 2;
        for (int k = 0; k < 3; k++) { normal[t[i + k]] = normal[t[i + k]] + n; edges[(uint64_t)t[i + k] << 32 | t[i + (k + 1) % 3]]++; }
    }
    bool closed = true;
    for (auto &e : edges) { auto o = edges.find(e.first << 32 | e.first >> 32); closed &= o != edges.end() && o->second == e.second; }
    for (auto &n : normal) { double l = norm(n); n = l > 0 ? n * (1 / l) : Vec(0, 0, 1); }

    std::string data;
    auto shade = [&](const Vec &q, double *rgb) {   // blue at the bottom, over green, to warm at the top
        static const double ramp[5][3] = {{0.13, 0.22, 0.45}, {0.15, 0.45, 0.60}, {0.40, 0.65, 0.50}, {0.85, 0.72, 0.42}, {0.80, 0.45, 0.28}};
        double h = hi.z > lo.z ? (q.z - lo.z) / (hi.z - lo.z) * 4 : 0;
        int i = std::min(3, (int)h);
        for (int k = 0; k < 3; k++) rgb[k] = ramp[i][k] + (ramp[i + 1][k] - ramp[i][k]) * (h - i);
    };
    const std::string title = text(c.branch->title);
    if (ext == "stl") {
        char head[80] = "wallsc";
        data.assign(head, 80);
        put32(data, (uint32_t)(t.size() / 3));
        const double k = scale ? 1000 / scale : 1;
        for (size_t i = 0; i < t.size(); i += 3) {
            Vec n = cross(p[t[i + 1]] - p[t[i]], p[t[i + 2]] - p[t[i]]);
            double l = norm(n);
            if (l > 0) n = n * (1 / l);
            putf(data, n.x); putf(data, n.y); putf(data, n.z);
            for (int m = 0; m < 3; m++) { const Vec &q = p[t[i + m]]; putf(data, q.x * k); putf(data, q.y * k); putf(data, q.z * k); }
            data.append(2, '\0');
        }
        if (scale) { Vec s = (hi - lo) * k; c.out.summary.push_back({"printed_size_mm", quoted(num(s.x, 0) + " x " + num(s.y, 0) + " x " + num(s.z, 0))}); }
    }
    else if (ext == "obj") {
        data = "# " + title + " - x east, y north, z up, metres\no Passage\n";
        char b[160];
        for (size_t i = 0; i < p.size(); i++) { double rgb[3]; shade(p[i], rgb); snprintf(b, sizeof(b), "v %.3f %.3f %.3f %.3f %.3f %.3f\n", p[i].x, p[i].y, p[i].z, rgb[0], rgb[1], rgb[2]); data += b; }
        for (auto &n : normal) { snprintf(b, sizeof(b), "vn %.3f %.3f %.3f\n", n.x, n.y, n.z); data += b; }
        for (size_t i = 0; i < t.size(); i += 3) { snprintf(b, sizeof(b), "f %u//%u %u//%u %u//%u\n", t[i] + 1, t[i] + 1, t[i + 1] + 1, t[i + 1] + 1, t[i + 2] + 1, t[i + 2] + 1); data += b; }
        data += "o Centerline\n";
        std::map<long, size_t> index;
        for (auto &kv : sc.at) { index[kv.first] = p.size() + index.size() + 1; snprintf(b, sizeof(b), "v %.3f %.3f %.3f\n", kv.second.x, kv.second.y, kv.second.z); data += b; }
        for (auto &l : sc.legs) { snprintf(b, sizeof(b), "l %u %u\n", (unsigned)index[l.from], (unsigned)index[l.to]); data += b; }
    }
    else {   // glTF: y up, x east, z south
        std::string bin;
        std::vector<std::pair<size_t, size_t>> views;
        auto view = [&](const std::function<void()> &fill) { size_t a = bin.size(); fill(); views.push_back({a, bin.size() - a}); };
        view([&] { for (auto &q : p) { putf(bin, q.x); putf(bin, q.z); putf(bin, -q.y); } });
        view([&] { for (auto &q : normal) { putf(bin, q.x); putf(bin, q.z); putf(bin, -q.y); } });
        view([&] { for (auto &q : p) { double rgb[3]; shade(q, rgb); for (double v : rgb) putf(bin, v); } });
        view([&] { for (uint32_t i : t) put32(bin, i); });
        Vec a(1e9, 1e9, 1e9), b(-1e9, -1e9, -1e9);
        view([&] { for (auto &l : sc.legs) for (const Vec &q : {l.a - origin, l.b - origin}) {
            Vec g(q.x, q.z, -q.y);
            a = Vec(std::min(a.x, g.x), std::min(a.y, g.y), std::min(a.z, g.z)); b = Vec(std::max(b.x, g.x), std::max(b.y, g.y), std::max(b.z, g.z));
            putf(bin, g.x); putf(bin, g.y); putf(bin, g.z);
        } });
        auto vec = [](const Vec &v) { return "[" + f6(v.x) + "," + f6(v.y) + "," + f6(v.z) + "]"; };
        std::string nodes, kids;
        nodes = "{\"name\":\"Passage\",\"mesh\":0},{\"name\":\"Centerline\",\"mesh\":1}";
        size_t n = 2;
        for (auto &kv : sc.at) {
            nodes += ",{\"name\":" + quoted("Station " + text(stationName(r, kv.first))) + ",\"translation\":" + vec(Vec(kv.second.x, kv.second.z, -kv.second.y)) + "}";
            kids += (kids.empty() ? "" : ",") + str((long)n++);
        }
        std::string js = "{\"asset\":{\"version\":\"2.0\",\"generator\":\"wallsc\",\"extras\":{\"origin_east_north_up\":" +
            ("[" + num(origin.x) + "," + num(origin.y) + "," + num(origin.z) + "]") + "}},\"scene\":0,\"scenes\":[{\"name\":" + quoted(title) + ",\"nodes\":[0,1," + str((long)n) + "]}],\"nodes\":[" +
            nodes + ",{\"name\":\"Stations\",\"children\":[" + kids + "]}],\"materials\":[{\"name\":\"Rock\",\"doubleSided\":true,\"pbrMetallicRoughness\":{\"metallicFactor\":0,\"roughnessFactor\":0.9}},"
            "{\"name\":\"Line\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.8,0.1,0.1,1],\"metallicFactor\":0}}],\"meshes\":["
            "{\"name\":\"Passage\",\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1,\"COLOR_0\":2},\"indices\":3,\"material\":0}]},"
            "{\"name\":\"Centerline\",\"primitives\":[{\"attributes\":{\"POSITION\":4},\"mode\":1,\"material\":1}]}],\"accessors\":[";
        auto acc = [&](int v, int type, size_t count, const char *shape, const std::string &extra) {
            js += (v ? "," : "") + std::string("{\"bufferView\":") + str(v) + ",\"componentType\":" + str(type) + ",\"count\":" + str((long)count) + ",\"type\":\"" + shape + "\"" + extra + "}";
        };
        // Exact single precision bounds, as the format requires.
        auto bounds = [&](size_t from, size_t count) {
            float mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f}, q[3];
            for (size_t i = 0; i < count; i++) { memcpy(q, bin.data() + from + 12 * i, 12); for (int k = 0; k < 3; k++) { mn[k] = std::min(mn[k], q[k]); mx[k] = std::max(mx[k], q[k]); } }
            char s[200];
            snprintf(s, sizeof(s), ",\"min\":[%.9g,%.9g,%.9g],\"max\":[%.9g,%.9g,%.9g]", mn[0], mn[1], mn[2], mx[0], mx[1], mx[2]);
            return std::string(s);
        };
        acc(0, 5126, p.size(), "VEC3", bounds(views[0].first, p.size()));
        acc(1, 5126, p.size(), "VEC3", "");
        acc(2, 5126, p.size(), "VEC3", "");
        acc(3, 5125, t.size(), "SCALAR", "");
        acc(4, 5126, sc.legs.size() * 2, "VEC3", bounds(views[4].first, sc.legs.size() * 2));
        js += "],\"bufferViews\":[";
        for (size_t i = 0; i < views.size(); i++) js += (i ? "," : "") + std::string("{\"buffer\":0,\"byteOffset\":") + str((long)views[i].first) + ",\"byteLength\":" + str((long)views[i].second) + ",\"target\":" + (i == 3 ? "34963" : "34962") + "}";
        js += "],\"buffers\":[{\"byteLength\":" + str((long)bin.size()) + "}]}";
        while (js.size() % 4) js += ' ';
        data = "glTF";
        put32(data, 2);
        put32(data, (uint32_t)(28 + js.size() + bin.size()));
        put32(data, (uint32_t)js.size());
        data += "JSON" + js;
        put32(data, (uint32_t)bin.size());
        data += std::string("BIN\0", 4) + bin;
    }
    FILE *f = fopen(path.c_str(), "wb");
    if (!f) return c.fail("cannot create " + path, FAILURE);
    bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    if (fclose(f) || !ok) return c.fail("cannot write " + path, FAILURE);

    if (!sc.assumed.empty()) {
        std::string m = "Passage dimensions nobody measured were taken from neighbouring stations:";
        for (size_t i = 0; i < sc.assumed.size() && i < 12; i++) m += " " + text(stationName(r, sc.assumed[i]));
        if (sc.assumed.size() > 12) m += " and " + str((long)sc.assumed.size() - 12) + " more";
        c.out.diags.push_back({"warning", "", m, 0, 0});
    }
    auto add = [&](const char *k, const std::string &v) { c.out.summary.push_back({k, v}); };
    add("file", quoted(path));
    add("triangles", str((long)(t.size() / 3)));
    add("closed_surface", closed ? "true" : "false");
    add("cell_m", num(field.cell, 3));
    add("volume_m3_estimate", num(volume, 1));
    add("wall_area_m2_estimate", num(area, 1));
    add("size_m", quoted(num(hi.x - lo.x, 1) + " x " + num(hi.y - lo.y, 1) + " x " + num(hi.z - lo.z, 1)));
    add("origin", quoted(num(origin.x) + "," + num(origin.y) + "," + num(origin.z)));
    if (features) add("features", str(features));
    return OK;
}
