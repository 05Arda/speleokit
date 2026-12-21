#include <algorithm>
#include <math.h>
#include <set>
#include <thread>
#include <atomic>
#include "shape.h"

double dot(const Vec &a, const Vec &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec cross(const Vec &a, const Vec &b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
double norm(const Vec &a) { return sqrt(dot(a, a)); }

static const double SMALL = 0.1;      // m: the least half-width of a passage, where a station is on the wall
static const double USUAL = 0.5;      // m: where no station has a measurement
static const double BLEND = 0.15;     // m: rounding where passages meet
static bool known(double d) { return d > -9000 && d < 9000; }

// ---- scene ----

double mainAzimuth(const Result &r, int component)
{
    double n = 0, me = 0, mn = 0, ee = 0, nn = 0, en = 0;
    for (auto &s : r.stations) if (s.component == component) { n++; me += s.e; mn += s.n; }
    if (!n) return 90;
    me /= n; mn /= n;
    for (auto &s : r.stations) if (s.component == component) { double e = s.e - me, f = s.n - mn; ee += e * e; nn += f * f; en += e * f; }
    double a = 0.5 * atan2(2 * en, ee - nn);   // from east, counterclockwise
    double az = fmod(90 - a * 180 / M_PI + 720, 180);
    return az < 1 ? az + 180 : az;             // left to right on the page
}

long highestStation(const Result &r, int component)
{
    const Station *best = nullptr;
    for (auto &s : r.stations) if (s.component == component && (!best || s.u > best->u)) best = &s;
    return best ? best->id : 0;
}

Scene makeScene(const Result &r, int component, double azimuth, long unrolled)
{
    Scene sc;
    const double th = azimuth * M_PI / 180, ux = sin(th), uy = cos(th);   // unit vector of +x in east, north
    std::map<long, Vec> world;
    for (auto &s : r.stations) if (s.component == component) world[s.id] = Vec(s.e * ux + s.n * uy, -s.e * uy + s.n * ux, s.u);
    struct Edge { long a, b; };
    std::vector<Edge> edges;
    std::map<long, std::vector<long>> next;
    for (auto &s : r.shots) {
        if (s.fixed || !s.from || !s.to || !world.count(s.from) || !world.count(s.to) || s.from == s.to) continue;
        edges.push_back({s.from, s.to});
        next[s.from].push_back(s.to);
        next[s.to].push_back(s.from);
    }
    auto flat = [](const Vec &a, const Vec &b) { return hypot(a.x - b.x, a.y - b.y); };
    if (unrolled) {   // shortest way from the start, measured horizontally
        std::map<long, double> dist;
        std::set<std::pair<double, long>> queue{{0, unrolled}};
        dist[unrolled] = 0;
        while (!queue.empty()) {
            auto top = *queue.begin();
            queue.erase(queue.begin());
            for (long n : next[top.second]) {
                double d = top.first + flat(world[top.second], world[n]);
                auto it = dist.find(n);
                if (it != dist.end() && it->second <= d) continue;
                if (it != dist.end()) queue.erase({it->second, n});
                dist[n] = d;
                queue.insert({d, n});
            }
        }
        for (auto &kv : world) if (dist.count(kv.first)) sc.at[kv.first] = Vec(dist[kv.first], 0, kv.second.z);
    }
    else sc.at = world;

    // Measured dimensions. A station can have several; a shot uses the one that faces most nearly along it.
    struct Size { double d[4]; Vec facing; };
    std::map<long, std::vector<Size>> sizes;
    for (auto &l : r.lruds) {
        if (!world.count(l.station)) continue;
        double az = known(l.azimuth) ? l.azimuth * M_PI / 180 : 0;
        Vec f(sin(az) * ux + cos(az) * uy, -sin(az) * uy + cos(az) * ux);
        if (l.splay) {
            Vec end = world[l.station] + f * l.dim[1] + Vec(0, 0, l.dim[2] - l.dim[3]);
            Splay s{l.station, world[l.station], end};
            sc.splays.push_back(s);
            sc.measured = true;
            continue;
        }
        Size s;
        bool any = false;
        for (int i = 0; i < 4; i++) { s.d[i] = l.dim[i]; any |= known(l.dim[i]); }
        s.facing = known(l.azimuth) ? f : Vec();
        if (!any) continue;
        sizes[l.station].push_back(s);
        sc.measured = true;
        Cut c;
        c.station = l.station;
        Vec p = sc.at.count(l.station) ? sc.at[l.station] : world[l.station], right(f.y, -f.x);
        for (int i = 0; i < 4; i++) c.has[i] = (c.known[i] = known(l.dim[i])) && l.dim[i] > 0;
        c.left = p - right * (c.has[0] ? l.dim[0] : 0);
        c.right = p + right * (c.has[1] ? l.dim[1] : 0);
        c.up = p + Vec(0, 0, c.has[2] ? l.dim[2] : 0);
        c.down = p - Vec(0, 0, c.has[3] ? l.dim[3] : 0);
        sc.cuts.push_back(c);
    }

    // Dimensions nobody measured come from the nearest station that has them.
    std::map<long, std::vector<Size>> full = sizes;
    std::set<long> guessed;
    for (auto &kv : sc.at) if (next.count(kv.first) && !full.count(kv.first)) full[kv.first] = {Size{{-9999, -9999, -9999, -9999}, Vec()}};
    for (int i = 0; i < 4; i++) {
        std::map<long, double> have;
        std::vector<long> front;
        for (auto &kv : sizes) {
            double sum = 0; int n = 0;
            for (auto &s : kv.second) if (known(s.d[i])) { sum += s.d[i]; n++; }
            if (n) { have[kv.first] = sum / n; front.push_back(kv.first); }
        }
        while (!front.empty()) {
            std::vector<long> then;
            for (long a : front) for (long b : next[a]) if (!have.count(b)) { have[b] = have[a]; then.push_back(b); }
            front = then;
        }
        for (auto &kv : full) for (auto &s : kv.second) if (!known(s.d[i])) { s.d[i] = have.count(kv.first) ? have[kv.first] : USUAL; guessed.insert(kv.first); }
    }
    sc.assumed.assign(guessed.begin(), guessed.end());

    for (auto &e : edges) {
        if (!sc.at.count(e.a) || !sc.at.count(e.b)) continue;
        Tube t;
        t.a = sc.at[e.a]; t.b = sc.at[e.b];
        const Vec wa = world[e.a], wb = world[e.b];
        if (unrolled) {   // a shot that closes a loop keeps its length instead of crossing the drawing
            double h = flat(wa, wb);
            if (fabs(fabs(t.b.x - t.a.x) - h) > 1e-6) { if (t.a.x <= t.b.x) t.b.x = t.a.x + h; else t.a.x = t.b.x + h; }
        }
        sc.legs.push_back({e.a, e.b, t.a, t.b});
        Vec along = wb - wa;
        along.z = 0;
        double h = norm(along);
        auto pick = [&](long id, double *d) {
            const Size *best = nullptr;
            double score = -1, c = 0;
            for (auto &s : full[id]) { double k = h > 0.01 ? dot(s.facing, along) / h : 0; if (fabs(k) > score) { score = fabs(k); best = &s; c = k; } }
            for (int i = 0; i < 4; i++) d[i] = best->d[i];
            if (c < 0) std::swap(d[0], d[1]);   // measured looking the other way
            return best->facing;
        };
        Vec fa = pick(e.a, t.da), fb = pick(e.b, t.db);
        Vec dir = t.b - t.a;
        dir.z = 0;
        if (norm(dir) < 0.01) dir = unrolled ? Vec(1, 0) : norm(fa) > 0.5 ? fa : norm(fb) > 0.5 ? fb : Vec(1, 0);
        dir = dir * (1 / norm(dir));
        t.right = Vec(dir.y, -dir.x);
        // Shots that meet share the measured section at their station, so that walls run on around bends.
        auto side = [&](const Vec &f) {
            Vec s(f.y, -f.x);
            double k = dot(s, t.right);
            return unrolled || fabs(k) < 0.4 ? t.right : s * (k < 0 ? -1 : 1);
        };
        t.ra = side(fa); t.rb = side(fb);
        sc.tubes.push_back(t);
    }
    for (auto &s : sc.splays) {
        Vec from = s.a;
        if (!sc.at.count(s.station)) continue;
        if (unrolled) { s.a = sc.at[s.station]; s.b = s.a + Vec(flat(from, s.b), 0, s.b.z - from.z); }
        Tube t;
        t.a = s.a; t.b = s.b;
        t.round = true;
        double w = USUAL;
        if (full.count(s.station)) { auto &d = full[s.station][0].d; w = std::max(d[0] + d[1], 2 * SMALL) / 2; }
        t.da[0] = std::min(w, USUAL);
        t.db[0] = SMALL;
        sc.tubes.push_back(t);
    }
    if (unrolled) for (auto &c : sc.cuts) { Vec p = sc.at[c.station]; c.left = c.right = p; c.has[0] = c.has[1] = false; }
    return sc;
}

// ---- field ----

double smoothStep(double a, double b, double x) { x = std::min(1.0, std::max(0.0, (x - a) / (b - a))); return x * x * (3 - 2 * x); }

// About the distance to an ellipsoid with these half axes. slant: cosine of the slope along which z is measured upright.
static double ellipsoid(double x, double rx, double z, double rz, double c, double rc, double slant)
{
    const double a = x / rx, b = z / rz, e = c / rc, k0 = sqrt(a * a + b * b + e * e);
    const double k1 = sqrt(pow(a / rx, 2) + pow(b / (rz * slant), 2) + pow(e / rc, 2));
    return k1 > 1e-9 ? k0 * (k0 - 1) / k1 : -std::min(rx, std::min(rz, rc));
}

double Tube::size() const
{
    if (room) return std::min(room->most, room->up + room->down);
    return round ? (da[0] + db[0]) / 2 : (da[0] + da[1] + da[2] + da[3] + db[0] + db[1] + db[2] + db[3]) / 8;
}

// The same with a flat floor and a low vault: exponents above 2 fill the corners of the section.
static double vault(double x, double rx, double z, double rz, double c, double rc, double slant)
{
    const double p = z < 0 ? 3.5 : 2.3, a = x / rx, e = c / rc, b = fabs(z) / rz, m = a * a + e * e;
    const double mp = m > 1e-12 ? pow(m, p / 2) : 0, bp = b > 1e-6 ? pow(b, p) : 0, sum = mp + bp, k = pow(sum, 1 / p);
    if (k < 1e-6) return -std::min(rx, std::min(rz, rc));
    const double g = m > 1e-12 ? mp / m : 0, h = k / sum, x1 = g * a / rx, x2 = g * e / rc, x3 = b > 1e-6 ? bp / b / (rz * slant) : 0;
    const double slope = h * sqrt(x1 * x1 + x2 * x2 + x3 * x3);
    return slope > 1e-9 ? (k - 1) / slope : -std::min(rx, std::min(rz, rc));
}

static double tubeValue(const Tube &t, const Vec &q)
{
    if (t.room) {
        const Vec o = q - t.a;
        return vault(hypot(o.x, o.y), t.room->radius(atan2(o.y, o.x)), o.z, o.z < 0 ? t.room->down : t.room->up, 0, 1, 1);
    }
    Vec d = t.b - t.a, w = q - t.a;
    double len = norm(d), s = len > 1e-6 ? dot(w, d) / (len * len) : 0, u = std::min(1.0, std::max(0.0, s));
    w = q - (t.a + d * u);
    if (t.round) return norm(w) - (t.da[0] + (t.db[0] - t.da[0]) * u);
    double dim[4], side = 0;
    for (int i = 0; i < 4; i++) dim[i] = t.da[i] + (t.db[i] - t.da[i]) * u;
    side = (dim[0] + dim[1]) / 2;
    Vec dir = len > 1e-6 ? d * (1 / len) : Vec(-t.right.y, t.right.x);
    double cosine = hypot(dir.x, dir.y);
    double v = 1 - smoothStep(0.05, 0.26, cosine);     // from 75 degrees on, up and down say little about the width
    Vec n = cross(t.right, dir);                       // across the shot, in its vertical plane
    if (n.z < 0) n = n * -1;
    double rl = std::max(dim[0], SMALL), rr = std::max(dim[1], SMALL), flat = 0, steep = 0;
    if (v < 1) {   // up to 75 degrees: upright sections along the shot, so that floor and roof join the measured points
        // The place along the shot whose section holds q: a root of forward(f) * (q - point(f)) = 0.
        Vec f0(-t.ra.y, t.ra.x), df = Vec(-t.rb.y, t.rb.x) - f0, at(q.x - t.a.x, q.y - t.a.y), go(d.x, d.y);
        const double g0 = dot(f0, at), g1 = dot(f0 + df, at - go), bent = -dot(df, go), slope = dot(df, at) - dot(f0, go);
        double f = 0, c = g0;
        if (g0 > 0 && g1 >= 0) { f = 1; c = g1; }
        else if (g0 > 0) {
            c = 0;
            if (fabs(bent) < 1e-9) f = -g0 / slope;
            else {
                double root = sqrt(std::max(0.0, slope * slope - 4 * bent * g0)), f1 = (-slope - root) / (2 * bent), f2 = (-slope + root) / (2 * bent);
                f = f1 >= 0 && f1 <= 1 ? f1 : f2;
            }
            f = std::min(1.0, std::max(0.0, f));
        }
        Vec o = q - (t.a + d * f), side_ = t.ra + (t.rb - t.ra) * f;
        side_ = side_ * (1 / norm(side_));
        double e[4];
        for (int i = 0; i < 4; i++) e[i] = std::max(t.da[i] + (t.db[i] - t.da[i]) * f, SMALL);
        double cap = std::max(c < 0 ? t.endA : t.endB, std::min(0.5, std::max(SMALL, (e[0] + e[1]) / 4))), x = dot(o, side_);
        flat = (t.group < 0 ? ellipsoid : vault)(x, x < 0 ? e[0] : e[1], o.z, o.z < 0 ? e[3] : e[2], c, cap, cosine);
    }
    if (v > 0) {   // a shaft: round, as wide as left and right
        double x = dot(w, t.right), y = dot(w, n), c = s < 0 || s > 1 ? dot(w, dir) : 0, r = std::max(side, SMALL);
        double up = std::max(dim[2], SMALL), down = std::max(dim[3], SMALL);
        double beyond = c * dir.z > 0 ? std::min(up, r) : std::min(down, r);
        steep = ellipsoid(x, x < 0 ? rl : rr, y, r, c, std::max(beyond, SMALL), 1);
    }
    return flat * (1 - v) + steep * v;
}

double outlineCell(const std::vector<Tube> &tubes, double size)
{
    const double usual = std::min(1.0, std::max(0.05, size / 250));
    std::vector<double> half;
    for (auto &t : tubes) if (!t.round && !t.room) half.push_back(t.size());
    if (half.empty()) return usual;
    std::nth_element(half.begin(), half.begin() + half.size() / 10, half.end());
    const double narrow = half[half.size() / 10];
    return narrow < 1.5 * usual ? std::max(std::min(usual, 0.1), std::min(usual, narrow / 2)) : usual;   // else narrow passages would tear
}

Vec fieldOrigin(const std::vector<Tube> &tubes)
{
    for (auto &t : tubes) if (std::max(fabs(t.a.x), std::max(fabs(t.a.y), fabs(t.a.z))) > 5000) return Vec(round(t.a.x), round(t.a.y), round(t.a.z));
    return Vec();
}
std::vector<Tube> shifted(std::vector<Tube> tubes, const Vec &by) { for (auto &t : tubes) { t.a = t.a + by; t.b = t.b + by; } return tubes; }

static uint64_t key(int i, int j, int k) { return ((uint64_t)(uint32_t)(i + (1 << 20)) << 42) | ((uint64_t)(uint32_t)(j + (1 << 20)) << 21) | (uint32_t)(k + (1 << 20)); }
static void unkey(uint64_t v, int &i, int &j, int &k)
{
    const int m = (1 << 21) - 1, o = 1 << 20;
    i = (int)((v >> 42) & m) - o; j = (int)((v >> 21) & m) - o; k = (int)(v & m) - o;
}
static const float OUTSIDE = 1000;

Field::Block *Field::touch(int bi, int bj, int bk)
{
    auto p = blocks.emplace(key(bi, bj, bk), Block());
    if (p.second) std::fill(p.first->second.v, p.first->second.v + 512, OUTSIDE);
    return &p.first->second;
}

float Field::at(int i, int j, int k) const
{
    auto it = blocks.find(key(i >> 3, j >> 3, k >> 3));
    return it == blocks.end() ? OUTSIDE : it->second.v[(i & 7) | (j & 7) << 3 | (k & 7) << 6];
}
double Field::exact(const Vec &p) const
{
    const double x = p.x / cell, y = p.y / cell, z = p.z / cell;
    const int i = (int)floor(x), j = (int)floor(y), k = (int)floor(z);
    double sum = 0;
    for (int n = 0; n < 8; n++) {
        const int a = n & 1, b = n >> 1 & 1, c = n >> 2;
        const double v = std::min(4 * cell, std::max(-4 * cell, (double)at(i + a, j + b, k + c)));
        sum += v * fabs(1 - a - (x - i)) * fabs(1 - b - (y - j)) * fabs(1 - c - (z - k));
    }
    return sum;
}
float Field::value(const Vec &p) const { return at((int)lround(p.x / cell), (int)lround(p.y / cell), (int)lround(p.z / cell)); }

void Field::cover(const std::function<double(const Vec &)> &f, const Vec &lo, const Vec &hi, int op)
{
    auto lower = [&](double v) { return (int)floor(v / cell) >> 3; };
    for (int bi = lower(lo.x); bi <= lower(hi.x); bi++) for (int bj = lower(lo.y); bj <= lower(hi.y); bj++) for (int bk = lower(lo.z); bk <= lower(hi.z); bk++) {
        Block *b = op ? nullptr : touch(bi, bj, bk);
        if (op) { auto it = blocks.find(key(bi, bj, bk)); if (it == blocks.end()) continue; b = &it->second; }
        for (int n = 0; n < 512; n++) {
            double g = f(point(bi * 8 + (n & 7), bj * 8 + (n >> 3 & 7), bk * 8 + (n >> 6)));
            b->v[n] = op ? std::max((double)b->v[n], -g) : std::min((double)b->v[n], g);
        }
    }
}
void Field::add(const std::function<double(const Vec &)> &f, const Vec &lo, const Vec &hi) { Vec m(2 * cell, 2 * cell, 2 * cell); cover(f, lo - m, hi + m, 0); }
void Field::remove(const std::function<double(const Vec &)> &f, const Vec &lo, const Vec &hi) { Vec m(2 * cell, 2 * cell, 2 * cell); cover(f, lo - m, hi + m, 1); }

bool Field::build(const std::vector<Tube> &tubes, double wanted, const Look *look)
{
    if (tubes.empty()) return false;
    const size_t most = 60000;   // blocks: 120 MB
    for (cell = wanted;; cell *= 1.3) {
        blocks.clear();
        std::unordered_map<uint64_t, std::vector<int>> nearby;
        const double size = cell * 8, reach = size * 0.8661 + 2 * cell;
        for (size_t n = 0; n < tubes.size() && nearby.size() <= most; n++) {
            const Tube &t = tubes[n];
            double rad = 0;
            if (t.room) rad = hypot(t.room->most, std::max(t.room->up, t.room->down));
            else for (int i = 0; i < (t.round ? 1 : 4); i++) rad = std::max(rad, std::max(t.da[i], t.db[i]));
            if (look) rad += 0.5;
            rad += BLEND + reach;
            Vec d = t.b - t.a;
            double dd = dot(d, d);
            auto index = [&](double v) { return (int)floor(v / size); };
            for (int i = index(std::min(t.a.x, t.b.x) - rad); i <= index(std::max(t.a.x, t.b.x) + rad); i++)
            for (int j = index(std::min(t.a.y, t.b.y) - rad); j <= index(std::max(t.a.y, t.b.y) + rad); j++)
            for (int k = index(std::min(t.a.z, t.b.z) - rad); k <= index(std::max(t.a.z, t.b.z) + rad); k++) {
                Vec m((i + 0.5) * size, (j + 0.5) * size, (k + 0.5) * size);
                double s = dd > 0 ? std::min(1.0, std::max(0.0, dot(m - t.a, d) / dd)) : 0;
                if (norm(m - (t.a + d * s)) < rad) nearby[key(i, j, k)].push_back((int)n);
            }
        }
        if (nearby.size() > most) continue;
        // Blocks do not depend on each other: share them out among the processors.
        typedef std::pair<const uint64_t, std::vector<int>> Work;
        std::vector<const Work *> work;
        for (auto &kv : nearby) work.push_back(&kv);
        const size_t hands = std::min<size_t>(16, std::max(1u, std::thread::hardware_concurrency()));
        std::vector<std::vector<std::pair<uint64_t, Block>>> done(hands);
        std::atomic<size_t> next(0);
        auto run = [&](size_t hand) { for (size_t one; (one = next++) < work.size();) {
            const Work &kv = *work[one];
            int bi, bj, bk;
            unkey(kv.first, bi, bj, bk);
            Block b;
            bool useful = false;
            std::vector<Vec> keep;
            if (look) {
                const Vec m((bi + 0.5) * size, (bj + 0.5) * size, (bk + 0.5) * size);
                for (auto &p : look->keep) if (norm(p - m) < reach + 1.5) keep.push_back(p);
            }
            for (int n = 0; n < 512; n++) {
                Vec q = point(bi * 8 + (n & 7), bj * 8 + (n >> 3 & 7), bk * 8 + (n >> 6));
                double v = OUTSIDE;
                if (look) {   // pieces of a shot meet without rounding
                    double weights = 0, sizes = 0, grounds = 0, g = OUTSIDE;
                    for (size_t m = 0; m < kv.second.size(); m++) {
                        const Tube &t = tubes[kv.second[m]];
                        const double one = tubeValue(t, q), close = std::max(0.02, one + 1.2), w = 1 / (close * close * close * close);
                        weights += w; sizes += w * t.size();
                        const Vec d = t.b - t.a;
                        const double u = dot(d, d) > 0 ? std::min(1.0, std::max(0.0, dot(q - t.a, d) / dot(d, d))) : 0;
                        const double depth = t.room ? t.room->down : t.round ? 1e9 : t.da[3] + (t.db[3] - t.da[3]) * u;
                        if (!t.room && fabs(d.z) > 2 * hypot(d.x, d.y)) {} else grounds += w * smoothStep(0.4, 0.9, (t.a.z + d.z * u - q.z) / std::max(depth, SMALL));
                        g = std::min(g, one);
                        if (t.group >= 0 && m + 1 < kv.second.size() && tubes[kv.second[m + 1]].group == t.group) continue;
                        const double h = std::max(BLEND - fabs(v - g), 0.0) / BLEND;
                        v = std::min(v, g) - h * h * BLEND / 4;
                        g = OUTSIDE;
                    }
                    const double s = sizes / weights;
                    if (fabs(v) < 2.5 * look->height(s) + 2 * cell) {
                        double quiet = 1;
                        const double r = std::min(1.5, std::max(0.3, 0.3 * s));
                        for (auto &p : keep) quiet = std::min(quiet, smoothStep(0.1 * r, r, norm(p - q)));
                        if (quiet > 0) v += quiet * look->uneven(q, s, grounds / weights);
                    }
                    b.v[n] = (float)v;
                    useful |= v < 2 * cell;
                    continue;
                }
                for (int i : kv.second) {
                    double g = tubeValue(tubes[i], q), h = std::max(BLEND - fabs(v - g), 0.0) / BLEND;
                    v = std::min(v, g) - h * h * BLEND / 4;
                }
                b.v[n] = (float)v;
                useful |= v < 2 * cell;
            }
            if (useful) done[hand].push_back({kv.first, b});
        } };
        std::vector<std::thread> threads;
        for (size_t h = 1; h < hands; h++) threads.emplace_back(run, h);
        run(0);
        for (auto &t : threads) t.join();
        std::vector<const std::pair<uint64_t, Block> *> order;   // the same order every time, so that the same input gives the same file
        for (auto &d : done) for (auto &b : d) order.push_back(&b);
        std::sort(order.begin(), order.end(), [](const std::pair<uint64_t, Block> *a, const std::pair<uint64_t, Block> *b) { return a->first < b->first; });
        blocks.reserve(order.size());
        for (auto *b : order) blocks[b->first] = b->second;
        return true;
    }
}

// Naive surface nets: a vertex in every cell the surface crosses, a quad around every grid edge it crosses.
void Field::mesh(std::vector<Vec> &points, std::vector<uint32_t> &tri) const
{
    std::unordered_map<uint64_t, uint32_t> vertex;
    auto corner = [&](int i, int j, int k) -> uint32_t {
        auto it = vertex.find(key(i, j, k));
        if (it != vertex.end()) return it->second;
        float v[8];
        for (int n = 0; n < 8; n++) v[n] = at(i + (n & 1), j + (n >> 1 & 1), k + (n >> 2));
        Vec sum;
        int count = 0;
        for (int a = 0; a < 8; a++) for (int bit = 1; bit < 8; bit <<= 1) {
            int b = a | bit;
            if (a == b || (v[a] < 0) == (v[b] < 0)) continue;
            double t = v[a] / (v[a] - v[b]);
            Vec pa(a & 1, a >> 1 & 1, a >> 2), pb(b & 1, b >> 1 & 1, b >> 2);
            sum = sum + pa + (pb - pa) * t;
            count++;
        }
        uint32_t id = (uint32_t)points.size();
        sum = sum * (1.0 / count);
        points.push_back(point(i + sum.x, j + sum.y, k + sum.z));
        vertex[key(i, j, k)] = id;
        return id;
    };
    for (auto &kv : blocks) {
        int bi, bj, bk;
        unkey(kv.first, bi, bj, bk);
        for (int n = 0; n < 512; n++) {
            int i = bi * 8 + (n & 7), j = bj * 8 + (n >> 3 & 7), k = bk * 8 + (n >> 6);
            bool in = kv.second.v[n] < 0;
            for (int axis = 0; axis < 3; axis++) {
                for (int side = in ? -1 : 2; side < 2; side += 2) {   // from the inner end, so that each edge is met once
                    int o[3] = {i, j, k};
                    o[axis] += side;
                    if (at(o[0], o[1], o[2]) < 0) continue;
                    int c[3] = {i, j, k};
                    if (side < 0) c[axis]--;
                    int u = (axis + 1) % 3, w = (axis + 2) % 3;
                    uint32_t q[4];
                    const int du[4] = {-1, 0, 0, -1}, dw[4] = {-1, -1, 0, 0};
                    for (int m = 0; m < 4; m++) { int e[3] = {c[0], c[1], c[2]}; e[u] += du[m]; e[w] += dw[m]; q[m] = corner(e[0], e[1], e[2]); }
                    if (side < 0) std::swap(q[1], q[3]);
                    for (int m : {0, 1, 2, 0, 2, 3}) tri.push_back(q[m]);
                }
            }
        }
    }
}

static void simplify(const std::vector<Vec> &p, size_t a, size_t b, double tol, std::vector<char> &keep)   // Douglas-Peucker
{
    std::vector<std::pair<size_t, size_t>> todo{{a, b}};
    while (!todo.empty()) {
        a = todo.back().first; b = todo.back().second;
        todo.pop_back();
        double worst = tol;
        size_t at = 0;
        Vec d = p[b] - p[a];
        double dd = dot(d, d);
        for (size_t i = a + 1; i < b; i++) {
            double s = dd > 0 ? std::min(1.0, std::max(0.0, dot(p[i] - p[a], d) / dd)) : 0, e = norm(p[i] - (p[a] + d * s));
            if (e > worst) { worst = e; at = i; }
        }
        if (!at) continue;
        keep[at] = 1;
        todo.push_back({a, at});
        todo.push_back({at, b});
    }
}

std::vector<std::vector<Vec>> Field::outline(int axis, double tol) const
{
    std::unordered_map<uint64_t, float> shadow;
    for (auto &kv : blocks) {
        int bi, bj, bk;
        unkey(kv.first, bi, bj, bk);
        for (int n = 0; n < 512; n++) {
            int i = bi * 8 + (n & 7), j = bj * 8 + (n >> 3 & 7), k = bk * 8 + (n >> 6);
            auto p = shadow.emplace(key(i, axis == 2 ? j : k, 0), kv.second.v[n]);
            if (!p.second) p.first->second = std::min(p.first->second, kv.second.v[n]);
        }
    }
    auto val = [&](int i, int j) { auto it = shadow.find(key(i, j, 0)); return it == shadow.end() ? OUTSIDE : it->second; };
    // Walk along the grid edges that the outline crosses, inside on the left. An edge is named by its lower point and axis.
    std::unordered_map<uint64_t, uint64_t> link;
    auto edge = [&](int i, int j, int dir) { return key(i, j, dir); };
    for (auto &kv : shadow) {
        int i, j, z;
        unkey(kv.first, i, j, z);
        for (int di = -1; di <= 0; di++) for (int dj = -1; dj <= 0; dj++) {   // every cell that touches this point
            int ci = i + di, cj = j + dj;
            bool v[4] = {val(ci, cj) < 0, val(ci + 1, cj) < 0, val(ci + 1, cj + 1) < 0, val(ci, cj + 1) < 0};
            uint64_t e[4] = {edge(ci, cj, 0), edge(ci + 1, cj, 1), edge(ci, cj + 1, 0), edge(ci, cj, 1)};   // bottom right top left
            for (int a = 0; a < 4; a++) {
                if (!(v[a] && !v[(a + 1) & 3])) continue;   // the outline enters the cell here, walking counterclockwise
                int b = a;
                do b = (b + 3) & 3; while (!(!v[b] && v[(b + 1) & 3]));
                link[e[a]] = e[b];
            }
        }
    }
    std::vector<std::vector<Vec>> out;
    while (!link.empty()) {
        std::vector<Vec> line;
        uint64_t start = link.begin()->first, at = start;
        do {
            auto it = link.find(at);
            if (it == link.end()) break;
            int i, j, dir;
            unkey(at, i, j, dir);
            float a = val(i, j), b = val(i + !dir, j + dir);
            double t = a / (a - b);
            line.push_back(Vec((i + (dir ? 0 : t)) * cell, (j + (dir ? t : 0)) * cell));
            at = it->second;
            link.erase(it);
        } while (at != start);
        double area = 0;
        for (size_t i = 0; i < line.size(); i++) { auto &p = line[i], &q = line[(i + 1) % line.size()]; area += (p.x * q.y - q.x * p.y) / 2; }
        if (line.size() < 8 || fabs(area) < 16 * cell * cell) continue;
        for (int pass = 0; pass < 2; pass++) {   // the grid shows in the raw line
            std::vector<Vec> s = line;
            for (size_t i = 0, n = line.size(); i < n; i++) s[i] = line[(i + n - 1) % n] * 0.25 + line[i] * 0.5 + line[(i + 1) % n] * 0.25;
            line = s;
        }
        size_t distant = 0;
        for (size_t i = 0; i < line.size(); i++) if (norm(line[i] - line[0]) > norm(line[distant] - line[0])) distant = i;
        line.push_back(line[0]);
        std::vector<char> keep(line.size());
        keep[0] = keep[distant] = 1;
        simplify(line, 0, distant, tol, keep);
        simplify(line, distant, line.size() - 1, tol, keep);
        std::vector<Vec> slim;
        for (size_t i = 0; i + 1 < line.size(); i++) if (keep[i]) slim.push_back(line[i]);
        if (slim.size() > 2) out.push_back(slim);
    }
    return out;
}
