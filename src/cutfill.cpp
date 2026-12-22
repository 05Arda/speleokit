// What stands, lies and hangs in an estimated cross section: known from notes, facts and the sketch, drawn with the signs of the map.
#include <algorithm>
#include <math.h>
#include "cuts.h"

static const char INK[] = " fill=\"none\" stroke=\"#1a1a1a\" stroke-width=\"";

static std::string groundOf(const std::string &sign)   // "" if it is not something that covers the floor
{
    for (const char *g : {"gravel", "clay", "soil", "guano", "bedrock", "blocks"}) if (sign == g) return g;
    return "";
}
static bool hangs(const std::string &s) { return s == "stalactite" || s == "straws" || s == "curtain"; }
static bool elsewhere(const std::string &s) { for (const char *n : {"pit", "bolt", "anchor", "arrow", "draught", "entrance", "continues"}) if (s == n) return true; return false; }   // says nothing about this section

// ---- what belongs in it ----

// Where the plane of the section, or the nearest one parallel to it within CUT_REACH, meets this line. widest: the widest of them instead.
static bool meets(const Line &l, bool closed, const Vec &here, const Vec &right, const Vec &ahead, bool widest, double &x0, double &x1)
{
    const Line q = flattened(l, closed);
    bool any = false;
    for (int n = 0; n <= 8; n++) for (int s : {1, -1}) {
        if (!n && s < 0) continue;
        const double off = s * n * CUT_REACH / 8;
        double a = 1e9, b = -1e9;
        for (size_t i = 0; i + !closed < q.size(); i++) {
            const Vec p = q[i] - here, e = q[(i + 1) % q.size()] - here;
            const double u = dot(p, ahead) - off, v = dot(e, ahead) - off;
            if ((u < 0) == (v < 0)) continue;
            const double x = dot(p, right) + (dot(e, right) - dot(p, right)) * (u / (u - v));
            a = std::min(a, x); b = std::max(b, x);
        }
        if (a > b || (any && b - a <= x1 - x0)) continue;
        any = true;
        x0 = a; x1 = b;
        if (!widest) return true;
    }
    return any;
}

void collectThings(CrossCut &q, const std::vector<View> &views, const std::vector<NoteSign> &signs)
{
    const View *plan = nullptr, *side = nullptr;
    for (auto &v : views) (v.section ? side : plan) = &v;
    if (!plan) return;
    const Vec at = plan->sc.at.at(q.station), here(at.x, at.y), right = q.right, ahead(-right.y, right.x);
    auto level = [&](double z) { return z > at.z - q.down - 1 && z < at.z + q.up + 1; };
    auto within = [&](double x0, double x1) { return x1 > -q.l - 0.5 && x0 < q.r + 0.5; };
    // A plan does not say how high a thing is: it goes with the station that is nearest.
    auto ours = [&](const Vec &p) {
        double best = norm(p - here);
        bool mine = true;
        if (best < 1) return true;
        for (auto &kv : plan->sc.at) { const double d = norm(p - Vec(kv.second.x, kv.second.y)); if (d < best - 1e-6) { best = d; mine = level(kv.second.z); } }
        return mine;
    };
    std::vector<Thing> &out = q.things;
    auto has = [&](const std::string &kind, const std::string &name) { for (auto &t : out) if (t.kind == kind && t.name == name) return true; return false; };
    auto place = [&](Thing t, double x0, double x1) { t.placed = true; t.x0 = std::max(-q.l, x0); t.x1 = std::min(q.r, x1); if (t.x0 > t.x1) t.x0 = t.x1 = x0 > 0 ? q.r : -q.l; out.push_back(t); };

    std::vector<std::pair<std::string, Vec>> told;   // facts with a place: the sketch may show the same thing somewhere near
    for (auto &s : signs) if (s.fact && s.placed && plan->sc.at.count(s.station)) {
        if (elsewhere(s.sign)) continue;
        const Vec o = plan->sc.at.at(s.station), p = Vec(o.x, o.y) + s.by - here;
        told.push_back({s.sign, p + here});
        const double x = dot(p, right), half = s.sign == "boulders" ? s.radius : 0;
        if (fabs(dot(p, ahead)) > std::max(CUT_REACH, half) || !level(o.z) || !within(x, x)) continue;
        Thing t;
        t.kind = s.sign == "water" ? "water" : !groundOf(s.sign).empty() ? "ground" : s.sign == "boulders" && (s.radius || s.height) ? "boulder" : "sign";
        t.name = t.kind == "ground" ? groundOf(s.sign) : t.kind == "sign" ? s.sign : "";
        t.from = "fact"; t.big = s.big || s.height >= 2; t.height = s.height; t.width = 2 * s.radius;
        place(t, x - half, x + half);
    }
    auto same = [&](const std::string &name, const Vec &p) { for (auto &t : told) if (t.first == name && norm(t.second - p) < 3) return true; return false; };

    for (auto &i : plan->sk.items) {
        if (!i.line || i.p.empty()) { if (i.kind == "floor" && i.line) { Thing t; t.from = "sketch"; t.kind = i.name == "lake" ? "water" : "ground"; t.name = i.name == "lake" ? "" : i.name; place(t, -q.l, q.r); } continue; }
        Thing t;
        t.from = "sketch";
        if (i.kind == "symbol") {
            if (elsewhere(i.name)) continue;
            t.kind = i.name == "water" ? "water" : !groundOf(i.name).empty() ? "ground" : "sign";
            t.name = t.kind == "water" ? "" : i.name;
            t.big = i.big;
            for (auto &p : i.p) { const double x = dot(p - here, right); if (fabs(dot(p - here, ahead)) <= CUT_REACH && within(x, x) && ours(p) && !same(i.name, p)) place(t, x, x); }
            continue;
        }
        if (i.kind != "boulder" && i.kind != "water" && i.kind != "area" && i.kind != "stream" && i.kind != "block") continue;
        double x0, x1;
        if (!meets(i.p, i.kind != "stream", here, right, ahead, i.kind == "boulder", x0, x1) || !within(x0, x1)) continue;
        if (i.kind == "stream") { x0 = fabs(x0) < fabs(x1) ? x0 : x1; x1 = x0; }   // where it passes nearest to the station
        const double mid = (std::max(x0, -q.l) + std::min(x1, q.r)) / 2;
        if (!ours(here + right * mid) || (i.kind == "boulder" && same("boulders", here + right * mid))) continue;
        t.kind = i.kind == "stream" || (i.kind == "area" && i.name == "lake") ? "water" : i.kind == "area" ? "ground" : i.kind;
        t.name = t.kind == "ground" ? i.name : "";
        t.stream = i.kind == "stream";
        t.width = i.kind == "boulder" ? x1 - x0 : 0;
        place(t, x0, x1);
    }

    // The long section knows heights and what is before or behind, but not left and right.
    if (side) for (auto &i : side->sk.items) {
        if (!i.line) continue;
        auto close = [&](const Vec &p) {   // along the shot that goes there
            const Vec o = side->sc.at.at(q.station);
            if (!level(p.y)) return false;
            const double dx = p.x - o.x;
            if (fabs(dx) < 0.3) return true;
            for (auto &l : side->sc.legs) {
                if (l.from != q.station && l.to != q.station) continue;
                const long other = l.from == q.station ? l.to : l.from;
                const double run = l.from == q.station ? l.b.x - l.a.x : l.a.x - l.b.x;
                if (!plan->sc.at.count(other) || fabs(run) < 0.1 || run * dx < 0 || fabs(dx) > fabs(run) + 0.5) continue;
                const Vec d = plan->sc.at.at(other) - at;
                if (hypot(d.x, d.y) * dx / run <= CUT_REACH) return true;
            }
            return false;
        };
        Vec lo(1e9, 1e9), hi(-1e9, -1e9);
        bool there = i.kind == "floor";
        const Line l = i.p.size() > 1 && i.kind != "symbol" ? flattened(i.p, i.kind != "stream") : i.p;
        for (auto &p : l) { there |= close(p); lo = Vec(std::min(lo.x, p.x), std::min(lo.y, p.y)); hi = Vec(std::max(hi.x, p.x), std::max(hi.y, p.y)); }
        if (!there && l.size() > 2 && i.kind != "symbol" && i.kind != "stream") { const Vec o = side->sc.at.at(q.station); there = insideLines(Vec(o.x, o.z), {l}) || (lo.x < o.x && hi.x > o.x && level((lo.y + hi.y) / 2)); }
        if (!there) continue;
        Thing t;
        t.from = "long section";
        if (i.kind == "symbol") {
            if (elsewhere(i.name)) continue;
            t.kind = i.name == "water" ? "water" : !groundOf(i.name).empty() ? "ground" : "sign";
            t.name = t.kind == "water" ? "" : i.name;
            t.big = i.big;
        }
        else if (i.kind == "boulder" || i.kind == "water" || i.kind == "stream") { t.kind = i.kind == "stream" ? "water" : i.kind; t.stream = i.kind == "stream"; }
        else if (i.kind == "area" || i.kind == "floor") { t.kind = i.name == "lake" ? "water" : "ground"; t.name = t.kind == "water" ? "" : i.name; }
        else continue;
        const double top = hi.y - at.z;
        bool twin = false;
        for (auto &o : out) if (o.kind == t.kind && o.name == t.name) {
            if (t.kind == "boulder" && !o.height) o.height = hi.y - lo.y;
            if (t.kind == "water" && !t.stream && i.kind != "symbol" && i.kind != "floor" && !(o.level > -1e9)) o.level = top;
            twin = true;
        }
        if (twin) continue;
        if (t.kind == "boulder") t.height = hi.y - lo.y;
        if (t.kind == "water" && !t.stream && i.kind != "symbol" && i.kind != "floor") t.level = top;
        out.push_back(t);
    }

    // Notes, and facts without a place. The note of another station counts if that one is in the section too.
    for (auto &s : signs) {
        if ((s.fact && s.placed) || elsewhere(s.sign)) continue;
        const Vec o = plan->sc.at.at(s.station), d = Vec(o.x, o.y) - here;
        if (s.station != q.station && (fabs(dot(d, ahead)) > CUT_REACH || !within(dot(d, right) + 0.5, dot(d, right) - 0.5) || o.z < at.z - q.down || o.z > at.z + q.up)) continue;
        Thing t;
        t.kind = s.sign == "water" ? "water" : !groundOf(s.sign).empty() ? "ground" : s.sign == "boulders" && (s.radius || s.height) ? "boulder" : "sign";
        t.name = t.kind == "ground" ? groundOf(s.sign) : t.kind == "sign" ? s.sign : "";
        t.from = s.fact ? "fact" : "note";
        t.big = s.big || s.height >= 2; t.height = s.height; t.width = 2 * s.radius;
        bool twin = false;
        for (auto &x : out) {   // drawn already: then only the size is new
            const bool stone = s.sign == "boulders" && (x.kind == "boulder" || (x.kind == "ground" && x.name == "blocks" && !s.height && !s.radius));
            if (!stone && !(x.kind == t.kind && x.name == t.name) && !(s.sign == "flowstone" && x.kind == "ground" && x.name == "flowstone")) continue;
            if (!twin && (t.height || t.width)) { if (t.height) x.height = t.height; if (t.width) { const double m = (x.x0 + x.x1) / 2; x.width = t.width; if (x.placed) { x.x0 = m - t.width / 2; x.x1 = m + t.width / 2; } } if (stone) x.kind = "boulder"; }
            x.big |= t.big;
            twin = true;
        }
        if (!twin) out.push_back(t);
    }
}

// ---- drawing ----

namespace {
struct Profile {   // floor and roof of the section on the page, y down
    double x0, step;
    std::vector<double> floor, roof;
    size_t index(double x) const { return (size_t)std::min((double)floor.size() - 1, std::max(0.0, (x - x0) / step)); }
    double bottom(double a, double b) const { double v = 1e9; for (size_t i = index(a), e = index(b); i <= e; i++) v = std::min(v, floor[i]); return v; }   // the highest place of the floor there
    double top(double a, double b) const { double v = -1e9; for (size_t i = index(a), e = index(b); i <= e; i++) v = std::max(v, roof[i]); return v; }
    double end() const { return x0 + step * (floor.size() - 1); }
};
}

static Profile profile(const std::vector<Line> &lines, double cx, double cy)   // of the space that holds the station, on from there to both sides
{
    double lo = 1e9, hi = -1e9;
    for (auto &p : lines[0]) { lo = std::min(lo, p.x); hi = std::max(hi, p.x); }
    const int n = 300;
    Profile f;
    f.step = (hi - lo) / (n + 1);
    f.x0 = lo + f.step;
    f.floor.assign(n, 0); f.roof.assign(n, 0);
    auto spans = [&](double x) {
        std::vector<double> y;
        for (auto &l : lines) for (size_t i = 0; i < l.size(); i++) { const Vec a = l[i], b = l[(i + 1) % l.size()]; if ((a.x > x) != (b.x > x)) y.push_back(a.y + (b.y - a.y) * (x - a.x) / (b.x - a.x)); }
        std::sort(y.begin(), y.end());
        return y;
    };
    const int mid = std::min(n - 1, std::max(0, (int)((cx - f.x0) / f.step)));
    for (int way : {1, -1}) {
        double r = cy, b = cy;
        for (int i = mid; i >= 0 && i < n; i += way) {
            const std::vector<double> y = spans(f.x0 + i * f.step);
            double best = -1e9, br = r, bb = r;
            for (size_t k = 0; k + 1 < y.size(); k += 2) { const double common = std::min(b, y[k + 1]) - std::max(r, y[k]); if (common > best) { best = common; br = y[k]; bb = y[k + 1]; } }
            f.roof[i] = r = br; f.floor[i] = b = bb;
        }
    }
    return f;
}

void CrossCuts::fill(Svg &o, Symbols &signs, const CrossCut &q, double cx, double cy, double u, std::set<std::string> &used)
{
    const double m = metre(q);
    const std::string label = byStation ? q.name : q.name + "-" + q.name + "'";
    std::vector<Line> wall;
    for (auto &l : q.shape) { Line p; for (auto &v : l) p.push_back(Vec(cx + v.x * m, cy - v.y * m)); wall.push_back(flattened(p, true)); }
    const Profile f = profile(wall, cx, cy);
    const double lo = f.x0, hi = f.end(), W = hi - lo;
    double H = 0;
    for (size_t i = 0; i < f.floor.size(); i++) H = std::max(H, f.floor[i] - f.roof[i]);
    std::vector<Box> taken;
    std::string said, guess;
    auto say = [&](const Thing &t, const std::string &what) { said += (said.empty() ? "" : ", ") + what + " (" + t.from + ")"; if (!t.placed) guess += (guess.empty() ? "" : ", ") + what; };
    auto fits = [&](const Box &b) {
        const double e = 0.02 * (b.x1 - b.x0);
        if (b.x0 < lo || b.x1 > hi) return false;
        for (int i = 0; i <= 6; i++) for (int k = 0; k <= 6; k++) if (!insideLines(Vec(b.x0 + e + (b.x1 - b.x0 - 2 * e) * i / 6, b.y0 + e + (b.y1 - b.y0 - 2 * e) * k / 6), wall)) return false;
        return true;
    };
    auto clear = [&](const Box &b) { for (auto &t : taken) if (b.x0 < t.x1 && t.x0 < b.x1 && b.y0 < t.y1 && t.y0 < b.y1) return false; return true; };
    auto X = [&](double metres) { return cx + metres * m; };
    // Those without a place: apart from each other, not all in the middle.
    int next[2] = {0, 0};
    auto slot = [&](bool roof) { static const double at[] = {0.62, 0.3, 0.8, 0.45, 0.18, 0.7, 0.38, 0.55}; return lo + W * (roof ? 1 - at[next[1]++ % 8] : at[next[0]++ % 8]); };
    std::vector<Line> above;   // what the pattern of the ground leaves out
    auto rectangle = [](const Box &b) { return Line{Vec(b.x0, b.y0), Vec(b.x1, b.y0), Vec(b.x1, b.y1), Vec(b.x0, b.y1)}; };
    Svg wet, stones, rest;
    wet.depth = stones.depth = rest.depth = o.depth;

    for (auto &t : q.things) if (t.kind == "water") {
        // It is level. Its surface runs from bank to bank around the lowest place where it is said to be.
        const double least = std::min(1.5 * u, 0.3 * H);
        double a = t.placed ? X(t.x0) : lo, b = t.placed ? X(t.x1) : hi;
        if (b - a < 4 * u && t.placed) { const double c = (a + b) / 2; a = std::max(lo, c - 2.5 * u); b = std::min(hi, c + 2.5 * u); }
        size_t low = f.index(a);
        for (size_t i = low; i <= f.index(b); i++) if (f.floor[i] > f.floor[low] + 1e-6) low = i;
        double y = f.floor[low] - least;
        if (t.level > -1e9) y = std::max(f.roof[low] + 0.1 * H, std::min(y, cy - t.level * m));
        size_t i0 = low, i1 = low;
        while (i0 > 0 && f.floor[i0 - 1] > y && f.roof[i0 - 1] < y && (!t.placed || f.x0 + (i0 - 1) * f.step >= a)) i0--;
        while (i1 + 1 < f.floor.size() && f.floor[i1 + 1] > y && f.roof[i1 + 1] < y && (!t.placed || f.x0 + (i1 + 1) * f.step <= b)) i1++;
        Line p{Vec(f.x0 + i0 * f.step, y), Vec(f.x0 + i1 * f.step, y)};
        for (size_t i = i1 + 1; i-- > i0;) p.push_back(Vec(f.x0 + i * f.step, f.floor[i]));
        std::string d;
        for (size_t i = 0; i < p.size(); i++) d += (i ? "L" : "M") + mm(p[i].x) + " " + mm(p[i].y);
        const std::string colour = style == Usual ? " stroke=\"#3b7ba8\"" : " stroke=\"#1a1a1a\"";
        if (style == Usual) wet.add("<path d=\"" + d + "Z\" fill=\"#cfe3f1\"/>");
        wet.line(p[0].x, y, p[1].x, y, colour + " stroke-width=\"0.25\"");
        if (style != Usual) {   // the waves of a lake, in rows below the surface
            const double z = 0.55 * u;
            std::string w;
            for (int row = 0; row < 40; row++) {
                const double wy = y + (0.75 + 1.5 * row) * u;
                for (double wx = p[0].x + (row % 2 ? 2.2 : 0.6) * u; wx < p[1].x; wx += 3.2 * u) if (insideLines(Vec(wx, wy + 0.3 * z), {p}) && insideLines(Vec(wx + 3.2 * z, wy + 0.3 * z), {p}) && insideLines(Vec(wx + 1.6 * z, wy + 0.4 * z), {p})) w += "M" + mm(wx) + " " + mm(wy) + "q" + mm(0.4 * z) + " " + mm(-0.6 * z) + " " + mm(0.8 * z) + " 0t" + mm(0.8 * z) + " 0t" + mm(0.8 * z) + " 0t" + mm(0.8 * z) + " 0";
            }
            if (!w.empty()) wet.add("<path d=\"" + w + "\"" + INK + "0.18\" stroke-linecap=\"round\"/>");
        }
        Line over = p;                         // no ground above the water
        over[0].y = over[1].y = y - 3 * u;
        above.push_back(over);
        taken.push_back({p[0].x, y, p[1].x, f.floor[low]});
        used.insert("water");
        say(t, t.stream ? "stream" : "water");
        if (!(t.level > -1e9)) said.insert(said.size() - 1, ", depth not known");
    }

    for (auto &t : q.things) if (t.kind == "block") {   // rock from floor to roof
        const double a = std::max(lo, X(t.x0)), b = std::min(hi, X(t.x1)), w = b - a;
        if (w < 0.8 * u) continue;
        Line p;
        for (int i = 0; i <= 8; i++) p.push_back(Vec(a + w * i / 8, f.roof[f.index(a + w * i / 8)]));
        p.push_back(Vec(b - 0.08 * w, (p.back().y + f.floor[f.index(b)]) / 2));
        for (int i = 8; i >= 0; i--) p.push_back(Vec(a + w * i / 8, f.floor[f.index(a + w * i / 8)]));
        p.push_back(Vec(a + 0.08 * w, (p.back().y + p[0].y) / 2));
        std::string d;
        for (size_t i = 0; i < p.size(); i++) d += (i ? "L" : "M") + mm(p[i].x) + " " + mm(p[i].y);
        stones.add("<path d=\"" + d + "Z\" fill=\"#ffffff\" stroke=\"#1a1a1a\" stroke-width=\"0.25\" stroke-linejoin=\"round\"/>");
        above.push_back(p);
        taken.push_back({a, f.top(a, b), b, 1e9});
        used.insert(t.kind);
        say(t, "pillar of rock");
    }

    auto lost = [&](const std::string &what) { left.push_back(what + " in " + label); };
    for (auto &t : q.things) if (t.kind == "boulder") {
        const double wide = t.width > 0 ? t.width : 1.3 * t.height, high = t.height > 0 ? t.height : 0.65 * wide, w0 = std::max(wide * m, 1.2 * u), h0 = high * m;
        double c = t.placed ? X((t.x0 + t.x1) / 2) : slot(false), w = std::min(w0, 0.9 * W), h = 0;
        c = std::min(hi - 0.04 * W - w / 2, std::max(lo + 0.04 * W + w / 2, c));
        double most = -1e9, stand = c, room = w;   // on one floor: not half on a ledge and half on the ground below
        for (size_t i = 0, e; i < f.floor.size(); i = e) {
            for (e = i + 1; e < f.floor.size() && fabs(f.floor[e] - f.floor[e - 1]) < 0.08 * H; e++) {}
            if (e - i < 8) continue;
            const double a = f.x0 + (i + (i ? 3 : 0)) * f.step, b = f.x0 + (e - (e < f.floor.size() ? 4 : 1)) * f.step, wide_ = std::min(w, b - a), at = std::min(b - wide_ / 2, std::max(a + wide_ / 2, c));
            if (wide_ - 0.5 * fabs(at - c) > most) { most = wide_ - 0.5 * fabs(at - c); stand = at; room = wide_; }
        }
        c = stand; w = room;
        for (int tries = 0; tries < 12; tries++) {   // smaller where the passage is
            h = std::min(h0 * w / w0, 0.85 * (f.bottom(c - w / 2, c + w / 2) - f.top(c - w / 2, c + w / 2)));
            if (h > 0.4 * h0 * w / w0) break;
            w *= 0.85;
        }
        if (h < 0.6 * u) { lost("boulder"); continue; }
        static const double rock[][2] = {{-0.47, 0.42}, {-0.33, 0.8}, {-0.08, 1}, {0.22, 0.9}, {0.4, 0.6}, {0.48, 0.25}};
        Line p{Vec(c - w / 2, f.floor[f.index(c - w / 2)])};
        for (auto &k : rock) { const double x = c + k[0] * w, ground = f.floor[f.index(x)], stands = f.bottom(c - 0.4 * w, c + 0.4 * w); p.push_back(Vec(x, std::max(f.roof[f.index(x)] + 0.06 * H, std::min(ground, stands - k[1] * h)))); }
        for (int i = 8; i >= 1; i--) { const double x = c - w / 2 + w * i / 8; p.push_back(Vec(x, f.floor[f.index(x)])); }
        std::string d;
        for (size_t i = 0; i < p.size(); i++) d += (i ? "L" : "M") + mm(p[i].x) + " " + mm(p[i].y);
        Line stone(p.begin(), p.begin() + 7);
        stone.push_back(Vec(c, f.bottom(c - 0.4 * w, c + 0.4 * w)));
        stones.add("<path d=\"" + d + "Z\" fill=\"#ffffff\" stroke=\"#1a1a1a\" stroke-width=\"0.25\" stroke-linejoin=\"round\"/>");
        stones.add("<path d=\"" + boulderMarks(stone, 0.7 * u) + "\"" + INK + "0.15\"/>");
        above.push_back(p);
        taken.push_back({c - w / 2, f.bottom(c - w / 2, c + w / 2) - h, c + w / 2, 1e9});
        used.insert("boulder");
        say(t, "boulder" + std::string(t.width > 0 ? " " + num(t.width, 1) + " m wide" : "") + (t.height > 0 ? " " + num(t.height, 1) + " m high" : ", height not known") + (w < 0.95 * w0 ? ", drawn smaller to fit" : ""));
    }

    for (bool placed : {true, false}) for (auto &t : q.things) {
        if (t.kind != "sign" || t.placed != placed) continue;
        const bool roof = hangs(t.name), column = t.name == "column", wallSign = t.name == "flowstone";
        const double real = t.height * m, usual = std::min(3 * u * (t.big ? 1.35 : 1), 0.55 * H);
        double want = t.placed ? X((t.x0 + t.x1) / 2) : wallSign ? (next[0]++ % 2 ? lo : hi) : slot(roof);
        bool done = false;
        const std::string what = t.name + (t.height > 0 && !column ? " " + num(t.height, 1) + " m high" : "");
        if (column) {
            const double half = std::max(0.75 * u, std::min(t.width / 2 * m, 0.2 * W));
            double best = 1e9, at = 0;
            for (double x = lo + 1.7 * half; x <= hi - 1.7 * half; x += 0.25 * u) {
                const double y0 = f.top(x - 1.6 * half, x + 1.6 * half), y1 = f.bottom(x - 1.6 * half, x + 1.6 * half), score = fabs(x - want) - 0.3 * (y1 - y0);
                if (y1 - y0 > 2 * u && score < best && clear({x - half, y0, x + half, y1})) { best = score; at = x; }
            }
            if (best < 1e8) {
                auto edge = [&](int s) { const double x = at + s * half * 1.6, y0 = f.roof[f.index(x)], y1 = f.floor[f.index(x)], in = at + s * half * 0.75, bend = std::min(1.5 * u, 0.25 * (y1 - y0)); return "M" + mm(x) + " " + mm(y0) + "Q" + mm(in) + " " + mm(y0 + 0.3 * bend) + " " + mm(in) + " " + mm(y0 + bend) + "V" + mm(y1 - bend) + "Q" + mm(in) + " " + mm(y1 - 0.3 * bend) + " " + mm(x) + " " + mm(y1); };
                rest.add("<path d=\"" + edge(-1) + edge(1) + "\"" + INK + "0.25\" stroke-linecap=\"round\"/>");
                const Box b{at - 1.6 * half, f.top(at - half, at + half), at + 1.6 * half, f.bottom(at - half, at + half)};
                const double z = 1.5 * half;
                signs.place(rest, t.name, at, (b.y0 + b.y1) / 2, z, 0);   // so that the legend explains it
                taken.push_back(b);
                above.push_back(rectangle(b));
                done = true;
            }
        }
        else for (double part : {1.0, 0.8, 0.65, 0.5, 0.4}) {
            const double z = std::max(1.3 * u, (real > 0 ? std::max(std::min(real, 0.9 * H), 1.3 * u) : usual) * part), half = 0.5 * z, foot_ = t.name == "stalagmite" || t.name == "stalactite" ? 0.36 * z : half;
            double best = 1e9;
            Box at{};
            if (wallSign) for (double up = 0.35; up < 0.8; up += 0.1) for (int s : {-1, 1}) {   // against the wall, as low as it fits
                if (t.placed || part > 0.7 ? (want > (lo + hi) / 2) != (s > 0) : false) continue;
                const double y = f.floor[f.index((lo + hi) / 2)] - up * H;
                double x = s > 0 ? hi : lo;
                for (int k = 0; k < 200 && !fits({x - half, y - half, x + half, y + half}); k++) x -= s * W / 200;
                const Box b{x - half, y - half, x + half, y + half};
                const double score = 0.3 * fabs(up - 0.45) * H + fabs(x - want) * 0.2;
                if (score < best && fits(b) && clear(b)) { best = score; at = b; }
            }
            else for (double x = lo + half; x <= hi - half; x += 0.2 * u) {
                const double foot = roof ? f.top(x - foot_, x + foot_) : f.bottom(x - foot_, x + foot_), slope = fabs(foot - (roof ? f.roof : f.floor)[f.index(x)]);
                const Box b = roof ? Box{x - half, foot, x + half, foot + z} : Box{x - half, foot - z, x + half, foot};
                const double score = fabs(x - want) + 2.5 * slope;
                if (score >= best || (t.placed && fabs(x - want) > 0.3 * W + z)) continue;
                if (b.y0 < f.top(x - foot_, x + foot_) - 1e-6 || b.y1 > f.bottom(x - foot_, x + foot_) + 1e-6 || !clear(b)) continue;
                best = score; at = b;
            }
            if (best > 1e8) continue;
            signs.place(rest, t.name, (at.x0 + at.x1) / 2, (at.y0 + at.y1) / 2, z, 0);
            taken.push_back(at);
            above.push_back(rectangle(at));
            done = true;
            if (real > 0 && z < 0.95 * real) { say(t, what + ", drawn smaller to fit"); used.insert("symbol " + t.name); at.x0 = NAN; }
            if (at.x0 == at.x0) { say(t, what); used.insert("symbol " + t.name); }
            break;
        }
        if (!done) lost(t.name);
        else if (column) { say(t, what); used.insert("symbol " + t.name); }
    }

    // The ground last, around all that stands on it. Kinds without a place share the floor.
    int parts = 0, part = 0;
    for (auto &t : q.things) parts += t.kind == "ground" && !t.placed;
    std::vector<Line> areas;
    for (size_t n = q.things.size(); n--;) {   // what the sketch draws later lies on top
        const Thing &t = q.things[n];
        if (t.kind != "ground") continue;
        double a = t.placed ? X(t.x0) : lo + W * part / parts, b = t.placed ? X(t.x1) : lo + W * (part + 1) / parts;
        if (!t.placed) part++;
        if (b - a < 6 * u) { const double c = (a + b) / 2; a = c - 3 * u; b = c + 3 * u; }
        a = std::max(lo, a); b = std::min(hi, b);
        const double deep = std::min(3 * u, 0.3 * H), unit = deep / 3 * (t.name == "blocks" ? 0.42 : 0.55);
        Line band;
        for (int i = 0; i <= 40; i++) { const double x = a + (b - a) * i / 40, y = f.floor[f.index(x)]; band.push_back(Vec(x, std::max(y - deep, f.roof[f.index(x)]))); }
        for (int i = 40; i >= 0; i--) band.push_back(Vec(a + (b - a) * i / 40, f.floor[f.index(a + (b - a) * i / 40)]));
        std::vector<Line> except = above;
        except.insert(except.end(), areas.begin(), areas.end());
        const size_t before = o.s.size();
        drawGround(o, t.name, {{band}, wall}, unit, except);
        areas.push_back(band);
        if (o.s.size() == before) { lost(t.name); continue; }
        used.insert("ground " + t.name);
        say(t, t.name);
    }
    o.s += wet.s + stones.s + rest.s;
    if (!said.empty()) content.push_back(label + ": " + said);
    if (!guess.empty()) assumed.push_back(label + ": " + guess);
}
