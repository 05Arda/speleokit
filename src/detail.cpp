// Detail sheets: the cave in parts along its course, each a set of stations, and what one part shows of plan and section.
#include <algorithm>
#include <math.h>
#include <set>
#include "sheet.h"

namespace {
struct Seg { Vec a, b; };
double away(const Vec &p, const Seg &s)
{
    const Vec d = s.b - s.a;
    const double dd = dot(d, d), t = dd > 0 ? std::min(1.0, std::max(0.0, dot(p - s.a, d) / dd)) : 0;
    return norm(p - (s.a + d * t));
}
double nearest(const Vec &p, const std::vector<Seg> &all) { double best = 1e18; for (auto &s : all) best = std::min(best, away(p, s)); return best; }
typedef std::map<long, std::vector<std::pair<long, double>>> Graph;
Graph graph(const Scene &sc, const Stations *only = nullptr)
{
    Graph g;
    for (auto &l : sc.legs) if (!only || (only->count(l.from) && only->count(l.to))) { const double d = norm(l.b - l.a); g[l.from].push_back({l.to, d}); g[l.to].push_back({l.from, d}); }
    return g;
}
// Shortest ways along the survey. from: where each station was reached from.
std::map<long, double> ways(const Graph &g, const std::vector<long> &start, std::map<long, long> *from = nullptr)
{
    std::map<long, double> d;
    std::set<std::pair<double, long>> queue;
    for (long s : start) { d[s] = 0; queue.insert({0, s}); }
    while (!queue.empty()) {
        const auto top = *queue.begin();
        queue.erase(queue.begin());
        const auto it = g.find(top.second);
        if (it != g.end()) for (auto &n : it->second) {
            const double t = top.first + n.second;
            const auto old = d.find(n.first);
            if (old != d.end() && old->second <= t) continue;
            if (old != d.end()) queue.erase({old->second, n.first});
            d[n.first] = t;
            queue.insert({t, n.first});
            if (from) (*from)[n.first] = top.second;
        }
    }
    return d;
}
}

void followSurvey(const Scene &sc, bool section, Item &i)
{
    const Graph g = graph(sc);
    auto flat = [&](long id) { const Vec &p = sc.at.at(id); return section ? Vec(p.x, p.z) : Vec(p.x, p.y); };
    Line p;
    std::vector<long> of;
    for (size_t n = 0; n < i.p.size(); n++) {
        const long a = n ? i.station(n - 1) : 0, b = i.station(n);
        if (a && b && a != b && norm(i.p[n - 1] - flat(a)) < 0.5 && norm(i.p[n] - flat(b)) < 0.5) {
            std::map<long, long> from;
            ways(g, {a}, &from);
            std::vector<long> between;
            if (from.count(b)) for (long s = from[b]; s != a; s = from[s]) between.push_back(s);
            for (size_t k = between.size(); k--;) { p.push_back(flat(between[k])); of.push_back(between[k]); }
        }
        p.push_back(i.p[n]); of.push_back(b);
    }
    i.p = p; i.of = of;
}

Stations stretch(const Scene &plan, const std::vector<long> &way, double reach)
{
    const Graph g = graph(plan);
    Stations on(way.begin(), way.end());
    for (size_t i = 1; i < way.size(); i++) {
        std::map<long, long> from;
        ways(g, {way[i - 1]}, &from);
        for (long s = way[i]; s != way[i - 1] && from.count(s); s = from[s]) on.insert(s);
    }
    for (auto &d : ways(g, std::vector<long>(on.begin(), on.end()))) if (d.second <= reach) on.insert(d.first);
    // What little is left between or behind them comes along, so that no room is cut up for a few shots.
    Stations seen = on;
    for (auto &kv : g) {
        if (!seen.insert(kv.first).second) continue;
        std::vector<long> rest{kv.first};
        double length = 0;
        bool joined = false;
        for (size_t i = 0; i < rest.size(); i++) for (auto &n : g.at(rest[i])) {
            const bool there = on.count(n.first) > 0;
            joined |= there;
            length += there ? n.second : n.second / 2;
            if (seen.insert(n.first).second) rest.push_back(n.first);
        }
        if (joined && length <= reach) on.insert(rest.begin(), rest.end());
    }
    return on;
}

std::vector<Stations> splitCave(const Result &r, const Scene &plan, long zero, const std::function<bool(const Stations &)> &fits, std::string &stuck)
{
    const Graph g = graph(plan);
    // Surveys that are only tied together by coordinates are pieces of their own. As surveyed, that of the entrance first.
    std::vector<long> order{zero};
    for (auto &s : r.shots) for (long id : {s.from, s.to}) if (plan.at.count(id)) order.push_back(id);
    for (auto &kv : plan.at) order.push_back(kv.first);
    std::map<long, double> along;              // for the order of the parts
    std::vector<Stations> open, parts;
    double base = 0;
    for (long id : order) {
        if (!plan.at.count(id) || along.count(id)) continue;
        Stations piece;
        double most = 0;
        for (auto &d : ways(g, {id})) { piece.insert(d.first); along[d.first] = base + d.second; most = std::max(most, d.second); }
        base += most + 1;
        open.push_back(piece);
    }
    while (!open.empty()) {
        const Stations piece = open.back();
        open.pop_back();
        if (fits(piece)) { parts.push_back(piece); continue; }
        if (piece.size() < 3) { stuck.clear(); for (long s : piece) stuck += (stuck.empty() ? "" : " and ") + text(stationName(r, s)); return {}; }
        const Graph mine = graph(plan, &piece);
        auto last = [&](long s) { long e = s; double most = -1; for (auto &d : ways(mine, {s})) if (d.second > most) { most = d.second; e = d.first; } return e; };
        const long a = last(*piece.begin()), b = last(a);
        const std::map<long, double> da = ways(mine, {a}), db = ways(mine, {b});
        std::vector<std::pair<double, long>> line;   // from one end to the other; whatever lies on one side of a place is connected
        for (long s : piece) line.push_back({da.at(s) - db.at(s), s});
        std::sort(line.begin(), line.end());
        std::map<long, double> room;           // half the width of the passage at a station
        for (auto &k : plan.cuts) room[k.station] = std::max(room[k.station], std::max(norm(k.left - plan.at.at(k.station)), norm(k.right - plan.at.at(k.station))));
        double best = 1e18;
        Stations one, two;
        for (size_t n = 1; n < line.size(); n++) {
            if (line[n].first - line[n - 1].first < 1e-6) continue;
            Stations x, y;
            for (size_t i = 0; i < line.size(); i++) (i < n ? x : y).insert(line[i].second);
            auto size = [&](const Stations &s) { Vec lo(1e18, 1e18, 1e18), hi(-1e18, -1e18, -1e18); for (long id : s) { const Vec &p = plan.at.at(id); lo = Vec(std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)); hi = Vec(std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)); } return norm(hi - lo); };
            double cost = std::max(size(x), size(y));
            for (auto &l : plan.legs) if (x.count(l.from) ? y.count(l.to) : y.count(l.from) && x.count(l.to)) cost *= 1.05 + 0.02 * std::min(10.0, room[l.from] + room[l.to]);   // few cuts, and where it is narrow
            if (cost < best) { best = cost; one = x; two = y; }
        }
        if (best > 1e17) { two = piece; two.erase(two.begin()); one = {*piece.begin()}; }
        open.push_back(one);
        open.push_back(two);
    }
    // Two parts that also fit together are one, the smallest first.
    auto span = [&](const Stations &s) { Vec lo(1e18, 1e18), hi(-1e18, -1e18); for (long id : s) { const Vec &p = plan.at.at(id); lo = Vec(std::min(lo.x, p.x), std::min(lo.y, p.y)); hi = Vec(std::max(hi.x, p.x), std::max(hi.y, p.y)); } return norm(hi - lo); };
    for (std::set<std::pair<Stations, Stations>> no;;) {
        double best = 1e18;
        size_t bi = 0, bj = 0;
        for (size_t i = 0; i < parts.size(); i++) for (size_t j = i + 1; j < parts.size(); j++) {
            if (no.count({parts[i], parts[j]})) continue;
            bool joined = false;
            for (auto &l : plan.legs) joined |= (parts[i].count(l.from) && parts[j].count(l.to)) || (parts[j].count(l.from) && parts[i].count(l.to));
            Stations u = parts[i];
            u.insert(parts[j].begin(), parts[j].end());
            const double cost = span(u) * (joined ? 1 : 1.5);
            if (cost < best) { best = cost; bi = i; bj = j; }
        }
        if (best > 1e17) break;
        Stations u = parts[bi];
        u.insert(parts[bj].begin(), parts[bj].end());
        if (!fits(u)) { no.insert({parts[bi], parts[bj]}); continue; }
        parts[bi] = u;
        parts.erase(parts.begin() + bj);
    }
    auto first = [&](const Stations &s) { double d = 1e18; for (long id : s) d = std::min(d, along[id]); return d; };
    std::sort(parts.begin(), parts.end(), [&](const Stations &x, const Stations &y) { return first(x) < first(y); });
    return parts;
}

View partView(const View &full, const std::vector<Stations> &parts, size_t me, double scale, bool quick)
{
    const Stations &own = parts[me];
    const double over = 0.015 * scale;         // so much is drawn twice, beyond the place where two parts meet
    View v;
    v.id = full.id; v.title = full.title; v.section = full.section; v.unrolled = full.unrolled; v.quarter = full.quarter; v.middle = full.middle;
    v.part = true;
    v.sc.measured = full.sc.measured;
    enum { Own, Cut, Next, Other };
    std::vector<int> of;                       // for each leg of the whole
    std::vector<Seg> mine, beyond;
    std::set<long> edge, at = own;
    for (auto &l : full.sc.legs) {
        const bool a = own.count(l.from) > 0, b = own.count(l.to) > 0;
        of.push_back(a && b ? Own : a || b ? Cut : Other);
        if (a && b) { v.sc.legs.push_back(l); mine.push_back({l.a, l.b}); continue; }
        if (!a && !b) continue;
        const Vec near_ = a ? l.a : l.b, far_ = a ? l.b : l.a, d = far_ - near_;
        const double length = norm(d), end = length > 1e-6 ? std::min(1.0, 0.5 + over / length) : 1;
        const long there = a ? l.to : l.from;
        const Vec stop = near_ + d * end;
        Leg k = l;
        (a ? k.b : k.a) = stop;
        v.sc.legs.push_back(k);
        mine.push_back({near_, stop});
        if (end < 1) beyond.push_back({stop, far_}); else at.insert(there);
        edge.insert(there);
        View::Seam s;
        s.p = v.flat(near_ + d * 0.5);
        s.dir = v.flat(d);
        s.dir = norm(s.dir) > 0.05 * length && norm(s.dir) > 1e-6 ? s.dir * (1 / norm(s.dir)) : v.section ? Vec(0, d.z < 0 ? -1 : 1) : Vec(1, 0);
        s.next = 0;
        for (size_t p = 0; p < parts.size(); p++) if (p != me && parts[p].count(there)) s.next = (int)p + 1;
        v.seams.push_back(s);
    }
    for (size_t i = 0; i < of.size(); i++) { const Leg &l = full.sc.legs[i]; if (of[i] == Other && (edge.count(l.from) || edge.count(l.to))) { of[i] = Next; beyond.push_back({l.a, l.b}); } }
    for (long s : at) if (full.sc.at.count(s)) v.sc.at[s] = full.sc.at.at(s);
    for (auto &s : full.sc.splays) if (own.count(s.station)) v.sc.splays.push_back(s);
    for (auto &s : full.sc.cuts) if (own.count(s.station)) v.sc.cuts.push_back(s);
    v.lo = Vec(1e18, 1e18); v.hi = Vec(-1e18, -1e18);
    auto grow = [&](const Vec &p) { v.lo = Vec(std::min(v.lo.x, p.x), std::min(v.lo.y, p.y)); v.hi = Vec(std::max(v.hi.x, p.x), std::max(v.hi.y, p.y)); };
    for (auto &kv : v.sc.at) grow(v.flat(kv.second));
    for (auto &l : v.sc.legs) { grow(v.flat(l.a)); grow(v.flat(l.b)); }
    for (auto &s : v.sc.splays) grow(v.flat(s.b));
    for (auto &q : v.sc.cuts) for (auto &p : {q.left, q.right, q.up, q.down}) grow(v.flat(p));
    if (quick) return v;

    auto flatSegs = [&](const std::vector<Seg> &s) { std::vector<Seg> f; for (auto &q : s) f.push_back({v.flat(q.a), v.flat(q.b)}); return f; };
    const std::vector<Seg> here = flatSegs(mine), there = flatSegs(beyond);
    auto belongs = [&](const Vec &p) { return there.empty() || nearest(p, here) <= nearest(p, there); };
    // A line cut into the pieces for which this is true.
    auto pieces = [](const Line &l, bool closed, const std::function<bool(const Vec &)> &in) {
        std::vector<View::Piece> out;
        std::vector<char> is;
        size_t start = l.size();
        for (auto &p : l) is.push_back(in(p));
        for (size_t i = 0; i < l.size(); i++) if (is[i] && !is[(i + l.size() - 1) % l.size()]) start = std::min(start, i);
        if (start == l.size()) { if (!l.empty() && is[0]) out.push_back({l, closed}); return out; }
        if (!closed) start = 0;
        auto border = [&](Vec a, Vec b) { const bool from = in(a); for (int i = 0; i < 14; i++) { const Vec m = (a + b) * 0.5; (in(m) == from ? a : b) = m; } return (a + b) * 0.5; };
        View::Piece now{{}, false};
        for (size_t n = 0; n < l.size() + closed; n++) {
            const size_t i = (start + n) % l.size(), before = (i + l.size() - 1) % l.size();
            if ((n || closed) && is[i] != is[before]) now.p.push_back(border(l[before], l[i]));
            if (is[i] && n < l.size()) now.p.push_back(l[i]);
            if (!is[i] || n + 1 == l.size() + closed) { if (now.p.size() > 1) out.push_back(now); now.p.clear(); }
        }
        return out;
    };
    if (!full.walls.empty() && !full.sc.tubes.empty()) {
        // Every piece of passage belongs to the shot nearest to it; what goes on beyond the border keeps the end open.
        std::vector<Tube> inside, others;
        for (auto &t : full.sc.tubes) {
            const Vec m = (t.a + t.b) * 0.5;
            double best = 1e18;
            int kind = Other;
            for (size_t i = 0; i < of.size(); i++) { const double d = away(m, {full.sc.legs[i].a, full.sc.legs[i].b}); if (d < best) { best = d; kind = of[i]; } }
            if (kind != Other) inside.push_back(t);
            if (kind != Own && !v.section) others.push_back(t);
        }
        const double size = std::max(v.hi.x - v.lo.x, v.hi.y - v.lo.y), cell = outlineCell(inside, size), fine = std::max(0.0001 * scale, 0.02);
        auto outlines = [&](const std::vector<Tube> &tubes) {
            Field f;
            const Vec zeroAt = fieldOrigin(tubes);
            std::vector<Line> out;
            if (!f.build(shifted(tubes, zeroAt * -1), cell)) return out;
            out = f.outline(v.section ? 1 : 2, fine);
            for (auto &l : out) for (auto &p : l) p = p + v.flat(zeroAt);
            return out;
        };
        v.walls = outlines(inside);
        auto scrap = [&](const View::Piece &q) { double run = 0; for (size_t i = 1; i < q.p.size(); i++) run += norm(q.p[i] - q.p[i - 1]); return !q.closed && run < 0.004 * scale; };   // 4 mm
        for (auto &l : v.walls) for (auto &q : pieces(l, true, belongs)) { if (scrap(q)) continue; for (auto &p : q.p) grow(p); v.own.push_back(q); }
        const Vec margin(0.02 * scale, 0.02 * scale), lo = v.lo - margin, hi = v.hi + margin;
        std::vector<Tube> close;
        for (auto &t : others) {
            double w = 0;
            for (double d : t.da) w = std::max(w, d);
            for (double d : t.db) w = std::max(w, d);
            if (std::max(t.a.x, t.b.x) + w > lo.x && std::min(t.a.x, t.b.x) - w < hi.x && std::max(t.a.y, t.b.y) + w > lo.y && std::min(t.a.y, t.b.y) - w < hi.y) close.push_back(t);
        }
        std::vector<Seg> rest = there;
        for (size_t i = 0; i < of.size(); i++) if (of[i] == Other) rest.push_back({v.flat(full.sc.legs[i].a), v.flat(full.sc.legs[i].b)});
        auto foreign = [&](const Vec &p) { return p.x > lo.x && p.x < hi.x && p.y > lo.y && p.y < hi.y && nearest(p, rest) < nearest(p, here); };
        std::vector<Line> theirs;
        for (auto &l : outlines(close)) {      // points close enough that a straight wall across the window is found
            theirs.push_back({});
            for (size_t i = 0; i < l.size(); i++) {
                const Vec a = l[i], d = l[(i + 1) % l.size()] - a;
                const int n = 1 + (int)(norm(d) / (0.002 * scale));
                for (int k = 0; k < n; k++) theirs.back().push_back(a + d * ((double)k / n));
            }
        }
        for (auto &l : theirs) for (auto &q : pieces(l, true, foreign)) if (!scrap(q)) v.other.push_back(q);
    }
    std::vector<Seg> all, ours;
    for (auto &l : full.sc.legs) (at.count(l.from) && at.count(l.to) ? ours : all).push_back({v.flat(l.a), v.flat(l.b)});
    for (auto &q : here) ours.push_back(q);
    auto close = [&](const Vec &p) { return all.empty() || nearest(p, ours) <= nearest(p, all); };
    for (auto &i : full.sk.items) {
        auto shown = [&](size_t n) { return i.station(n) ? at.count(i.station(n)) > 0 : close(i.p[n]); };
        bool any = i.kind == "floor";
        for (size_t n = 0; n < i.p.size(); n++) any |= shown(n);
        if (!any) continue;
        Item k = i;
        if (i.kind == "symbol") {
            k.p.clear(); k.of.clear();
            for (size_t n = 0; n < i.p.size(); n++) if (shown(n)) { k.p.push_back(i.p[n]); k.of.push_back(i.station(n)); }
        }
        const bool line = i.kind == "wall" || i.kind == "presumed" || i.kind == "line" || i.kind == "contour" || i.kind == "ceiling" || i.kind == "step" || i.kind == "rope" || i.kind == "sling" || i.kind == "stream";
        if (line) {
            const Line whole = flattened(i.p, i.closed);
            if (i.kind == "wall" && i.closed) v.drawn.push_back(whole);
            for (auto &q : pieces(whole, i.closed, [&](const Vec &p) { return belongs(p) && close(p); })) { k.p = q.p; k.closed = q.closed; k.of.clear(); for (auto &p : k.p) grow(p); v.sk.items.push_back(k); }
            continue;
        }
        if (i.kind != "text") for (auto &p : k.p) grow(p);
        v.sk.items.push_back(k);
    }
    return v;
}
