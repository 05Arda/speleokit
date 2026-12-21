// Reads processed survey data of Survex and of programs that write its format (.3d, version 8).
#include <algorithm>
#include <array>
#include <math.h>
#include <string.h>
#include "natural.h"
#include "output.h"

bool loadSurvex(const std::string &path, Result &r, std::string &title, std::vector<Diag> &diags, std::string &error)
{
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) { error = "cannot read " + path; return false; }
    std::string d;
    char buf[65536];
    for (size_t n; (n = fread(buf, 1, sizeof(buf), f)) > 0;) d.append(buf, n);
    fclose(f);
    size_t i = 0;
    bool cut = false;
    auto line = [&] { size_t e = d.find('\n', i); if (e == std::string::npos) { cut = true; e = d.size(); } std::string s = d.substr(i, e - i); i = std::min(d.size(), e + 1); return s; };
    if (line() != "Survex 3D Image File") { error = path + " is not a Survex .3d file"; return false; }
    const std::string version = line();
    if (version != "v8") { error = path + " is a .3d file of version " + version + ", only v8 (Survex 1.2.7 and later) can be read"; return false; }
    title = line();
    title = title.substr(0, title.find('\0'));
    line();
    if (i >= d.size()) { error = path + " is cut short"; return false; }
    i++;   // file flags

    auto byte = [&]() -> unsigned { if (i >= d.size()) { cut = true; return 0; } return (unsigned char)d[i++]; };
    auto word = [&](int n) { uint32_t v = 0; for (int k = 0; k < n; k++) v |= (uint32_t)byte() << 8 * k; return v; };
    std::string name;
    auto label = [&] {
        unsigned b = byte(), drop = b >> 4, add = b & 15;
        if (!b) { drop = byte(); if (drop == 255) drop = word(4); add = byte(); if (add == 255) add = word(4); }
        if (drop > name.size() || add > d.size() - i) { cut = true; return; }
        name.resize(name.size() - drop);
        name.append(d, i, add);
        i += add;
    };
    typedef std::array<int32_t, 3> Point;
    auto point = [&] { Point p; for (auto &v : p) v = (int32_t)word(4); return p; };
    struct Line { Point a, b; unsigned flags; };
    struct Section { std::string name; double d[4]; bool last; };
    std::vector<Line> lines;
    std::vector<Section> sections;
    std::map<Point, std::string> labels;
    std::map<Point, bool> anonymous, wall;
    Point at{{0, 0, 0}};
    long surface = 0;
    for (bool end = false, first = true; !end && !cut;) {
        const unsigned op = byte();
        if (cut) break;
        if (op == 0) { end = !first && i >= d.size(); }      // style, or the end
        else if (op <= 4) {}
        else if (op == 0x0f) at = point();
        else if (op == 0x10) {}
        else if (op == 0x11) i += 2;
        else if (op == 0x12) i += 3;
        else if (op == 0x13) i += 4;
        else if (op == 0x1f) i += 20;
        else if (op >= 0x30 && op <= 0x33) {
            label();
            Section s;
            s.name = name;
            for (double &v : s.d) { const int n = op & 2 ? 4 : 2; const uint32_t w = word(n); v = n == 2 ? (w == 0xffff ? -1 : w / 100.0) : w == 0xffffffffU ? -1 : w / 100.0; }
            s.last = op & 1;
            sections.push_back(s);
        }
        else if (op >= 0x40 && op < 0x80) {
            if (!(op & 0x20)) label();
            const Point to = point();
            if (op & 1) surface++;
            else lines.push_back({at, to, op & 0x1f});
            at = to;
        }
        else if (op >= 0x80) {
            label();
            const Point p = point();
            if (op & 0x20) { anonymous[p] = true; if (op & 0x40) wall[p] = true; }
            else if (!labels.count(p)) labels[p] = name;
        }
        else { error = path + ": unknown entry " + str(op) + " at byte " + str((long)i - 1); return false; }
        first = false;
    }
    if (cut || i > d.size()) diags.push_back({"warning", path, "The file is cut short; the rest is missing", 0, 0});

    std::map<Point, long> ids;
    std::map<std::string, long> byName;
    auto station = [&](const Point &p) {
        auto it = ids.find(p);
        if (it != ids.end()) return it->second;
        Station s;
        s.id = (long)ids.size() + 1;
        s.e = p[0] / 100.0; s.n = p[1] / 100.0; s.u = p[2] / 100.0;
        r.stations.push_back(s);
        ids[p] = s.id;
        const std::string n = labels.count(p) ? labels[p] : "";
        r.names[s.id] = n;
        if (!n.empty()) byName[n] = s.id;
        return s.id;
    };
    for (auto &l : lines) {
        if (l.a == l.b) continue;
        const bool atB = wall.count(l.b) || (anonymous.count(l.b) && !labels.count(l.b)), atA = wall.count(l.a) || (anonymous.count(l.a) && !labels.count(l.a));
        if (l.flags & 4 || atA != atB) {   // a wall shot
            const Point &from = atA && !atB ? l.b : l.a, &to = atA && !atB ? l.a : l.b;
            const double e = (to[0] - from[0]) / 100.0, n = (to[1] - from[1]) / 100.0, u = (to[2] - from[2]) / 100.0;
            Lrud w{station(from), {0, (float)hypot(e, n), (float)std::max(u, 0.0), (float)std::max(-u, 0.0)}, (float)(atan2(e, n) * 180 / M_PI), 0, 0, "", true};
            r.lruds.push_back(w);
            continue;
        }
        Shot s;
        s.from = station(l.a); s.to = station(l.b);
        for (int k = 0; k < 3; k++) s.adj[k] = s.raw[k] = (l.b[k] - l.a[k]) / 100.0;
        r.length += sqrt(pow(s.adj[0], 2) + pow(s.adj[1], 2) + pow(s.adj[2], 2));
        r.vectors++;
        r.shots.push_back(s);
    }

    // Cross sections come in passage order and face along the passage.
    auto place = [&](long id) { const Station &s = r.stations[id - 1]; return Vec(s.e, s.n, 0); };
    for (size_t a = 0; a < sections.size();) {
        size_t b = a;
        while (b + 1 < sections.size() && !sections[b].last) b++;
        for (size_t k = a; k <= b; k++) {
            auto it = byName.find(sections[k].name);
            if (it == byName.end()) continue;
            Vec dir;
            for (size_t m : {k, k + 1}) {
                if (m <= a || m > b || !byName.count(sections[m - 1].name) || !byName.count(sections[m].name)) continue;
                const Vec v = place(byName[sections[m].name]) - place(byName[sections[m - 1].name]);
                if (norm(v) > 0.01) dir = dir + v * (1 / norm(v));
            }
            Lrud l{it->second, {}, norm(dir) > 0.01 ? (float)(atan2(dir.x, dir.y) * 180 / M_PI) : -9999.0f, 0, 0, "", false};
            for (int m = 0; m < 4; m++) l.dim[m] = sections[k].d[m] < 0 ? -9999.0f : (float)sections[k].d[m];
            r.lruds.push_back(l);
        }
        a = b + 1;
    }
    if (surface) diags.push_back({"info", "", str(surface) + " surface shots are left out", 0, 0});

    std::map<long, std::vector<long>> next;
    for (auto &s : r.shots) { next[s.from].push_back(s.to); next[s.to].push_back(s.from); }
    for (auto &s : r.stations) {
        if (s.component || !next.count(s.id)) continue;
        Component c;
        c.reference = r.names[s.id];
        const int n = (int)r.components.size() + 1;
        std::vector<long> todo{s.id};
        s.component = n;
        while (!todo.empty()) { const long a = todo.back(); todo.pop_back(); for (long b : next[a]) if (!r.stations[b - 1].component) { r.stations[b - 1].component = n; todo.push_back(b); } }
        for (auto &h : r.shots) if (r.stations[h.from - 1].component == n) c.vectors++;
        r.components.push_back(c);
    }
    std::vector<int> order(r.components.size());   // the largest first
    for (size_t k = 0; k < order.size(); k++) order[k] = (int)k;
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return r.components[a].vectors > r.components[b].vectors; });
    std::vector<Component> sorted;
    std::vector<int> now(order.size() + 1);
    for (size_t k = 0; k < order.size(); k++) { sorted.push_back(r.components[order[k]]); now[order[k] + 1] = (int)k + 1; }
    r.components = sorted;
    for (auto &s : r.stations) s.component = now[s.component];
    if (r.components.empty()) { error = path + " holds no shots"; return false; }
    r.ok = true;
    return true;
}
