#include <algorithm>
#include <math.h>
#include "natural.h"

// ---- noise ----

static uint32_t mix(uint32_t h) { h ^= h >> 16; h *= 0x7feb352dU; h ^= h >> 15; h *= 0x846ca68bU; return h ^ h >> 16; }
static double corner(int i, int j, int k, unsigned seed, double x, double y, double z)
{
    const uint32_t h = mix(mix(mix((uint32_t)i + seed * 2654435761U) + (uint32_t)j) + (uint32_t)k);
    static const signed char g[12][3] = {{1,1,0},{-1,1,0},{1,-1,0},{-1,-1,0},{1,0,1},{-1,0,1},{1,0,-1},{-1,0,-1},{0,1,1},{0,-1,1},{0,1,-1},{0,-1,-1}};
    const signed char *d = g[h % 12];
    return d[0] * x + d[1] * y + d[2] * z;
}
double noise(const Vec &p, unsigned seed)
{
    const int i = (int)floor(p.x), j = (int)floor(p.y), k = (int)floor(p.z);
    const double x = p.x - i, y = p.y - j, z = p.z - k;
    auto f = [](double t) { return t * t * t * (t * (t * 6 - 15) + 10); };
    auto l = [](double a, double b, double t) { return a + (b - a) * t; };
    const double u = f(x), v = f(y), w = f(z);
    auto c = [&](int a, int b, int d) { return corner(i + a, j + b, k + d, seed, x - a, y - b, z - d); };
    return l(l(l(c(0,0,0), c(1,0,0), u), l(c(0,1,0), c(1,1,0), u), v), l(l(c(0,0,1), c(1,0,1), u), l(c(0,1,1), c(1,1,1), u), v), w);
}
static Vec shifted(const Vec &p, double s) { return Vec(p.x * s + 17.3, p.y * s + 5.7, p.z * s + 11.1); }

double Look::height(double size) const { return relief * std::min(0.7, std::max(0.03, 0.12 * size)); }
double Look::uneven(const Vec &p, double size, double floor) const
{
    const double a = height(size), l = std::min(5.0, std::max(0.5, 0.9 * size));
    if (!(a > 0)) return 0;
    const Vec q = shifted(p, 1 / l);
    const double large = noise(q, seed) + 0.5 * noise(q * 2.1, seed + 1);
    // Beds of rock: ledges that run level, a little wavy.
    const double bed = noise(Vec(q.x * 0.6, q.y * 0.6, q.z * 5 + 0.7 * noise(q * 0.7, seed + 2)), seed + 3);
    // Hollows with sharp edges between them, as water leaves them.
    const double hollow = fabs(noise(q * 3.3, seed + 4)) * 2 - 0.5;
    return a * (0.9 * large * (1 - 0.4 * floor) + (0.5 * bed + 0.3 * hollow) * (1 - 0.85 * floor));
}

// ---- shape ----

double Room::radius(double d) const
{
    size_t i = 0;
    const size_t n = wall.size();
    while (i < n && wall[i].first <= d) i++;
    const auto &a = wall[(i + n - 1) % n], &b = wall[i % n];
    double from = a.first, to = b.first;
    if (from > d) from -= 2 * M_PI;
    if (to <= from) to += 2 * M_PI;
    const double h = to - from, t = (d - from) / h, u = 1 - t;
    return u * u * (1 + 2 * t) * a.second + t * u * u * h * slope[(i + n - 1) % n] + t * t * (3 - 2 * t) * b.second - t * t * u * h * slope[i % n];
}

void naturalShape(Scene &sc, Look &look, Chambers &own)
{
    std::map<long, std::vector<size_t>> at;      // station: its shots
    for (size_t i = 0; i < sc.legs.size(); i++) { at[sc.legs[i].from].push_back(i); at[sc.legs[i].to].push_back(i); }
    std::vector<Tube> out;
    for (auto &c : sc.cuts) { const Vec *p[4] = {&c.left, &c.right, &c.up, &c.down}; for (int i = 0; i < 4; i++) if (c.has[i]) look.keep.push_back(*p[i]); }
    for (auto &s : sc.splays) look.keep.push_back(s.b);

    // Direction of the passage at a station, coming along shot i: halfway to the shot that carries on most nearly.
    auto heading = [&](size_t i, long station, const Vec &dir) {
        const Vec here = sc.at[station];
        Vec best;
        double most = 0.3;
        for (size_t j : at[station]) {
            if (j == i) continue;
            const Leg &l = sc.legs[j];
            const long other_ = l.from == station ? l.to : l.from;
            Vec d = sc.at[other_] - here;
            if (station == sc.legs[i].from) d = d * -1;
            const double n = norm(d);
            if (n < 0.01) continue;
            const double k = dot(d, dir) / n;
            if (k > most) { most = k; best = d * (1 / n); }
        }
        Vec t = best + dir;
        return t * (1 / norm(t));
    };
    for (size_t i = 0; i < sc.legs.size(); i++) {
        const Tube &t = sc.tubes[i];
        const Vec d = t.b - t.a;
        const double len = norm(d), size = t.size();
        if (len < 0.2) { out.push_back(t); out.back().group = (int)i; continue; }
        const Vec dir = d * (1 / len), ta = heading(i, sc.legs[i].from, dir) * len, tb = heading(i, sc.legs[i].to, dir) * len;
        const int n = std::min(10, std::max(3, (int)ceil(len / std::max(0.5, 0.5 * size))));
        Tube last;
        for (int k = 0; k <= n; k++) {
            const double u = (double)k / n, s = smoothStep(0, 1, u), free = sin(M_PI * u);
            const Vec straight = t.a + d * u;
            Tube c;
            Vec r = t.ra * (1 - s) + t.rb * s;
            c.ra = r * (1 / norm(r));
            for (int m = 0; m < 4; m++) {
                const double v = t.da[m] + (t.db[m] - t.da[m]) * s;
                c.da[m] = std::max(v, 0.0) * (1 + 0.35 * look.relief * free * noise(shifted(straight, 1 / std::max(1.0, 1.3 * size)), look.seed + 20 + m));
            }
            // The curve through the stations, but never so far off that the measured line would leave the passage.
            Vec o = ta * (u * (1 - u) * (1 - u)) - tb * (u * u * (1 - u)) + d * (u * u * (3 - 2 * u) - u);
            o = o - dir * dot(o, dir);
            const double x = dot(o, c.ra), most = 0.4 * c.da[x > 0 ? 0 : 1], rise = 0.4 * c.da[o.z > 0 ? 3 : 2];
            const double f = std::min(fabs(x) > 1e-6 ? std::min(1.0, most / fabs(x)) : 1, fabs(o.z) > 1e-6 ? std::min(1.0, rise / fabs(o.z)) : 1);
            c.a = straight + o * f;
            if (k) {
                last.b = c.a;
                last.rb = c.ra;
                for (int m = 0; m < 4; m++) last.db[m] = c.da[m];
                Vec g = last.b - last.a;
                g.z = 0;
                last.right = norm(g) > 0.25 * len / n ? Vec(g.y, -g.x) * (1 / norm(g)) : t.right;
                last.group = (int)i;
                auto end = [&](long station, const double *m) { return at[station].size() > 1 ? 0.0 : std::min(4.0, 0.5 * std::min(m[0] + m[1], m[2] + m[3])); };
                last.endA = k == 1 ? end(sc.legs[i].from, t.da) : 0;
                last.endB = k == n ? end(sc.legs[i].to, t.db) : 0;
                out.push_back(last);
            }
            last = c;
        }
    }

    // Wall shots all around a station outline a chamber; single ones stay side passages.
    std::map<long, std::vector<size_t>> seen;
    for (size_t i = 0; i < sc.splays.size(); i++) seen[sc.splays[i].station].push_back(i);
    for (auto &kv : seen) {
        std::unique_ptr<Room> room(new Room);
        double up = 0.3, down = 0.3;
        for (size_t i : at[kv.first]) {
            const Tube &t = sc.tubes[i];
            const double *d = sc.legs[i].from == kv.first ? t.da : t.db;
            up = std::max(up, d[2]); down = std::max(down, d[3]);
        }
        const double roof = up, floor_ = down;   // as the passage was measured
        const Vec here = sc.at[kv.first];
        std::vector<Vec> tips;
        for (size_t i : kv.second) tips.push_back(sc.splays[i].b - here);
        for (auto &c : sc.cuts) if (c.station == kv.first) { if (c.has[0]) tips.push_back(c.left - here); if (c.has[1]) tips.push_back(c.right - here); }
        auto steep = [](const Vec &v) { return fabs(v.z) > 1.5 * hypot(v.x, v.y); };
        // One height serves the whole floor of a chamber, so a shot up a chimney or down a pit must not set it: no shot takes the
        // chamber further than the passage was measured to go, or than half of the wall shots are away.
        std::vector<double> away;
        for (auto &v : tips) if (!steep(v) && hypot(v.x, v.y) >= 0.05) away.push_back(hypot(v.x, v.y));
        std::sort(away.begin(), away.end());
        const double middle = away.empty() ? 0 : (away[(away.size() - 1) / 2] + away[away.size() / 2]) / 2;
        auto beyond = [&](const Vec &v) { return (steep(v) ? fabs(v.z) : fabs(v.z) / 0.8) > std::max(v.z < 0 ? floor_ : roof, middle); };
        for (auto &v : tips) if (steep(v) && !beyond(v)) { if (v.z > 0) up = std::max(up, v.z); else down = std::max(down, -v.z); }
        for (auto &v : tips) if (!steep(v) && !beyond(v)) {   // these have to lie on the wall between floor and roof
            double &h = v.z < 0 ? down : up;
            if (fabs(v.z) > 0.8 * h) h = fabs(v.z) / 0.8;
        }
        for (auto &v : tips) {
            const double r = hypot(v.x, v.y), p = v.z < 0 ? 3.5 : 2.3;
            if (steep(v) || r < 0.05 || beyond(v)) continue;
            room->wall.push_back({atan2(v.y, v.x), r / pow(1 - pow(fabs(v.z) / (v.z < 0 ? down : up), p), 1 / p)});
        }
        std::sort(room->wall.begin(), room->wall.end());
        auto &w = room->wall;
        for (size_t i = 1; i < w.size();) if (w[i].first - w[i - 1].first < 0.07) { w[i - 1].second = std::max(w[i - 1].second, w[i].second); w.erase(w.begin() + i); } else i++;
        double gap = 7;
        for (size_t i = 0; i < w.size(); i++) { const double g = i + 1 < w.size() ? w[i + 1].first - w[i].first : w[0].first + 2 * M_PI - w[i].first; gap = i ? std::max(gap, g) : g; }
        if (w.size() < 4 || gap > 2.8) {
            for (size_t i : kv.second) {   // a passage that ends round, with its end at the measured point
                Tube t = sc.tubes[sc.legs.size() + i];
                const double len = norm(t.b - t.a);
                const Vec d_ = t.b - t.a;   // up a chimney or down a pit it stays narrow
                if (!(fabs(d_.z) > hypot(d_.x, d_.y) && fabs(d_.z) > (d_.z < 0 ? floor_ : roof))) for (size_t k : at[kv.first]) {   // as roomy as the passage it leaves, if it is long
                    const double *d = sc.legs[k].from == kv.first ? sc.tubes[k].da : sc.tubes[k].db;
                    t.da[0] = std::max(t.da[0], std::min(0.7 * std::min(d[0] + d[1], d[2] + d[3]) / 2, 0.15 * len));
                }
                const double end = std::min(0.6 * t.da[0], 0.4 * len);
                if (end > t.db[0]) { t.b = t.a + (t.b - t.a) * (1 - end / len); t.db[0] = end; }
                t.group = (int)(sc.legs.size() + i);
                out.push_back(t);
            }
            continue;
        }
        const size_t n = w.size();
        room->most = 0;
        for (size_t i = 0; i < n; i++) {   // slopes that never overshoot a measured distance (Fritsch and Carlson)
            const auto &a = w[(i + n - 1) % n], &b = w[i], &c = w[(i + 1) % n];
            const double ha = b.first - a.first + (i ? 0 : 2 * M_PI), hb = c.first - b.first + (i + 1 < n ? 0 : 2 * M_PI);
            const double sa = (b.second - a.second) / ha, sb = (c.second - b.second) / hb;
            room->slope.push_back(sa * sb <= 0 ? 0 : 3 * (ha + hb) / ((2 * hb + ha) / sa + (hb + 2 * ha) / sb));
            room->most = std::max(room->most, b.second);
        }
        room->up = up; room->down = down;
        Shaft shaft{kv.first, 0, 0};
        for (size_t i : kv.second) {   // what the chamber was not raised to is reached by a narrow passage of its own
            const Vec v = sc.splays[i].b - here;
            if (!beyond(v)) continue;
            Tube one = sc.tubes[sc.legs.size() + i];
            one.group = (int)(sc.legs.size() + i);
            out.push_back(one);
            if (v.z > 0) shaft.up = std::max(shaft.up, v.z); else shaft.down = std::max(shaft.down, -v.z);
        }
        if (shaft.up > 0 || shaft.down > 0) own.shafts.push_back(shaft);
        Tube t;
        t.a = t.b = here;
        t.right = t.ra = t.rb = Vec(1, 0);
        for (int i = 0; i < 4; i++) t.da[i] = t.db[i] = 0;
        t.room = room.get();
        t.group = (int)(sc.legs.size() + kv.second[0]);
        out.push_back(t);
        own.rooms.push_back(std::move(room));
    }
    sc.tubes = out;
}

void openSight(const Scene &sc, Field &field)
{
    const double r = std::max(0.08, 1.2 * field.cell);
    auto clear = [&](const Vec &a, const Vec &b, double stop) {
        const double len = norm(b - a);
        for (double s = 0; s <= len - stop; s += field.cell / 2) {
            const Vec p = a + (b - a) * (len > 0 ? s / len : 0);
            if (field.exact(p) < -0.4 * field.cell) continue;
            field.add([&](const Vec &q) { return norm(q - p) - r; }, p - Vec(r, r, r), p + Vec(r, r, r));
        }
    };
    for (auto &l : sc.legs) clear(l.a, l.b, 0);
    for (auto &s : sc.splays) clear(s.a, s.b, r);
}

void dropBubbles(Mesh &m)
{
    std::vector<uint32_t> root(m.p.size());
    for (size_t i = 0; i < root.size(); i++) root[i] = (uint32_t)i;
    auto top = [&](uint32_t i) { while (root[i] != i) i = root[i] = root[root[i]]; return i; };
    for (size_t i = 0; i < m.t.size(); i += 3) for (int k = 1; k < 3; k++) root[top(m.t[i])] = top(m.t[i + k]);
    std::map<uint32_t, double> volume;
    double most = 0;
    for (size_t i = 0; i < m.t.size(); i += 3) { double &v = volume[top(m.t[i])]; v += dot(m.p[m.t[i]], cross(m.p[m.t[i + 1]], m.p[m.t[i + 2]])) / 6; }
    for (auto &v : volume) most = std::max(most, v.second);
    std::vector<Vec> p;
    std::vector<uint32_t> t, now(m.p.size(), UINT32_MAX);
    for (size_t i = 0; i < m.t.size(); i += 3) {
        const double v = volume[top(m.t[i])];
        if (v < most && fabs(v) < 0.02 * most) continue;
        for (int k = 0; k < 3; k++) { uint32_t &n = now[m.t[i + k]]; if (n == UINT32_MAX) { n = (uint32_t)p.size(); p.push_back(m.p[m.t[i + k]]); } t.push_back(n); }
    }
    m.p.swap(p); m.t.swap(t);
}

// ---- formations ----

static double wave(unsigned seed, double x) { return noise(Vec(x, seed % 977 * 0.37, 0.5), seed); }

Vec Formation::axis(double s) const
{
    const double bend = kind == COLUMN ? 0 : 0.05 * height;
    return base + Vec(bend * wave(seed, s * 1.5) * s, bend * wave(seed + 1, s * 1.5) * s, kind == STALACTITE ? -s * height : s * height);
}
double Formation::width(double s) const
{
    const double rings = 1 + 0.05 * sin(s * height * 34 + seed % 7) + 0.18 * wave(seed + 2, s * height * 2.5);
    switch (kind) {
    case STALACTITE: return radius * rings * (0.8 * pow(std::max(0.0, 1 - s), 0.8) + 0.5 * exp(-9 * s) * (1 - s));
    case STALAGMITE: return radius * rings * (0.42 + 0.35 * (1 - s) + 0.45 * exp(-7 * s)) * sqrt(std::max(0.0, 1 - pow(std::max(0.0, s - 0.85) / 0.15, 2)));
    case COLUMN: return radius * rings * (0.65 + 0.6 * exp(-7 * s) + 0.7 * exp(-7 * (1 - s)));
    default: return radius;
    }
}
// A cluster of crystals: six-sided prisms with a point, one upright and the others leaning outwards around it.
struct Prism { Vec root, dir, u, v; double length, r, point; };   // point: length of the tip
static std::vector<Prism> prisms(const Formation &f)
{
    std::vector<Prism> out;
    const double thick = 0.14 * std::min(f.height, 1.4 * f.radius);
    for (uint32_t i = 0; i < 7; i++) {
        const uint32_t h = mix(f.seed + i * 0x9e3779b9U);
        auto rnd = [&](int k) { return (h >> (8 * k) & 255) / 255.0; };
        const double a = i * M_PI / 3 + 0.7 * (rnd(0) - 0.5) + f.seed % 6;
        const Vec out_(cos(a), sin(a));
        Prism p;
        p.r = thick * (i ? 0.55 + 0.35 * rnd(3) : 1);
        p.point = 1.4 * p.r;
        p.root = f.base + out_ * (i ? 0.18 * f.radius : 0);
        double away = i ? f.radius * (i % 3 == 1 ? 1 : 0.8 + 0.2 * rnd(1)) : 0.1 * f.radius;
        const double up = f.height * (i ? 0.38 + 0.4 * rnd(2) : 1);
        const double lean = atan2(away - 0.18 * f.radius, up);
        if (i) away -= std::max(0.0, p.r * cos(lean) - p.point * sin(lean));   // its edge reaches out to the radius
        const Vec d = f.base + out_ * away + Vec(0, 0, up) - p.root;
        p.length = norm(d);
        p.dir = d * (1 / p.length);
        const Vec side = cross(p.dir, Vec(sin(a + 1), -cos(a + 1), 0.1));
        p.u = side * (1 / norm(side));
        p.v = cross(p.dir, p.u);
        out.push_back(p);
    }
    return out;
}

double Formation::thin() const { return kind == CRYSTAL ? 1.2 * 0.14 * std::min(height, 1.4 * radius) : radius; }

static double alongRay(const Formation &f, const Vec &d)   // from the middle of a boulder to its surface, not stretched
{
    double lo = 0.2 * f.radius, hi = 2 * f.radius;
    Formation g = f;
    g.stretch = Vec(1, 1, 1);
    for (int n = 0; n < 16; n++) { const double mid = (lo + hi) / 2; (g.solid(f.base + d * mid) < 0 ? lo : hi) = mid; }
    return lo;
}
static void extents(const Formation &f, double &wide, double &up, double &down)
{
    double far_[24] = {};
    up = down = 0;
    for (int k = 0; k <= 24; k++) for (int i = 0; i < 24; i++) {
        const double b = M_PI * (k / 24.0 - 0.5), a = i * M_PI / 12, l = alongRay(f, Vec(cos(a) * cos(b), sin(a) * cos(b), sin(b)));
        up = std::max(up, l * sin(b)); down = std::max(down, -l * sin(b));
        for (int n = 0; n < 24; n++) far_[n] = std::max(far_[n], l * cos(b) * cos((i - n) * M_PI / 12));
    }
    wide = 0;
    for (double v : far_) wide += v / 24;
}
void Formation::fit(double w, double t)
{
    double wide, up, down;
    extents(*this, wide, up, down);
    if (w > 0) stretch.x = stretch.y = w / wide;
    stretch.z = t > 0 ? t / (up + down) : stretch.x;
}
double Formation::top() const { double wide, up, down; extents(*this, wide, up, down); return up * stretch.z; }

double Formation::solid(const Vec &p) const
{
    if (kind == CRYSTAL) {
        double best = 1e18;
        for (auto &c : prisms(*this)) {
            const Vec d = p - c.root;
            const double t = dot(d, c.dir), x = dot(d, c.u), y = dot(d, c.v), flat = c.r * cos(M_PI / 6);
            double side = -1e18;
            for (int k = 0; k < 6; k++) { const double a = (k + 0.5) * M_PI / 3; side = std::max(side, x * cos(a) + y * sin(a)); }
            best = std::min(best, std::max(std::max(side - flat, -t - 0.5 * radius), (side - flat * (c.length - t) / c.point) * c.point / hypot(c.point, flat)));
        }
        return best;
    }
    if (kind == BOULDER) {   // a block between random planes
        Vec d = p - base;
        d = Vec(d.x / stretch.x, d.y / stretch.y, d.z / stretch.z);
        double v = norm(d) - 1.15 * radius;
        for (uint32_t i = 0; i < 11; i++) {
            const uint32_t h = mix(seed + i * 0x9e3779b9U);
            const double z = (h & 1023) / 511.5 - 1, a = (h >> 10 & 1023) * M_PI / 512, r = sqrt(1 - z * z);
            v = std::max(v, d.x * r * cos(a) + d.y * r * sin(a) + d.z * z - radius * (0.55 + 0.4 * (h >> 20 & 1023) / 1023));
        }
        return v * std::min(stretch.x, std::min(stretch.y, stretch.z));
    }
    const double s = (kind == STALACTITE ? base.z - p.z : p.z - base.z) / height, in = std::min(1.0, std::max(0.0, s));
    const Vec d = p - axis(in);
    return std::max(hypot(d.x, d.y) - width(in), (s < 0.5 ? -s * height - 0.5 * radius - 0.3 : (s - 1) * height));
}

static void paint(const Formation &f, size_t first, size_t start, Mesh &m);
static void addCrystals(const Formation &f, double embed, Mesh &m)
{
    const uint32_t start = (uint32_t)m.p.size();
    const size_t t0 = m.t.size();
    for (auto &c : prisms(f)) {
        const uint32_t first = (uint32_t)m.p.size(), n = 12;   // two points at each edge, so that the faces look flat with shared points
        const double foot = std::min(embed / std::max(0.35, c.dir.z), 0.3 * f.radius / std::max(0.02, hypot(c.dir.x, c.dir.y))), at[4] = {-foot, c.length - c.point, c.length - 0.92 * c.point, c.length - 0.06 * c.point}, size[4] = {1, 1, 0.92, 0.06};
        for (int k = 0; k < 4; k++) for (int i = 0; i < 6; i++) for (int e : {0, 1}) {
            auto corner = [&](int j) { const double a = j * M_PI / 3; return c.u * cos(a) + c.v * sin(a); };
            const Vec q = e ? corner(i) * 0.94 + corner(i + 1) * 0.06 : corner(i) * 0.94 + corner(i + 5) * 0.06;
            m.p.push_back(c.root + c.dir * at[k] + q * (c.r * size[k]));
        }
        m.p.push_back(c.root - c.dir * foot);
        m.p.push_back(c.root + c.dir * c.length);
        auto tri = [&](uint32_t x, uint32_t y, uint32_t z) { m.t.push_back(first + x); m.t.push_back(first + y); m.t.push_back(first + z); };
        for (uint32_t k = 0; k < 3; k++) for (uint32_t i = 0; i < n; i++) { const uint32_t a = k * n + i, b = k * n + (i + 1) % n; tri(a, b, b + n); tri(a, b + n, a + n); }
        for (uint32_t i = 0; i < n; i++) { tri((i + 1) % n, i, 4 * n); tri(3 * n + i, 3 * n + (i + 1) % n, 4 * n + 1); }
    }
    paint(f, start, t0, m);
}

void addMesh(const Formation &f, double embed, Mesh &m)
{
    if (f.kind == Formation::CRYSTAL) return addCrystals(f, embed, m);
    const uint32_t first = (uint32_t)m.p.size();
    const size_t start = m.t.size();
    const int around = f.kind == Formation::BOULDER ? 26 : 14;
    const int rows = f.kind == Formation::BOULDER ? 15 : std::min(40, std::max(9, (int)(f.height * 14)));
    auto ring = [&](const Vec &c, double r) { for (int i = 0; i < around; i++) { const double a = 2 * M_PI * i / around; m.p.push_back(c + Vec(r * cos(a), r * sin(a))); } };
    if (f.kind == Formation::BOULDER) {
        Formation plain = f;
        plain.stretch = Vec(1, 1, 1);
        for (int k = 0; k < rows; k++) {
            const double b = -M_PI / 2 + M_PI * (k + 0.5) / rows;
            for (int i = 0; i < around; i++) {
                const double a = 2 * M_PI * i / around;
                const Vec d(cos(a) * cos(b), sin(a) * cos(b), sin(b));
                double lo = 0.2 * f.radius, hi = 2 * f.radius;   // the surface along this ray
                for (int n = 0; n < 16; n++) { const double mid = (lo + hi) / 2; (plain.solid(f.base + d * mid) < 0 ? lo : hi) = mid; }
                m.p.push_back(f.base + Vec(d.x * lo * f.stretch.x, d.y * lo * f.stretch.y, d.z * lo * f.stretch.z));
            }
        }
    }
    else {
        const double sign = f.kind == Formation::STALACTITE ? 1 : -1;
        ring(f.base + Vec(0, 0, sign * embed), f.width(0) * 1.15);
        for (int k = 0; k < rows; k++) { const double s = (double)k / rows; ring(f.axis(s), f.width(s)); }
        if (f.kind == Formation::COLUMN) { ring(f.axis(1), f.width(1)); ring(f.axis(1) + Vec(0, 0, embed), f.width(1) * 1.15); }
        else { ring(f.axis(0.97), f.width(0.97) * 0.8); }
    }
    const int rings = (int)(m.p.size() - first) / around;
    const bool down = f.kind == Formation::STALACTITE;
    auto tri = [&](uint32_t a, uint32_t b, uint32_t c) { m.t.push_back(a); m.t.push_back(down ? c : b); m.t.push_back(down ? b : c); };
    for (int k = 0; k + 1 < rings; k++) for (int i = 0; i < around; i++) {
        const uint32_t a = first + k * around + i, b = first + k * around + (i + 1) % around;
        tri(a, b, b + around);
        tri(a, b + around, a + around);
    }
    for (int end = 0; end < 2; end++) {   // close both ends
        const uint32_t r = first + (end ? (rings - 1) * around : 0), mid = (uint32_t)m.p.size();
        Vec c;
        for (int i = 0; i < around; i++) c = c + m.p[r + i] * (1.0 / around);
        if (end && f.kind != Formation::COLUMN && f.kind != Formation::BOULDER) c = f.axis(1);
        m.p.push_back(c);
        for (int i = 0; i < around; i++) { const uint32_t a = r + i, b = r + (i + 1) % around; if (end) tri(a, b, mid); else tri(b, a, mid); }
    }
    paint(f, first, start, m);
}

static void paint(const Formation &f, size_t first, size_t start, Mesh &m)   // normals and colors
{
    m.normal.resize(m.p.size());
    for (size_t i = start; i < m.t.size(); i += 3) {
        const Vec n = cross(m.p[m.t[i + 1]] - m.p[m.t[i]], m.p[m.t[i + 2]] - m.p[m.t[i]]);
        for (int k = 0; k < 3; k++) m.normal[m.t[i + k]] = m.normal[m.t[i + k]] + n;
    }
    for (size_t i = first; i < m.p.size(); i++) {
        const double l = norm(m.normal[i]);
        m.normal[i] = l > 0 ? m.normal[i] * (1 / l) : Vec(0, 0, 1);
        const double k = 0.93 + 0.16 * noise(shifted(m.p[i], 2.5), f.seed);
        const double calcite[3] = {0.80, 0.71, 0.57}, stone[3] = {0.47, 0.41, 0.34}, quartz[3] = {0.82, 0.87, 0.90};
        for (int c = 0; c < 3; c++) m.rgb.push_back((float)((f.kind == Formation::BOULDER ? stone : f.kind == Formation::CRYSTAL ? quartz : calcite)[c] * k));
    }
}

std::vector<Formation> formations(const Scene &sc, const Field &field, const Mesh &rock, double perArea, unsigned seed)
{
    std::vector<Formation> out;
    uint32_t state = seed * 7919 + 13;
    auto rnd = [&] { state += 0x9e3779b9U; return mix(state) / 4294967296.0; };
    std::vector<double> sum;     // area so far, of roof and floor only
    std::vector<size_t> which;
    double area = 0;
    for (size_t i = 0; i < rock.t.size(); i += 3) {
        const Vec n = cross(rock.p[rock.t[i + 1]] - rock.p[rock.t[i]], rock.p[rock.t[i + 2]] - rock.p[rock.t[i]]);
        const double l = norm(n);
        if (l <= 0 || fabs(n.z) < 0.65 * l) continue;
        area += l / 2;
        sum.push_back(area);
        which.push_back(i);
    }
    if (which.empty()) return out;
    std::map<std::pair<int, int>, std::vector<size_t>> grid;   // by square metre
    auto spaced = [&](const Vec &p, double r) {
        const int x = (int)floor(p.x), y = (int)floor(p.y);
        for (int i = x - 1; i <= x + 1; i++) for (int j = y - 1; j <= y + 1; j++) {
            auto it = grid.find({i, j});
            if (it != grid.end()) for (size_t k : it->second) { const Vec d = out[k].base - p; if (hypot(d.x, d.y) < 1.4 * (out[k].radius + r) + 0.04 && fabs(d.z) < 3) return false; }
        }
        return true;
    };
    auto put = [&](const Formation &f) { grid[{(int)floor(f.base.x), (int)floor(f.base.y)}].push_back(out.size()); out.push_back(f); };
    // Off every measured line and away from the stations, where people stood.
    auto clear = [&](const Formation &f) {
        auto gapTo = [](const Vec &p, const Vec &a, const Vec &b) { const Vec d = b - a; const double dd = dot(d, d), s = dd > 0 ? std::min(1.0, std::max(0.0, dot(p - a, d) / dd)) : 0; return norm(p - (a + d * s)); };
        const int steps = f.kind == Formation::BOULDER ? 0 : std::max(2, (int)(f.height / 0.15));
        for (int k = 0; k <= steps; k++) {
            const Vec p = f.kind == Formation::BOULDER ? f.base : f.axis((double)k / steps);
            for (auto &l : sc.legs) if (gapTo(p, l.a, l.b) < f.radius * 1.4 + 0.2) return false;
            for (auto &s : sc.splays) if (gapTo(p, s.a, s.b) < f.radius * 1.4 + 0.1) return false;
        }
        return true;
    };
    const long tries = (long)std::min(60000.0, area * perArea * 4);
    const size_t most = 3000;
    for (long n = 0; n < tries && out.size() < most; n++) {
        const size_t i = which[std::min(which.size() - 1, (size_t)(std::lower_bound(sum.begin(), sum.end(), rnd() * area) - sum.begin()))];
        const Vec a = rock.p[rock.t[i]], b = rock.p[rock.t[i + 1]], c = rock.p[rock.t[i + 2]];
        double u = rnd(), v = rnd();
        if (u + v > 1) { u = 1 - u; v = 1 - v; }
        const Vec p = a + (b - a) * u + (c - a) * v;
        const bool roof = cross(b - a, c - a).z > 0;
        const double size = rnd(), other = rnd(), wet = noise(shifted(Vec(p.x, p.y, 0), 0.22), seed + 40) + 0.4 * noise(shifted(Vec(p.x, p.y, 0), 0.7), seed + 41);
        Formation f;
        f.seed = (unsigned)(rnd() * 1e9);
        if (!roof) {   // fallen blocks, where it is dry
            if (wet > 0 || other > 0.35) continue;
            f.kind = Formation::BOULDER;
            double room = 0;
            while (room < 6 && field.value(p + Vec(0, 0, room + 0.15)) < 0) room += 0.15;
            f.radius = room * (0.03 + 0.13 * size * size);
            if (f.radius < 0.06) continue;
            f.height = f.radius;
            f.base = p + Vec(0, 0, 0.35 * f.radius);
            if (spaced(f.base, f.radius) && clear(f)) put(f);
            continue;
        }
        if (wet < 0.05) continue;   // drips come in groups, along joints
        double h = 0;
        const double step = field.cell / 2;
        while (h < 40 && field.exact(p - Vec(0, 0, h + step)) < 0) h += step;
        if (h < 0.35) continue;
        const Vec floor_ = p - Vec(0, 0, h);
        f.base = p;
        if (h < 4 && wet > 0.3 && other < 0.12) {
            f.kind = Formation::COLUMN;
            f.base = floor_;
            f.height = h;
            f.radius = 0.03 + h * (0.03 + 0.05 * size);
            if (spaced(f.base, f.radius) && clear(f)) put(f);
            continue;
        }
        f.kind = Formation::STALACTITE;
        f.height = std::min(3.0, h * (0.05 + 0.4 * size * size * size));
        f.radius = 0.012 + f.height * (0.05 + 0.07 * other);
        if (!spaced(p, f.radius) || !clear(f)) continue;
        put(f);
        if (rnd() > 0.55 || f.height < 0.12) continue;
        Formation g;   // what drips from it grows below
        g.kind = Formation::STALAGMITE;
        g.seed = f.seed + 5;
        g.base = floor_;
        g.height = std::min(f.height * (0.5 + 0.9 * rnd()), 0.8 * (h - f.height));
        g.radius = 0.04 + g.height * (0.10 + 0.12 * rnd());
        if (g.height > 0.08 && clear(g)) put(g);
    }
    return out;
}

void rockColor(const Vec &p, const Vec &n, unsigned seed, double *rgb)
{
    static const double stone[3] = {0.60, 0.53, 0.44}, pale[3] = {0.76, 0.69, 0.58}, mud[3] = {0.40, 0.31, 0.23};
    const double light = std::min(1.0, std::max(0.0, 0.45 + 0.7 * noise(shifted(p, 0.35), seed + 50) + 0.4 * noise(Vec(p.x * 0.4, p.y * 0.4, p.z * 3.1), seed + 51)));
    const double floor_ = smoothStep(0.45, 0.85, -n.z + 0.25 * noise(shifted(p, 0.9), seed + 52));
    for (int k = 0; k < 3; k++) { const double c = stone[k] + (pale[k] - stone[k]) * light; rgb[k] = c + (mud[k] - c) * floor_ * 0.85; }
}
