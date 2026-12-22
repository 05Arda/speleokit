// Cross sections at stations, for every format of the map: estimated from the LRUDs, or drawn in the sketch (view cut STATION).
#include <algorithm>
#include <math.h>
#include <set>
#include "cuts.h"

static const char INK[] = " fill=\"none\" stroke=\"#1a1a1a\" stroke-width=\"";
static bool known(double v) { return measuredDim(v); }

double reachLines(const Vec &p, const Vec &dir, const std::vector<Line> &lines)
{
    double best = 1e9;
    for (auto &l : lines) {
        // From the last point back to the first only where the line really closes; nobody drew that wall of an open one.
        double most = 0;
        for (size_t i = 0; i + 1 < l.size(); i++) most = std::max(most, norm(l[i + 1] - l[i]));
        const bool open = l.size() > 2 && norm(l.back() - l[0]) > 2 * most;
        for (size_t i = 0; i + open < l.size(); i++) {
        const Vec s = l[i], e = l[(i + 1) % l.size()] - s, w = s - p;
        const double den = dir.x * e.y - dir.y * e.x;
        if (fabs(den) < 1e-9) continue;
        const double t = (w.x * e.y - w.y * e.x) / den, q = (w.x * dir.y - w.y * dir.x) / den;
        if (t > 0 && q >= 0 && q <= 1) best = std::min(best, t);
        }
    }
    return best;
}

static void thin(const Line &p, size_t a, size_t b, double tol, std::vector<char> &keep)   // Douglas-Peucker
{
    const Vec d = p[b] - p[a];
    double worst = tol;
    size_t at = 0;
    for (size_t i = a + 1; i < b; i++) {
        const double s = dot(d, d) > 0 ? std::min(1.0, std::max(0.0, dot(p[i] - p[a], d) / dot(d, d))) : 0, e = norm(p[i] - (p[a] + d * s));
        if (e > worst) { worst = e; at = i; }
    }
    if (!at) return;
    keep[at] = 1;
    thin(p, a, at, tol, keep);
    thin(p, at, b, tol, keep);
}

// Lines around the points for which in(i, j) holds, between them and the others where v is 0, on a grid of nx by ny points. The outer line comes first.
static std::vector<Line> contours(int nx, int ny, const std::vector<char> &in, const std::vector<double> &v, const std::vector<char> &open)
{
    auto at = [&](int i, int j) { return (size_t)j * nx + i; };
    std::map<size_t, size_t> link;   // from one crossed edge to the next, inside on the left; an edge is its lower point and its axis
    auto edge = [&](int i, int j, int dir) { return 2 * at(i, j) + dir; };
    for (int j = 0; j + 1 < ny; j++) for (int i = 0; i + 1 < nx; i++) {
        const bool k[4] = {!!in[at(i, j)], !!in[at(i + 1, j)], !!in[at(i + 1, j + 1)], !!in[at(i, j + 1)]};
        const size_t e[4] = {edge(i, j, 0), edge(i + 1, j, 1), edge(i, j + 1, 0), edge(i, j, 1)};
        for (int a = 0; a < 4; a++) {
            if (!(k[a] && !k[(a + 1) & 3])) continue;
            int b = a;
            do b = (b + 3) & 3; while (!(!k[b] && k[(b + 1) & 3]));
            link[e[a]] = e[b];
        }
    }
    std::vector<std::pair<double, Line>> found;
    while (!link.empty()) {
        Line line;
        const size_t start = link.begin()->first;
        size_t e = start;
        do {
            const auto it = link.find(e);
            if (it == link.end()) break;
            const size_t p = e / 2, n = p + (e & 1 ? nx : 1);
            const double a = v[p], b = v[n], t = in[p] != in[n] && (a < 0) != (b < 0) ? a / (a - b) : 0.5;
            line.push_back(Vec(p % nx + (e & 1 ? 0 : t), p / nx + (e & 1 ? t : 0), open[in[p] ? n : p] ? 1 : 0));
            e = it->second;
            link.erase(it);
        } while (e != start);
        double area = 0;
        for (size_t i = 0; i < line.size(); i++) { const Vec &p = line[i], &q = line[(i + 1) % line.size()]; area += (p.x * q.y - q.x * p.y) / 2; }
        if (line.size() < 8 || fabs(area) < 9) continue;
        for (int pass = 0; pass < 2; pass++) {   // the grid shows in the raw line
            Line s = line;
            for (size_t i = 0, n = line.size(); i < n; i++) if (!line[i].z) { const Vec m = line[(i + n - 1) % n] * 0.25 + line[i] * 0.5 + line[(i + 1) % n] * 0.25; s[i] = Vec(m.x, m.y); }
            line = s;
        }
        size_t from = 0, distant = 0;
        for (size_t i = 0; i < line.size(); i++) if (line[i].z && !line[(i + line.size() - 1) % line.size()].z) from = i;
        std::rotate(line.begin(), line.begin() + from, line.end());
        line.push_back(line[0]);
        for (size_t i = 0; i < line.size(); i++) if (norm(line[i] - line[0]) > norm(line[distant] - line[0])) distant = i;
        std::vector<char> keep(line.size());
        keep[0] = keep[distant] = 1;
        for (size_t i = 0; i + 1 < line.size(); i++) if (line[i].z != line[i + 1].z) keep[i] = keep[i + 1] = 1;   // z, 1 or 0, counts like a distance
        thin(line, 0, distant, 0.12, keep);
        thin(line, distant, line.size() - 1, 0.12, keep);
        Line slim;
        for (size_t i = 0; i + 1 < line.size(); i++) if (keep[i]) slim.push_back(line[i]);
        if (slim.size() > 2) found.push_back({-fabs(area), slim});
    }
    std::stable_sort(found.begin(), found.end(), [](const std::pair<double, Line> &a, const std::pair<double, Line> &b) { return a.first < b.first; });
    std::vector<Line> out;
    for (auto &f : found) out.push_back(f.second);
    return out;
}

// The passage around the station where the plane of the section cuts it. Where a passage runs on in that plane, the line stays open.
static bool estimate(CrossCut &q, const Lrud *l, const Plane &plane, const Scene &sc)
{
    auto measure = [&] { q.l = q.r = q.up = q.down = 0; for (auto &x : q.shape[0]) { q.l = std::max(q.l, -x.x); q.r = std::max(q.r, x.x); q.down = std::max(q.down, -x.y); q.up = std::max(q.up, x.y); } return true; };
    if (plane.shots) { q.shape = {plane.ring}; q.shots = plane.shots; return measure(); }
    const Vec here = sc.at.at(q.station);
    double look[4] = {0.3, 0.3, 0.3, 0.3};              // left, right, up, down: what was measured, then how far to look
    if (l) for (int i = 0; i < 4; i++) if (known(l->dim[i])) look[i] = std::max(look[i], (double)l->dim[i]);
    for (auto &s : sc.splays) if (s.station == q.station) {
        const Vec d = s.b - s.a;
        const double x = dot(d, plane.right), off = fabs(dot(d, plane.ahead));
        if (off > 0.7 * hypot(x, d.z)) continue;
        look[x > 0] = std::max(look[x > 0], fabs(x)); look[d.z > 0 ? 2 : 3] = std::max(look[d.z > 0 ? 2 : 3], fabs(d.z));
    }
    const double size = std::max(look[0] + look[1], look[2] + look[3]);
    double reach = 0;
    for (double &v : look) reach = std::max(reach, v = 1.3 * v + std::min(1.5, 0.5 * size));
    std::vector<Tube> tubes;
    for (Tube t : sc.tubes) {   // of a long shot only what is near
        const Vec d = t.b - t.a;
        const double length = norm(d), u = length > 0 ? dot(here - t.a, d) / (length * length) : 0, close = std::min(1.0, std::max(0.0, u));
        const double around = 1.5 * reach + 2;
        if (t.hall || t.rock) {
            const auto box = t.box();
            if (here.x < box.first.x - around || here.y < box.first.y - around || here.z < box.first.z - around || here.x > box.second.x + around || here.y > box.second.y + around || here.z > box.second.z + around) continue;
            tubes.push_back(t);
            if (t.rock || here.x < box.first.x || here.y < box.first.y || here.z < box.first.z || here.x > box.second.x || here.y > box.second.y || here.z > box.second.z) continue;
            for (int n = 0; n < 4; n++) {      // one large space, however little of it was measured from here
                const Vec corner(n & 1 ? box.second.x : box.first.x, n & 2 ? box.second.y : box.first.y, here.z);
                const double x = dot(corner - here, plane.right);
                look[x > 0] = std::max(look[x > 0], fabs(x) + 1);
            }
            look[2] = std::max(look[2], box.second.z - here.z + 1); look[3] = std::max(look[3], here.z - box.first.z + 1);
            continue;
        }
        double wide = 0;
        for (int i = 0; i < (t.round ? 1 : 4); i++) wide = std::max(wide, std::max(t.da[i], t.db[i]));
        if (norm(here - (t.a + d * close)) > wide + around) continue;
        double from = u - (around + wide) / std::max(length, 0.01), to = u + (around + wide) / std::max(length, 0.01);
        const double before = dot(t.a - here, plane.ahead), along = dot(d, plane.ahead);
        if (fabs(along) > 0.01) {              // what is farther before or behind the plane than it is wide does not reach it
            const double x = (-wide - 0.5 - before) / along, y = (wide + 0.5 - before) / along;
            from = std::max(from, std::min(x, y)); to = std::min(to, std::max(x, y));
        }
        else if (fabs(before) > wide + 0.5) continue;
        from = std::max(0.0, from); to = std::min(1.0, to);
        if (from >= to) continue;
        if (from > 0 || to < 1) {
            const Tube w = t;
            auto mix = [&](double f, Vec &p, Vec &side, double *dims) { p = w.a + d * f; side = w.ra + (w.rb - w.ra) * f; for (int i = 0; i < 4; i++) dims[i] = w.da[i] + (w.db[i] - w.da[i]) * f; };
            if (from > 0) { mix(from, t.a, t.ra, t.da); t.endA = 0; }
            if (to < 1) { mix(to, t.b, t.rb, t.db); t.endB = 0; }
        }
        tubes.push_back(t);
    }
    const Vec zeroAt = fieldOrigin(tubes);
    Field f;
    if (!f.build(shifted(tubes, zeroAt * -1), std::min(0.4, std::max(0.03, size / 60)))) return false;
    const Vec p = here - zeroAt;
    const double step = std::max(f.cell, std::max(look[0] + look[1], look[2] + look[3]) / 900);
    const int left = (int)(look[0] / step) + 2, below = (int)(look[3] / step) + 2, nx = left + (int)(look[1] / step) + 3, ny = below + (int)(look[2] / step) + 3;
    std::vector<double> v((size_t)nx * ny);
    std::vector<char> in(v.size()), open(v.size());
    auto at = [&](int i, int j) { return (size_t)j * nx + i; };
    for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) v[at(i, j)] = f.exact(p + plane.right * ((i - left) * step) + Vec(0, 0, (j - below) * step));
    size_t start = v.size();
    double least = 1e18;   // the station, or the nearest place in the passage if it is on the wall
    for (int j = 1; j + 1 < ny; j++) for (int i = 1; i + 1 < nx; i++) if (v[at(i, j)] < 0) { const double d = hypot(i - left, j - below); if (d < least) { least = d; start = at(i, j); } }
    if (start == v.size()) return false;
    std::vector<size_t> todo{start};
    in[start] = 1;
    while (!todo.empty()) {
        const size_t n = todo.back();
        const int i = (int)(n % nx), j = (int)(n / nx);
        todo.pop_back();
        for (auto &s : {std::make_pair(1, 0), std::make_pair(-1, 0), std::make_pair(0, 1), std::make_pair(0, -1)}) {
            const int a = i + s.first, b = j + s.second;
            const size_t k = at(a, b);
            if (in[k] || !(v[k] < 0)) continue;
            if (a < 1 || b < 1 || a > nx - 2 || b > ny - 2) open[k] = 1;   // the passage goes on beyond what one looks at
            else { in[k] = 1; todo.push_back(k); }
        }
    }
    q.shape = contours(nx, ny, in, v, open);
    if (q.shape.empty()) return false;
    for (Line &s : q.shape) for (Vec &x : s) x = Vec((x.x - left) * step, (x.y - below) * step, x.z);
    return measure();
}

// Where the drawn section and the measured one do not go together. The nearest of all walls that way counts, or the widest place.
static void compare(Command &c, const std::string &station, const CrossCut &q, const Lrud &l)
{
    static const char *const sides[] = {"to the left", "to the right", "up", "down"};
    static const Vec dirs[] = {Vec(-1, 0), Vec(1, 0), Vec(0, 1), Vec(0, -1)};
    const double most[] = {q.l, q.r, q.up, q.down};
    for (int d = 0; d < 4; d++) {
        if (!known(l.dim[d])) continue;
        const double measured = l.dim[d];
        double best = std::max(0.0, most[d]);
        for (auto &i : q.items) if (i.kind == "wall" || i.kind == "presumed") {
            const Line w = flattened(i.p, i.closed);
            for (size_t n = 0; n + !i.closed < w.size(); n++) { const double e = reachLines(Vec(), dirs[d], {{w[n], w[(n + 1) % w.size()]}}); if (e < 1e8 && fabs(e - measured) < fabs(best - measured)) best = e; }
        }
        const double off = fabs(best - measured);
        if (off > 0.5 && off > 0.25 * measured) c.out.diags.push_back({"info", "", "The section drawn at station " + station + " reaches " + num(best, 1) + " m " + sides[d] + ", but the measured distance is " + num(measured, 1) + " m", 0, 0});
    }
}

int CrossCuts::find(Command &c, const Result &r, int comp, std::vector<View> &views, long zero, const std::string &want)
{
    const std::string format = c.get("format", "speleokit");
    style = format == "framed" ? Framed : format == "plain" ? Bare : Usual;
    tr = style != Usual || c.get("lang") == "tr";
    View *plan = nullptr;
    for (auto &v : views) if (!v.section) plan = &v;
    auto name = [&](long id) { return text(stationName(r, id)); };

    std::map<long, std::vector<Item>> sketch;
    std::set<long> drawn;
    if (c.has("sketch")) {
        Sketch sk;
        const Scene &sc = (plan ? *plan : views[0]).sc;
        if (int code = readCutSketch(c, r, sc, sk)) return code;
        for (auto &i : sk.items) for (auto &kv : sc.at) if (name(kv.first) == i.at) sketch[kv.first].push_back(i);
        for (auto &kv : sketch) {
            int walls = 0;
            bool more = false;
            for (auto &i : kv.second) { walls += i.kind == "wall"; more |= i.kind == "presumed"; }
            if (walls) drawn.insert(kv.first);
            if (walls == 1 && !more) for (auto &i : kv.second) if (i.kind == "wall") i.closed = true;
        }
    }
    const std::string filling = c.get("cut-content", "known");
    if (filling != "known" && filling != "none") return c.fail("--cut-content is known or none", USAGE_ERROR);
    if (want == "none") return OK;
    if (!plan) { if (c.has("cuts") || !drawn.empty()) c.out.diags.push_back({"info", "", "Cross sections are left out: they need the plan, where their places are marked (see --views)", 0, 0}); return OK; }
    const Scene &sc = plan->sc;
    std::map<long, const Lrud *> full, any;
    std::map<long, std::vector<const Lrud *>> faced;   // more than one where surveys meet
    for (auto &l : r.lruds) {
        if (l.splay || !sc.at.count(l.station) || !(fabs(l.azimuth) < 1000)) continue;
        faced[l.station].push_back(&l);
        any[l.station] = &l;
        bool all = true;
        for (int i = 0; i < 4; i++) all &= known(l.dim[i]);
        if (all && l.dim[0] + l.dim[1] > 0.2 && l.dim[2] + l.dim[3] > 0.2) full[l.station] = &l;
    }
    std::vector<NoteSign> signs, shown;
    int code = quietSigns(c, r, sc, true, signs);
    const bool notes = c.get("formations", style != Usual ? "notes" : "none") == "notes";
    if (!code && filling == "known" && (notes || !c.has("formations"))) code = quietSigns(c, r, sc, notes, shown);
    if (code) return code;
    const std::vector<CutPlace> ranked = cutPlaces(r, sc, signs, plan->sk.items, drawn);
    std::set<long> byShots;                    // there the wall shots stand in for a missing LRUD
    for (auto &p : ranked) { if (p.how == "wall shots" && !full.count(p.station)) byShots.insert(p.station); if (p.asks) wishes.push_back({p.station, p.note}); }
    auto possible = [&](long id) { return full.count(id) || drawn.count(id) || byShots.count(id); };
    const Scene way = makeScene(r, comp, 90, zero);
    auto along = [&](long id) { return way.at.count(id) ? way.at.at(id).x : 0; };
    auto sorted = [&](std::vector<long> &v) { std::stable_sort(v.begin(), v.end(), [&](long a, long b) { return along(a) < along(b); }); };

    std::vector<long> chosen, extra;
    std::set<long> asked = drawn;
    auto has = [&](long id) { return std::find(chosen.begin(), chosen.end(), id) != chosen.end(); };
    bool automatic = false;
    if (want == "all") {
        byStation = true;
        std::vector<long> order;               // as surveyed
        for (auto &s : r.shots) { order.push_back(s.from); order.push_back(s.to); }
        for (auto &kv : sc.at) order.push_back(kv.first);
        for (long id : order) if (possible(id) && !has(id)) { chosen.push_back(id); asked.insert(id); }
        if (chosen.empty()) c.out.diags.push_back({"info", "", "No cross sections: no station has a complete LRUD (left, right, up and down)", 0, 0});
    }
    else if (want == "auto" || want == "drawn") {
        automatic = true;
        chosen.assign(drawn.begin(), drawn.end());
        if (want == "auto") for (long id : autoCuts(ranked, sc, drawn.size() < 4 ? 4 - drawn.size() : 0)) chosen.push_back(id);
    }
    else {
        for (size_t i = 0; i <= want.size();) {
            const size_t e = std::min(want.size(), want.find(',', i));
            const std::string s = want.substr(i, e - i);
            i = e + 1;
            long id = 0;
            for (auto &kv : sc.at) if (name(kv.first) == s) id = kv.first;
            if (!id || !possible(id)) return c.fail("--cuts: " + (id ? "station " + s + " has no complete LRUD (left, right, up and down), no wall shots all around to stand in, and no wall in the sketch (view cut " + s + ")" : "no station " + s), id ? USAGE_ERROR : NOT_FOUND);
            if (!has(id)) chosen.push_back(id);
            asked.insert(id);
        }
        for (long id : drawn) if (!has(id)) extra.push_back(id);
        sorted(extra);
        chosen.insert(chosen.end(), extra.begin(), extra.end());
    }
    oneRow = automatic && drawn.empty() && style != Usual && chosen.size() <= 4;

    for (long s : chosen) {
        CrossCut q;
        q.station = s;
        q.rank = (int)all.size();
        q.asked = asked.count(s) > 0;
        q.along = along(s);
        q.drawn = drawn.count(s) > 0;
        if (sketch.count(s)) q.items = sketch[s];
        if (q.drawn) {
            q.l = q.r = q.up = q.down = -1e9;
            for (auto &i : q.items) if (i.kind == "wall" || i.kind == "presumed") for (auto &p : flattened(i.p, i.closed)) { q.l = std::max(q.l, -p.x); q.r = std::max(q.r, p.x); q.down = std::max(q.down, -p.y); q.up = std::max(q.up, p.y); }
        }
        double az = 0;
        const Lrud *fit = nullptr;
        if (q.drawn && faced.count(s)) {   // the one that the drawing resembles
            double least = 1e18;
            bool differ = false;
            for (const Lrud *l : faced[s]) {
                const double off = (known(l->dim[0]) ? fabs(l->dim[0] - q.l) : 1) + (known(l->dim[1]) ? fabs(l->dim[1] - q.r) : 1);
                differ |= fabs(remainder(l->azimuth - faced[s][0]->azimuth, 360)) > 30;
                if (off < least - 1e-6) { least = off; fit = l; }
            }
            if (differ) c.out.diags.push_back({"info", "", "Station " + name(s) + " has LRUDs that look different ways; the drawn section goes with the one towards " + num(fmod(fit->azimuth + 720, 360), 0) + " degrees, which is most like it", 0, 0});
        }
        if (fit) az = fit->azimuth;
        else if (!q.drawn && (full.count(s) || any.count(s))) az = (full.count(s) ? full : any)[s]->azimuth;
        else if (!q.drawn) facing(r, s, az);
        else if (facing(r, s, az)) c.out.diags.push_back({"info", "", "The section drawn at station " + name(s) + " has no LRUD to say which way it looks; its left and right are taken along the shots there, towards " + num(fmod(az + 720, 360), 0) + " degrees", 0, 0});
        else c.out.diags.push_back({"info", "", "The section drawn at station " + name(s) + " is taken to look north: there is neither an LRUD nor a horizontal shot", 0, 0});
        q.right = Vec(cos(az * M_PI / 180), -sin(az * M_PI / 180));
        if (!q.drawn) {
            const Lrud *l = full.count(s) ? full[s] : any.count(s) ? any[s] : nullptr;
            const Plane plane = cutPlane(sc, s, l, az);
            q.right = plane.right;
            if (!estimate(q, l, plane, sc)) continue;
            if (fabs(plane.azimuth - az) > 7) c.out.diags.push_back({"info", "", "The section at station " + name(s) + " is turned by " + num(fabs(plane.azimuth - az), 0) + " degrees from left and right of the LRUD, into the plane in which the wall shots there were taken", 0, 0});
            if (filling == "known") collectThings(q, views, shown);
        }
        else {
            if (fit) compare(c, name(s), q, *fit);
            const Vec p = plan->flat(sc.at.at(s));
            for (const Vec &e : {p - q.right * q.l, p + q.right * q.r}) { plan->lo = Vec(std::min(plan->lo.x, e.x), std::min(plan->lo.y, e.y)); plan->hi = Vec(std::max(plan->hi.x, e.x), std::max(plan->hi.y, e.y)); }
        }
        q.name = name(s);
        all.push_back(q);
    }
    if (automatic) std::sort(all.begin(), all.end(), [](const CrossCut &a, const CrossCut &b) { return a.along < b.along; });
    byStation |= all.size() > 26;
    letter();
    std::string lost;
    for (auto &kv : sketch) if (!has(kv.first)) lost += (lost.empty() ? "" : ", ") + name(kv.first);
    if (!lost.empty()) c.out.diags.push_back({"info", "", "Left out what the sketch has in the view cut of " + lost + ": there is no wall in it, and no section at that station (see --cuts)", 0, 0});
    return OK;
}

void CrossCuts::letter() { if (!byStation) for (size_t i = 0; i < all.size(); i++) all[i].name = std::string(1, (char)('A' + i)); }

bool CrossCuts::giveWay()
{
    size_t last = all.size();
    for (size_t i = 0; i < all.size(); i++) if (!all[i].asked && (last == all.size() || all[i].rank > all[last].rank)) last = i;
    if (last == all.size()) return false;
    all.erase(all.begin() + last);
    letter();
    return true;
}

int CrossCuts::count(bool drawn) const { int n = 0; for (auto &q : all) n += q.drawn == drawn; return n; }

double CrossCuts::side(double u) const   // room beside a section for its name
{
    double w = 0;
    if (byStation) for (auto &q : all) w = std::max(w, textWidth(q.name + "'", 2.8 * u));
    return std::max(7 * u, w + 4 * u);
}
double CrossCuts::markRoom(double u) const { return side(u) + 3 * u; }

// How far a section reaches from its station on the page, with symbols and texts. m: mm for a metre.
CrossCuts::Extent CrossCuts::extent(const CrossCut &q, double m, double u) const
{
    Extent e{q.l * m, q.r * m, q.up * m, q.down * m};
    auto grow = [&](double x0, double y0, double x1, double y1) { e.l = std::max(e.l, -x0); e.r = std::max(e.r, x1); e.up = std::max(e.up, y1); e.down = std::max(e.down, -y0); };
    for (auto &i : q.items) {
        if (i.kind == "wall" || i.kind == "presumed") continue;
        const double z = i.kind == "symbol" ? (i.size > 0 ? i.size : 3 * u) / 2 : 0, w = i.kind == "text" ? textWidth(i.words, 2.2 * u) / 2 : z;
        for (auto &p : i.p.size() > 1 && i.kind != "symbol" ? flattened(i.p, i.closed) : i.p) grow(p.x * m - w, p.y * m - (i.kind == "text" ? 0.6 * u : z), p.x * m + w, p.y * m + (i.kind == "text" ? 2 * u : z));
    }
    return e;
}

bool CrossCuts::pack(double n, double W, double most, double u)
{
    height = 0;
    scale = n;
    if (off || all.empty()) return true;
    std::vector<double> sizes;
    bool telling = false;                      // something to recognise in them: then each has to be large enough for it
    for (auto &q : all) { sizes.push_back(std::max(q.l + q.r, q.up + q.down)); telling |= q.shots || !q.things.empty(); q.scale = 0; }
    std::sort(sizes.begin(), sizes.end());
    static const double scales[] = {10, 20, 25, 50, 100, 200, 250, 500, 1000, 2000, 2500, 5000, 10000, 20000, 25000, 50000, 100000};
    const double largest = sizes.back(), middle = sizes[sizes.size() / 2], beside = 2 * side(u), head = (style == Bare ? 11 : 16) * u;
    double legible = 0;                        // mm; 0: all at one scale
    auto wrap = [&](double s, double W, bool stack) {
        double x = 0, tallest = 0;
        std::vector<double> wide, tall;
        std::map<double, int> common;
        for (auto &q : all) {
            const double size = std::max(q.l + q.r, q.up + q.down);
            q.scale = 0;
            if (legible > 0) {                 // one that would be tiny is drawn larger, one that finds no room smaller, and says so
                double own = s;
                for (int i = 16; i >= 0 && size * 1000 / own < legible; i--) if (scales[i] < own) own = scales[i];
                for (int i = 0; i < 17 && shrink && ((q.up + q.down) * 1000 / own > most - head - 4 * u || (q.l + q.r) * 1000 / own > W - beside) && size * 1000 / scales[i] >= legible; i++) if (scales[i] > own) own = scales[i];
                q.scale = own;
                common[own]++;
            }
        }
        for (auto &k : common) if (k.second > common[s]) s = k.first;   // the heading has the scale of most
        for (auto &q : all) {
            if (q.scale == s) q.scale = 0;
            const Extent e = extent(q, 1000 / (q.scale > 0 ? q.scale : s), u);
            wide.push_back(e.l + e.r + beside);
            tall.push_back(std::max(e.up + e.down, oneRow ? 0 : 3 * u) + (q.scale > 0 ? 3.6 * u : 0));
            if (wide.back() > W) return false;
            tallest = std::max(tallest, tall.back());
        }
        rows.assign(1, Row{{}, 0});
        double column = 0, broad = 0;          // height and width of the last column
        for (size_t i = 0; i < all.size(); i++) {
            Row *row = &rows.back();
            if (stack && !row->columns.empty() && column + 4 * u + tall[i] <= tallest && x + std::max(0.0, wide[i] - broad) <= W) {   // small ones above each other beside a high one
                row->columns.back().push_back(i);
                x += std::max(0.0, wide[i] - broad);
                broad = std::max(broad, wide[i]);
                column += 4 * u + tall[i];
            }
            else {
                if (x + wide[i] > W) { if (oneRow && !stack) return false; rows.push_back(Row{{}, 0}); row = &rows.back(); x = 0; }
                row->columns.push_back({i});
                x += broad = wide[i];
                column = tall[i];
            }
            row->high = std::max(row->high, column);
        }
        height = head + (rows.size() - 1) * 5 * u;
        for (auto &r : rows) height += r.high;
        scale = s;
        return height <= most;
    };
    auto place = [&](double s) {
        if (!wrap(s, W, false)) return telling && all.size() > 1 && wrap(s, W, true);
        const size_t least = rows.size();
        double w = W;
        while (least > 1 && wrap(s, w * 0.98, false) && rows.size() == least) w *= 0.98;   // rows of about the same length
        return least == 1 || wrap(s, w, false);
    };
    if (oneRow) {
        double f = 1;
        for (double t : {1.0, 2.0, 2.5, 4.0, 5.0, 10.0, 20.0}) { f = t; if (largest * (1000 / n) * t >= 16 * u) break; }
        if (!telling) return place(n / f);
        legible = 13 * u;
        for (double t : {f, 5.0, 4.0, 2.5, 2.0, 1.0}) if (t <= f && place(n / t)) return true;
        legible = 9 * u;
        return place(n) || (shrink && (place(2 * n) || place(5 * n)));
    }
    // At the scale of the sheet, larger if that says nothing. Smaller only if somebody fixed that scale, and not below what one can read.
    const double least = (style == Usual ? 8 : 16) * u;
    double full = 1e9;                         // the smallest one with symbols or texts in it
    for (auto &q : all) for (auto &i : q.items) if (i.kind == "symbol" || i.kind == "text") full = std::min(full, std::max(q.l + q.r, q.up + q.down));
    double s = n;
    for (int i = 16; i >= 0 && scales[i] >= n / 20 && (largest * 1000 / s < least || middle * 1000 / s < 0.55 * least || full * 1000 / s < 15 * u); i--) if (scales[i] < n) s = scales[i];
    if (telling) {
        for (double mm_ : {20.0, 13.0, 9.0}) {
            legible = mm_ * u;
            double t = s;
            for (int i = 16; i >= 0 && scales[i] >= n / 20 && middle * 1000 / t < 1.3 * legible; i--) if (scales[i] < t) t = scales[i];
            for (;;) {
                if (place(t)) return true;
                const double *bigger = std::upper_bound(scales, scales + 17, t * 1.0001);
                if (bigger == scales + 17 || (*bigger > n * 1.0001 && !shrink) || largest * 1000 / *bigger < legible) break;
                t = *bigger;
            }
        }
        legible = 0;
    }
    for (;;) {
        if (place(s)) return true;
        const double *bigger = std::upper_bound(scales, scales + 17, s * 1.0001);
        if (bigger == scales + 17 || (*bigger > n * 1.0001 && !shrink) || ((style != Usual || *bigger > n) && (middle * 1000 / *bigger < 6 * u || largest * 1000 / *bigger < 9 * u))) return false;
        s = *bigger;
    }
}

void CrossCuts::draw(Svg &o, Symbols &signs, double sheetScale, double u, std::set<std::string> &used)
{
    if (all.empty()) return;
    const double beside = side(u), wide = std::max(1.0, sqrt(u));
    const bool mixed = count(true) && count(false);   // then an estimate has to look like one
    auto width = [&](double v) { return std::string(INK) + mm(v * wide) + "\""; };
    auto outer = [&](double v) { return wall > 0 ? std::string(INK) + mm(wall) + "\"" : width(v); };
    o.open("cross-sections", tr ? "Enine kesitler" : "Cross sections");
    if (style != Bare) o.rect(x, y, w, height, style == Framed ? width(0.18) : std::string(INK) + "0.25\"");
    if (style == Bare) { if (scale != sheetScale) o.write(x, y + 3 * u, 2.4 * u, "Enine kesitler 1:" + plain(scale)); }
    else if (style == Framed) o.write(x + w / 2, y + 5 * u, 3.4 * u, "ENİNE KESİTLER" + (scale == sheetScale ? std::string() : "  (Ölçek 1:" + plain(scale) + ")"), " text-anchor=\"middle\" font-weight=\"bold\"");
    else o.write(x + 2, y + 5, 3.2, std::string(tr ? "Enine kesitler" : "Cross sections") + (scale == sheetScale ? "" : " 1:" + plain(scale)), " font-weight=\"bold\"");
    const std::string weight = style == Bare ? " text-anchor=\"middle\"" : " text-anchor=\"middle\" font-weight=\"bold\"";
    content.clear(); assumed.clear(); left.clear();
    double floor = y + height - 4 * u, gap = 1e9;
    for (auto &r : rows) floor -= r.high + 5 * u;
    for (auto &row : rows) {
        floor += row.high + 5 * u;             // all of a row on one line
        auto broad = [&](const std::vector<size_t> &column) { double v = 0; for (size_t n : column) { const Extent e = extent(all[n], metre(all[n]), u); v = std::max(v, e.l + e.r + 2 * beside); } return v; };
        double sum = 0;
        for (auto &column : row.columns) sum += broad(column);
        gap = std::min(gap, (w - sum) / row.columns.size());
        double from = x + gap / 2;
        for (auto &column : row.columns) {
        double base = floor;
        for (size_t k = column.size(); k--;) {
            const CrossCut &q = all[column[k]];
            const double m = metre(q);
            const Extent e = extent(q, m, u);
            const double at = from + (broad(column) - e.l - e.r) / 2;
            if (q.scale > 0) { o.write(at + (e.l + e.r) / 2, base - 0.2 * u, 2.1 * u, "(1:" + plain(q.scale) + ")", " text-anchor=\"middle\""); base -= 3.6 * u; }
            const double cx = at + e.l, cy = base - e.down, mid = cy - (e.up - e.down) / 2, off = std::max(3.4 * u, 2 * u + (byStation ? textWidth(q.name + "'", 2.8 * u) / 2 : 0));
            base -= std::max(e.up + e.down, oneRow ? 0 : 3 * u) + 4 * u;
            auto page = [&](const Line &l) { Line r; for (auto &p : l) r.push_back(Vec(cx + p.x * m, cy - p.y * m)); return r; };
            std::vector<Line> closed;
            for (auto &i : q.items) if (i.kind == "wall" && i.closed) closed.push_back(flattened(page(i.p), true));
            if (!q.shape.empty()) {
                const std::string stroke = mixed ? width(0.3) + " stroke-dasharray=\"1.2 0.8\"" : style == Usual ? std::string(" fill=\"#f1ede3\" stroke=\"#1a1a1a\" stroke-width=\"0.5\"") : outer(style == Bare ? 0.6 : 0.45);
                std::string d, whole;
                int pieces = 0;
                Line piece;                    // of the wall, up to where the passage goes on in the plane of the section
                auto done = [&](bool all_) { if (piece.size() > 1) { d += curve(piece, all_); pieces++; } piece.clear(); };
                const Line &s = q.shape[0], p = page(s);
                size_t first = 0;
                for (size_t i = 0; i < s.size(); i++) if (s[i].z && s[(i + 1) % s.size()].z) first = i + 1;
                for (size_t i = 0; i < s.size(); i++) { const size_t a = (first + i) % s.size(), b = (a + 1) % s.size(); piece.push_back(p[a]); if (first && s[a].z && s[b].z) done(false); }
                done(!first);
                for (size_t i = 0; i < q.shape.size(); i++) { whole += curve(page(q.shape[i]), true); if (i) d += curve(page(q.shape[i]), true); }
                if (pieces > 1 && style == Usual) o.add("<path d=\"" + whole + "\" fill=\"#f1ede3\" fill-rule=\"evenodd\"/>");
                o.add("<path d=\"" + d + "\"" + (pieces > 1 && style == Usual ? width(0.5) : stroke) + (q.shape.size() > 1 ? " fill-rule=\"evenodd\"" : "") + " stroke-linejoin=\"round\"/>");
                if (!q.things.empty()) fill(o, signs, q, cx, cy, u, used);
            }
            for (auto &i : q.items) if (i.kind == "water") {
                used.insert(i.kind);
                if (style == Usual) { o.add("<path d=\"" + curve(page(i.p), true) + "\" fill=\"#cfe3f1\" stroke=\"#3b7ba8\" stroke-width=\"0.2\"/>"); continue; }
                std::vector<std::vector<Line>> where{{flattened(page(i.p), true)}};
                if (!closed.empty()) where.push_back(closed);
                o.add("<path d=\"" + curve(page(i.p), true) + "\"" + width(0.25) + "/>");
                drawGround(o, "lake", where, 0.55 * u);
            }
            for (auto &i : q.items) {
                if (i.kind == "water" || i.kind == "symbol" || i.kind == "text") continue;
                const Line l = page(i.p);
                if (i.kind == "boulder") { o.add("<path d=\"" + curve(l, true) + "\" fill=\"#ffffff\" stroke=\"#1a1a1a\" stroke-width=\"0.25\" stroke-linejoin=\"round\"/>"); o.add("<path d=\"" + boulderMarks(l, 0.7 * u) + "\"" + INK + "0.15\"/>"); }
                else o.add("<path d=\"" + curve(l, i.closed) + "\"" + (i.kind == "line" ? width(0.22) : outer(style == Bare ? 0.6 : 0.5)) + (i.kind == "presumed" ? " stroke-dasharray=\"2 1.2\"" : "") + " stroke-linecap=\"round\" stroke-linejoin=\"round\"/>");
                if (i.kind != "wall") used.insert(i.kind);
            }
            for (auto &i : q.items) if (i.kind == "symbol") for (auto &p : page(i.p)) { signs.place(o, i.name, p.x, p.y, i.size > 0 ? i.size : 3 * u, i.turn); used.insert("symbol " + i.name); }
            for (auto &i : q.items) if (i.kind == "text") { const Line p = page(i.p); o.write(p[0].x, p[0].y, 2.2 * u, i.words, " text-anchor=\"middle\""); }
            o.write(at - off, mid + u, 2.8 * u, q.name, weight);
            o.write(cx + e.r + off, mid + u, 2.8 * u, q.name + "'", weight);
        }
        from += broad(column) + gap;
        }
    }
    o.close();
}

void CrossCuts::marks(Svg &o, const View &v, const std::function<Vec(const Vec &)> &on, double u, const std::vector<Line> &walls, std::vector<Vec> &ink, std::vector<Box> &taken)
{
    if (all.empty()) return;
    const double k = on(Vec(1, 0)).x - on(Vec(0, 0)).x, tick = wall > 0 ? std::min(0.4 * u, std::max(0.3, 1.4 * wall)) : 0.4 * u;
    auto inner = [&](double edge) { return wall > 0 ? std::min(1.2 * u, 0.7 * edge) : 1.2 * u; };   // both ticks do not meet in a narrow passage
    const std::string weight = style == Bare ? " text-anchor=\"middle\"" : " text-anchor=\"middle\" font-weight=\"bold\"";
    o.open("cut-marks", tr ? "Kesit noktaları" : "Section marks");
    hidden.clear();
    if (oneRow || (all.size() <= 4 && !byStation)) for (auto &q : all) {   // so few that both ends always get their letter
        const Vec p = on(v.flat(v.sc.at.at(q.station))), dir(q.right.x, -q.right.y);
        for (int s : {-1, 1}) {
            double edge = (s < 0 ? q.l : q.r) * k;
            if (!walls.empty()) { const double to = reachLines(p, dir * s, walls); if (to < 3 * edge + 5 * u) edge = to; }   // the wall of the sketch
            double more = 0;
            for (int tries = 0; tries < 12; tries++, more += u) {
                const Vec n = p + dir * (s * (edge + 5.2 * u + more));
                bool hit = false;
                for (auto &z : ink) hit |= fabs(z.x - n.x) < 2 * u && fabs(z.y - n.y) < 1.9 * u;
                for (auto &z : taken) hit |= n.x - 1.6 * u < z.x1 && z.x0 < n.x + 1.6 * u && n.y - 1.5 * u < z.y1 && z.y0 < n.y + 1.5 * u;
                if (!hit) break;
                if (tries == 11) more = -1.1 * u;
            }
            const Vec f = p + dir * (s * (edge - inner(edge))), t = p + dir * (s * (edge + 3.2 * u + more)), n = p + dir * (s * (edge + 5.2 * u + more));
            o.line(f.x, f.y, t.x, t.y, " stroke=\"#1a1a1a\" stroke-width=\"" + mm(tick) + "\"");
            o.write(n.x, n.y + 0.95 * u, 2.6 * u, q.name + (s > 0 ? "'" : ""), weight);
            taken.push_back({std::min(f.x, n.x) - 1.6 * u, std::min(f.y, n.y) - 1.5 * u, std::max(f.x, n.x) + 1.6 * u, std::max(f.y, n.y) + 1.5 * u});
        }
    }
    else {   // often many of them: a name goes only where it covers nothing
        struct Mark { size_t cut; int s; Vec p, dir; double edge, length; bool done; };
        std::vector<Mark> list;
        std::vector<Line> bounds = walls;
        if (walls.empty()) for (auto &l : v.walls) { Line q; for (auto &p : l) q.push_back(on(p)); bounds.push_back(q); }
        for (size_t i = 0; i < all.size(); i++) for (int s : {-1, 1}) {
            Mark a{i, s, on(v.flat(v.sc.at.at(all[i].station))), Vec(all[i].right.x, -all[i].right.y) * s, (s < 0 ? all[i].l : all[i].r) * k, 0, false};
            if (!walls.empty() || all[i].drawn) { const double to = reachLines(a.p, a.dir, bounds); if (to < 3 * a.edge + 5 * u) a.edge = to; }
            list.push_back(a);
        }
        auto strokes = [&](const Vec &f, const Vec &t) { for (int i = 0, n = 1 + (int)(norm(t - f) / (0.5 * u)); i <= n; i++) ink.push_back(f + (t - f) * ((double)i / n)); };
        for (auto &a : list) strokes(a.p + a.dir * (a.edge - inner(a.edge)), a.p + a.dir * (a.edge + 1.2 * u));   // these are drawn in any case
        std::map<size_t, int> named;
        // First with short lines that stay on their side of the walls; a cut that has no name then may get a longer one.
        for (bool longer : {false, true}) for (auto &a : list) {
            if (a.done || (longer && byStation && named[a.cut])) continue;
            const std::string t = all[a.cut].name + (a.s > 0 ? "'" : "");
            const double hw = textWidth(t, 2.6 * u) * 0.55 + 0.3 * u, hh = 1.3 * u, start = a.edge + 1.2 * u;
            const Vec from = a.p + a.dir * start;
            const double most = longer ? 14 * u : std::min(6 * u, reachLines(from, a.dir, bounds) - 0.5 * u);
            for (double more = 0; more <= std::max(0.0, most); more += 0.5 * u) {
                const Vec e = from + a.dir * more, n = e + a.dir * (0.5 * u + std::min(fabs(a.dir.x) > 1e-6 ? hw / fabs(a.dir.x) : 1e9, fabs(a.dir.y) > 1e-6 ? hh / fabs(a.dir.y) : 1e9));
                const Box b{n.x - hw, n.y - hh, n.x + hw, n.y + hh};
                bool hit = b.x0 < v.x + u || b.y0 < v.y + u || b.x1 > v.x + v.w - u || b.y1 > v.y + v.h - u;
                for (auto &z : ink) { if (hit) break; hit = z.x > b.x0 - 0.3 * u && z.x < b.x1 + 0.3 * u && z.y > b.y0 - 0.3 * u && z.y < b.y1 + 0.3 * u; }
                for (auto &z : taken) { if (hit) break; hit = b.x0 < z.x1 && z.x0 < b.x1 && b.y0 < z.y1 && z.y0 < b.y1; }
                bool crosses = false;
                for (double d = 0; d < more && !crosses; d += 0.4 * u) { const Vec q = from + a.dir * d; for (auto &z : taken) crosses |= q.x > z.x0 && q.x < z.x1 && q.y > z.y0 && q.y < z.y1; }
                if (crosses) break;
                if (hit) continue;
                a.length = more;
                a.done = true;
                strokes(from, e);
                o.write(n.x, n.y + 0.95 * u, 2.6 * u, t, weight);
                taken.push_back(b);
                named[a.cut]++;
                break;
            }
        }
        for (auto &a : list) { const Vec f = a.p + a.dir * (a.edge - inner(a.edge)), t = a.p + a.dir * (a.edge + 1.2 * u + a.length); o.line(f.x, f.y, t.x, t.y, " stroke=\"#1a1a1a\" stroke-width=\"" + mm(tick) + "\""); }
        for (size_t i = 0; i < all.size(); i++) if (!named[i]) hidden.push_back(i);
    }
    o.close();
}

void CrossCuts::report(Command &c, const Result &r, double sheetScale) const
{
    std::string missed;
    for (auto &p : wishes) { bool there = false; for (auto &q : all) there |= q.station == p.first; if (!there) missed += (missed.empty() ? "" : ", ") + text(stationName(r, p.first)) + " \"" + p.second + "\""; }
    if (!missed.empty()) c.out.diags.push_back({"info", "", "Notes ask for a cross section that is not on the sheet: " + missed + " (see --cuts and the command cuts)", 0, 0});
    if (all.empty()) return;
    std::string names, lists[2], unmarked, shots, own;
    for (auto &q : all) {
        const std::string s = text(stationName(r, q.station));
        names += (names.empty() ? "" : ", ") + (byStation ? s : q.name + "=" + s);
        if (q.shots) shots += (shots.empty() ? "" : ", ") + s + " (" + str(q.shots) + ")";
        if (q.scale > 0) own += (own.empty() ? "" : ", ") + q.name + "=1:" + plain(q.scale);
        lists[q.drawn] += (lists[q.drawn].empty() ? "" : ", ") + s;
    }
    for (size_t i : hidden) unmarked += (unmarked.empty() ? "" : ", ") + all[i].name;
    c.out.summary.push_back({"cross_sections", quoted(names)});
    if (!lists[1].empty()) c.out.summary.push_back({"cross_sections_from_sketch", quoted(lists[1])});
    if (!lists[0].empty()) c.out.summary.push_back({"cross_sections_estimated_from_lrud", quoted(lists[0])});
    if (!shots.empty()) c.out.summary.push_back({"cross_sections_outlined_by_wall_shots", quoted(shots)});
    if (scale != sheetScale) c.out.summary.push_back({"cross_section_scale", quoted("1:" + plain(scale))});
    if (!own.empty()) c.out.summary.push_back({"cross_sections_at_another_scale", quoted(own)});
    auto joined = [](const std::vector<std::string> &v) { std::string s; for (auto &x : v) s += (s.empty() ? "" : "; ") + x; return s; };
    if (!content.empty()) c.out.summary.push_back({"cross_section_content", quoted(joined(content))});
    if (!assumed.empty()) c.out.diags.push_back({"info", "", "Nobody said where across the passage these are, so their place in the section is assumed: " + joined(assumed) + ". Give it with fact \"formation STATION SIGN\" \"at EAST,NORTH\", in the plan of the sketch, or draw the section (view cut)", 0, 0});
    if (!left.empty()) c.out.diags.push_back({"info", "", "No room for " + joined(left), 0, 0});
    if (!unmarked.empty()) c.out.diags.push_back({"info", "", "No room on the plan for the names of the cross sections " + unmarked + "; only their places are marked. A larger scale or page, or fewer --cuts, would show them", 0, 0});
}
