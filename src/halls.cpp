// Halls, galleries, pits and ledges: the wall shots of all stations that see the same space, turned into one shape.
#include <algorithm>
#include <math.h>
#include <set>
#include "shape.h"

static const double STEEP = 1.5;      // a shot this much steeper than 45 degrees says nothing about walls
static const double FLOOR = 3.5, ROOF = 2.3;   // exponents of the section: a flat floor and an arched roof

static double flat(const Vec &v) { return hypot(v.x, v.y); }
static double clamp(double v, double lo, double hi) { return std::min(hi, std::max(lo, v)); }

// ---- a map of numbers in plan ----

struct Raster {
    double x0 = 0, y0 = 0, step = 1;
    int nx = 0, ny = 0;
    std::vector<float> v;
    void lay(const Vec &lo, const Vec &hi, double s) { x0 = lo.x; y0 = lo.y; step = s; nx = (int)ceil((hi.x - lo.x) / s) + 1; ny = (int)ceil((hi.y - lo.y) / s) + 1; v.assign((size_t)nx * ny, 0); }
    float &operator()(int i, int j) { return v[(size_t)j * nx + i]; }
    double x(int i) const { return x0 + i * step; }
    double y(int j) const { return y0 + j * step; }
    double at(double px, double py) const { return between(v.data(), nx, ny, (px - x0) / step, (py - y0) / step); }
    static double between(const float *v, int nx, int ny, double x, double y)
    {
        x = clamp(x, 0, nx - 1.001); y = clamp(y, 0, ny - 1.001);
        const int i = (int)x, j = (int)y;
        const double a = x - i, b = y - j;
        const float *p = v + (size_t)j * nx + i;
        return (p[0] * (1 - a) + p[1] * a) * (1 - b) + (p[nx] * (1 - a) + p[nx + 1] * a) * b;
    }
    void blur()
    {
        for (int turn = 0; turn < 2; turn++) {
            const std::vector<float> o = v;
            for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) {
                const size_t n = (size_t)j * nx + i, d = turn ? nx : 1;
                const bool lo = turn ? j > 0 : i > 0, hi = turn ? j + 1 < ny : i + 1 < nx;
                v[n] = o[n] * 0.5f + (lo ? o[n - d] : o[n]) * 0.25f + (hi ? o[n + d] : o[n]) * 0.25f;
            }
        }
    }
    // From any values that are negative inside to distances from the line where they are 0.
    void distances()
    {
        const std::vector<float> o = v;
        std::vector<char> fixed(v.size());
        auto old = [&](int i, int j) { return o[(size_t)j * nx + i]; };
        for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) {
            double sum = 0;
            const float c = old(i, j);
            for (int axis = 0; axis < 2; axis++) {
                double best = 1e9;
                for (int s : {-1, 1}) {
                    const int a = i + (axis ? 0 : s), b = j + (axis ? s : 0);
                    if (a < 0 || b < 0 || a >= nx || b >= ny || (old(a, b) < 0) == (c < 0)) continue;
                    best = std::min(best, (double)c / (c - old(a, b)));
                }
                if (best < 1e8) sum += 1 / std::max(1e-6, best * best);
            }
            (*this)(i, j) = sum > 0 ? (float)(step / sqrt(sum)) : 1e6f;
            fixed[(size_t)j * nx + i] = sum > 0;
        }
        for (int turn = 0; turn < 8; turn++) for (int n = 0; n < nx * ny; n++) {
            const int i = turn & 1 ? nx - 1 - n % nx : n % nx, j = turn & 2 ? ny - 1 - n / nx : n / nx;
            if (fixed[(size_t)j * nx + i]) continue;
            const double a = std::min(i ? (*this)(i - 1, j) : 1e6f, i + 1 < nx ? (*this)(i + 1, j) : 1e6f), b = std::min(j ? (*this)(i, j - 1) : 1e6f, j + 1 < ny ? (*this)(i, j + 1) : 1e6f);
            const double d = fabs(a - b) >= step ? std::min(a, b) + step : (a + b + sqrt(2 * step * step - (a - b) * (a - b))) / 2;
            float &c = (*this)(i, j);
            c = std::min(c, (float)d);
        }
        for (size_t n = 0; n < v.size(); n++) if (o[n] < 0) v[n] = -v[n];
    }
};

// A smooth surface through scattered heights: a wide average, then what it misses in smaller and smaller circles.
struct Point { double x, y, z; };
static void surface(Raster &r, const std::vector<Point> &points)
{
    std::fill(r.v.begin(), r.v.end(), 0.f);
    if (points.empty()) return;
    static const double reach[] = {3, 4, 2, 1.3, 1, 0.7, 0.7};
    std::vector<double> sum(r.v.size()), all(r.v.size());
    for (int pass = 0; pass < 7; pass++) {
        const double s = std::max(reach[pass], 0.8 * r.step), ss = s * s;
        std::vector<double> miss;
        for (auto &p : points) miss.push_back(p.z - (pass ? r.at(p.x, p.y) : 0));
        std::fill(sum.begin(), sum.end(), 0); std::fill(all.begin(), all.end(), pass ? 0.3 : 0);
        for (size_t k = 0; k < points.size(); k++) {
            auto range = [&](double c, double c0, int n, int &lo, int &hi) { lo = 0; hi = n - 1; if (pass) { lo = std::max(lo, (int)ceil((c - 2.5 * s - c0) / r.step)); hi = std::min(hi, (int)floor((c + 2.5 * s - c0) / r.step)); } };
            int i0, i1, j0, j1;
            range(points[k].x, r.x0, r.nx, i0, i1); range(points[k].y, r.y0, r.ny, j0, j1);
            const int skip = pass ? 1 : 4;   // the wide average is smooth: every fourth place, then between them
            for (int j = j0; j <= j1; j += skip) for (int i = i0; i <= i1; i += skip) {
                const double dx = r.x(i) - points[k].x, dy = r.y(j) - points[k].y, dd = dx * dx + dy * dy, w = pass ? (dd > 6.25 * ss ? 0 : exp(-dd / ss)) : 1 / ((dd + ss) * (dd + ss));
                const size_t n = (size_t)j * r.nx + i;
                sum[n] += w * miss[k]; all[n] += w;
            }
        }
        if (pass) { for (size_t n = 0; n < sum.size(); n++) r.v[n] += (float)(sum[n] / all[n]); continue; }
        std::vector<float> coarse;
        const int nx = (r.nx + 3) / 4, ny = (r.ny + 3) / 4;
        for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) { const size_t n = (size_t)j * 4 * r.nx + i * 4; coarse.push_back((float)(sum[n] / all[n])); }
        for (int j = 0; j < r.ny; j++) for (int i = 0; i < r.nx; i++) r(i, j) = (float)Raster::between(coarse.data(), nx, ny, i / 4.0, j / 4.0);
    }
}

// ---- the shape ----

double Hall::side(const Vec &q) const
{
    const double x = (q.x - x0) / step, y = (q.y - y0) / step, off = hypot(x - clamp(x, 0, nx - 1), y - clamp(y, 0, ny - 1)) * step;
    const size_t layer = (size_t)nx * ny;
    if (nz == 1) return Raster::between(outline.data(), nx, ny, x, y) + off;
    const double z = clamp((q.z - z0) / dz, 0, nz - 1.001);
    const int k = (int)z;
    return Raster::between(outline.data() + k * layer, nx, ny, x, y) * (1 - z + k) + Raster::between(outline.data() + (k + 1) * layer, nx, ny, x, y) * (z - k) + off;
}
double Hall::floorAt(const Vec &q) const { return Raster::between(floor.data(), nx, ny, (q.x - x0) / step, (q.y - y0) / step); }
double Hall::roofAt(const Vec &q) const { return Raster::between(roof.data(), nx, ny, (q.x - x0) / step, (q.y - y0) / step); }

double Hall::value(const Vec &q) const
{
    const double s = side(q), f = floorAt(q), r = std::max((double)roofAt(q), f + 0.3), b = Raster::between(corner.data(), nx, ny, (q.x - x0) / step, (q.y - y0) / step);
    const double middle = f + 0.45 * (r - f), h = q.z < middle ? middle - f : r - middle, c = std::min(h, 2.5 * b), p = q.z < middle ? FLOOR : ROOF;
    const double a = std::max(0.0, 1 + s / b), e = std::max(0.0, 1 + (fabs(q.z - middle) - h) / c);
    if (a < 1e-6 && e < 1e-6) return std::max(s, fabs(q.z - middle) - h);
    const double ap = pow(a, p), ep = pow(e, p), sum = ap + ep, k = pow(sum, 1 / p);
    const double ga = a > 1e-6 ? ap / a / b : 0, ge = e > 1e-6 ? ep / e / c : 0, slope = k / sum * sqrt(ga * ga + ge * ge);
    return slope > 1e-9 ? (k - 1) / slope : -std::min(b, c);
}

// How wide the space is around each place: the radius of the largest circle inside the outline that holds it.
static Raster roominess(Raster &side)
{
    Raster w = side;
    std::fill(w.v.begin(), w.v.end(), 0.f);
    for (int j = 0; j < side.ny; j++) for (int i = 0; i < side.nx; i++) {
        const double r = -side(i, j);
        if (r <= 0) continue;
        const int n = (int)(r / side.step);
        for (int b = std::max(0, j - n); b <= std::min(side.ny - 1, j + n); b++) for (int a = std::max(0, i - n); a <= std::min(side.nx - 1, i + n); a++)
            if ((a - i) * (a - i) + (b - j) * (b - j) <= n * n) w(a, b) = std::max(w(a, b), (float)r);
    }
    w.blur(); w.blur();
    return w;
}

struct Ray { long station; Vec from, to; bool shot; };       // up a gallery or down a pit; shot: not from U or D
struct Lobe {                                                // what one station sees
    long station; Vec at;
    double up, down, typical;                                // the chamber around it; typical: half of the wall shots are at least so long
    std::vector<Vec> wall, ground, roof;                     // measured points, by what they are
    std::vector<std::pair<double, double>> line;             // direction and distance
    std::vector<double> slope;
    bool all = false;                                        // it sees enough to know the space around it
    int hall = -1;
    double radius(double d) const
    {
        const size_t n = line.size();
        size_t i = 0;
        while (i < n && line[i].first <= d) i++;
        const auto &a = line[(i + n - 1) % n], &b = line[i % n];
        double from = a.first, to = b.first;
        if (from > d) from -= 2 * M_PI;
        if (to <= from) to += 2 * M_PI;
        const double h = to - from, t = (d - from) / h, u = 1 - t;
        return u * u * (1 + 2 * t) * a.second + t * u * u * h * slope[(i + n - 1) % n] + t * t * (3 - 2 * t) * b.second - t * t * u * h * slope[i % n];
    }
    double towards(const Vec &p) const { return radius(atan2(p.y - at.y, p.x - at.x)); }
    void join()   // slopes that never overshoot a measured distance (Fritsch and Carlson)
    {
        std::sort(line.begin(), line.end());
        for (size_t i = 1; i < line.size();) if (line[i].first - line[i - 1].first < 0.05) { line[i - 1].second = std::max(line[i - 1].second, line[i].second); line.erase(line.begin() + i); } else i++;
        const size_t n = line.size();
        slope.clear();
        for (size_t i = 0; i < n; i++) {
            const auto &a = line[(i + n - 1) % n], &b = line[i], &c = line[(i + 1) % n];
            const double ha = b.first - a.first + (i ? 0 : 2 * M_PI), hb = c.first - b.first + (i + 1 < n ? 0 : 2 * M_PI);
            const double sa = (b.second - a.second) / ha, sb = (c.second - b.second) / hb;
            slope.push_back(sa * sb <= 0 ? 0 : 3 * (ha + hb) / ((2 * hb + ha) / sa + (hb + 2 * ha) / sb));
        }
    }
};

static double toSegment(double px, double py, const Vec &a, const Vec &b)
{
    const double dx = b.x - a.x, dy = b.y - a.y, dd = dx * dx + dy * dy, t = dd > 0 ? clamp(((px - a.x) * dx + (py - a.y) * dy) / dd, 0, 1) : 0;
    return hypot(px - a.x - dx * t, py - a.y - dy * t);
}
static double toPolygon(double px, double py, const Vec *p, int n)   // negative inside
{
    double d = 1e9;
    bool in = false;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        d = std::min(d, toSegment(px, py, p[i], p[j]));
        if ((p[i].y > py) != (p[j].y > py) && px < (p[j].x - p[i].x) * (py - p[i].y) / (p[j].y - p[i].y) + p[i].x) in = !in;
    }
    return in ? -d : d;
}

static std::vector<Vec> hull(std::vector<Vec> p)   // convex, seen from above
{
    std::sort(p.begin(), p.end(), [](const Vec &a, const Vec &b) { return a.x != b.x ? a.x < b.x : a.y < b.y; });
    std::vector<Vec> h;
    for (int turn = 0; turn < 2; turn++) {
        const size_t least = h.size() + 1;
        for (auto &q : p) {
            while (h.size() > least && (h.back().x - h[h.size() - 2].x) * (q.y - h[h.size() - 2].y) - (h.back().y - h[h.size() - 2].y) * (q.x - h[h.size() - 2].x) <= 0) h.pop_back();
            h.push_back(q);
        }
        h.pop_back();
        std::reverse(p.begin(), p.end());
    }
    return h;
}

// Everything that is needed of a station.
struct Spot { Vec at; double up = 0, down = 0; bool hasUp = false, hasDown = false, hangs = false; double half = 0.5; std::vector<Vec> shots, sides; std::vector<size_t> legs; };

static Tube around(const std::shared_ptr<const Hall> &h, const Vec &origin)
{
    Tube t;
    t.a = t.b = origin;
    t.right = t.ra = t.rb = Vec(1, 0);
    for (int i = 0; i < 4; i++) t.da[i] = t.db[i] = 0;
    t.hall = h;
    return t;
}

// One hall for these stations. Coordinates count from origin.
static std::shared_ptr<Hall> makeHall(std::vector<Lobe> &lobes, const std::vector<int> &mine, const Scene &sc, const std::map<long, Spot> &spots, const Vec &origin)
{
    std::shared_ptr<Hall> out(new Hall);
    std::set<long> here;
    Vec lo(1e18, 1e18), hi(-1e18, -1e18);
    std::vector<double> wide;
    for (int i : mine) {
        const Lobe &l = lobes[i];
        here.insert(l.station);
        wide.push_back(l.typical);
        for (auto &p : l.line) { const Vec q = l.at - origin + Vec(cos(p.first), sin(p.first)) * (p.second + 1); lo = Vec(std::min(lo.x, q.x), std::min(lo.y, q.y)); hi = Vec(std::max(hi.x, q.x), std::max(hi.y, q.y)); }
    }
    std::sort(wide.begin(), wide.end());
    const double typical = wide[wide.size() / 2], margin = 3 + 0.3 * typical;
    lo = lo - Vec(margin, margin); hi = hi + Vec(margin, margin);
    Raster side, floor, roof, corner;
    side.lay(lo, hi, clamp(sqrt((hi.x - lo.x) * (hi.y - lo.y)) / 110, 0.2, 1));
    floor = roof = side;
    std::vector<const Leg *> inside;
    for (auto &l : sc.legs) if (here.count(l.from) && here.count(l.to)) inside.push_back(&l);

    std::vector<Point> ground, above;
    for (auto &kv : spots) {   // also of stations on the way that see little themselves
        const Spot &s = kv.second;
        const Vec p = s.at - origin;
        if (!here.count(kv.first)) continue;
        const Lobe *l = nullptr;
        for (int i : mine) if (lobes[i].station == kv.first) l = &lobes[i];
        if (!s.hangs) ground.push_back({p.x, p.y, p.z - l->down});
        above.push_back({p.x, p.y, p.z + l->up});
        for (auto &q : l->ground) ground.push_back({q.x - origin.x, q.y - origin.y, q.z - origin.z});
        for (auto &q : l->roof) above.push_back({q.x - origin.x, q.y - origin.y, q.z - origin.z});
    }
    if (ground.empty()) for (int i : mine) { const Vec p = lobes[i].at - origin; ground.push_back({p.x, p.y, p.z - std::max(lobes[i].down, LEDGE)}); }

    auto draw = [&] {   // the outline: what any station sees, and the way between them
        for (int j = 0; j < side.ny; j++) for (int i = 0; i < side.nx; i++) {
            double v = 1e9;
            for (int k : mine) { const Lobe &l = lobes[k]; const double x = side.x(i) + origin.x - l.at.x, y = side.y(j) + origin.y - l.at.y; v = std::min(v, hypot(x, y) - l.radius(atan2(y, x))); }
            side(i, j) = (float)v;
        }
        for (auto *l : inside) {
            const Spot &a = spots.at(l->from), &b = spots.at(l->to);
            const Vec d = b.at - a.at, n = Vec(d.y, -d.x) * (1 / std::max(0.01, flat(d)));
            auto across = [&](const Spot &s, double sign) { double m = 0.5; for (auto &e : s.sides) m = std::max(m, sign * dot(e, n)); return m; };
            const Vec quad[4] = {a.at - origin + n * across(a, 1), b.at - origin + n * across(b, 1), b.at - origin - n * across(b, -1), a.at - origin - n * across(a, -1)};
            for (int j = 0; j < side.ny; j++) for (int i = 0; i < side.nx; i++) side(i, j) = std::min(side(i, j), (float)toPolygon(side.x(i), side.y(j), quad, 4));
        }
        const float round_ = (float)clamp(0.35 * typical, 0.3, 3);   // no blades of rock between two views of one wall
        side.distances();
        for (float &v : side.v) v -= round_;
        side.distances();
        for (float &v : side.v) v += round_;
        side.blur();
    };
    auto corners = [&] {
        corner = roominess(side);
        for (size_t n = 0; n < corner.v.size(); n++) corner.v[n] = (float)std::max(0.15, std::min(0.75 * corner.v[n], 0.5 * std::max(0.3, (double)roof.v[n] - floor.v[n])));
        corner.blur();
    };
    // Lines of sight and measured points on the wall lie between floor and roof.
    auto fit = [&] {
        surface(floor, ground); surface(roof, above);
        for (int turn = 0; turn < 4; turn++) {
            const size_t before = ground.size() + above.size();
            auto test = [&](const Vec &q, double gap) {
                if (floor.at(q.x, q.y) > q.z - 0.6 * gap) ground.push_back({q.x, q.y, q.z - gap});
                if (roof.at(q.x, q.y) < q.z + 0.6 * gap) above.push_back({q.x, q.y, q.z + gap});
            };
            auto line = [&](const Vec &a, const Vec &b, double end) { const double len = norm(b - a); for (double s = 1; s < len * end; s += 1) test(a + (b - a) * (s / len), 0.3); };
            for (int i : mine) for (auto &p : lobes[i].wall) { line(lobes[i].at - origin, p - origin, 0.85); test(p - origin, 0.4); }
            for (auto *l : inside) line(l->a - origin, l->b - origin, 1);
            if (ground.size() + above.size() == before) break;
            surface(floor, ground); surface(roof, above);
        }
        for (size_t n = 0; n < roof.v.size(); n++) roof.v[n] = std::max(roof.v[n], floor.v[n] + 0.4f);
    };
    draw(); fit(); corners();
    // The wall leans in towards floor and roof: outside of a measured point it has to be a little further away.
    for (int i : mine) {
        Lobe &l = lobes[i];
        for (auto &p : l.wall) {
            const Vec q = p - origin;
            const double f = floor.at(q.x, q.y), r = roof.at(q.x, q.y), middle = f + 0.45 * (r - f), h = q.z < middle ? middle - f : r - middle, b = corner.at(q.x, q.y), c = std::min(h, 2.5 * b), n = q.z < middle ? FLOOR : ROOF;
            const double e = clamp(1 + (fabs(q.z - middle) - h) / c, 0, 0.95), more = b * (1 - pow(1 - pow(e, n), 1 / n)), d = atan2(p.y - l.at.y, p.x - l.at.x), far_ = flat(p - l.at);
            for (auto &w : l.line) if (fabs(remainder(w.first - d, 2 * M_PI)) < 0.05 && fabs(w.second - far_) < 0.02) w.second += std::min(more, 1.0);
        }
        l.join();
    }
    draw(); corners();
    out->x0 = side.x0; out->y0 = side.y0; out->step = side.step; out->nx = side.nx; out->ny = side.ny;
    out->outline = side.v; out->floor = floor.v; out->roof = roof.v; out->corner = corner.v;
    for (int i : mine) for (auto *v : {&lobes[i].wall, &lobes[i].ground, &lobes[i].roof}) for (auto &p : *v) out->marks.push_back(p - origin);
    out->bound();
    return out;
}

void Hall::bound()
{
    const size_t layer = (size_t)nx * ny;
    lo = Vec(1e18, 1e18, 1e18); hi = Vec(-1e18, -1e18, -1e18);
    double sum = 0, n = 0;
    for (size_t i = 0; i < outline.size(); i++) if (outline[i] < 0.5) {
        const size_t c = i % layer;
        const double x = x0 + c % nx * step, y = y0 + c / nx * step;
        lo = Vec(std::min(lo.x, x), std::min(lo.y, y), std::min(lo.z, (double)floor[c])); hi = Vec(std::max(hi.x, x), std::max(hi.y, y), std::max(hi.z, (double)roof[c]));
        if (outline[i] < 0) { sum += corner[c]; n++; }
    }
    size = n ? sum / n / 0.75 : 0.5;
}

// The high space that these shots reach (or the deep one, with sign -1): a roof through their ends, walls around all of them that come
// nearer to each other further up.
static std::shared_ptr<Hall> makeGallery(const std::vector<Ray> &rays, int sign, const std::map<long, Spot> &spots, const std::map<long, double> &room, const Hall *below, const Vec &hallAt, const Vec &origin, const Vec &along)
{
    std::shared_ptr<Hall> out(new Hall);
    double base = 1e18, top = -1e18, tall = 0, most = 1e9;
    Vec lo(1e18, 1e18), hi(-1e18, -1e18);
    for (auto &r : rays) {
        base = std::min(base, sign * (r.from.z - origin.z)); top = std::max(top, sign * (r.to.z - origin.z));
        tall = std::max(tall, fabs(r.to.z - r.from.z));
        most = std::min(most, room.at(r.station));
        for (const Vec &p : {r.from - origin, r.to - origin}) { lo = Vec(std::min(lo.x, p.x), std::min(lo.y, p.y)); hi = Vec(std::max(hi.x, p.x), std::max(hi.y, p.y)); }
    }
    // A single shot: at its base a fifth as wide as it is high, at its end a third of that. It is not wider than the room it leaves, only longer along the
    // passage. Nobody measured it, so the largest do not grow on.
    const bool lone = rays.size() == 1;
    const double full = clamp(tall / 10, sign > 0 ? 0.75 : 1, 3.6);
    const double wide = lone ? std::min(full, std::max(0.75, most)) : std::min(clamp(0.3 * sqrt(tall), 0.8, 2.4), std::max(1.0, most)), narrow = std::max(0.5, (lone ? 1.0 / 3 : 0.8) * wide);
    const double longer = lone ? std::min(2.5, full / wide) : 1.5;
    lo = lo - Vec(longer * wide + 3, longer * wide + 3); hi = hi + Vec(longer * wide + 3, longer * wide + 3);
    Raster side, end, start;
    side.lay(lo, hi, clamp(sqrt((hi.x - lo.x) * (hi.y - lo.y)) / 60, 0.2, 1));
    end = start = side;
    out->nz = std::max(2, (int)ceil((top - base) / std::max(0.5, (top - base) / 60)) + 1);
    out->dz = (top - base) / (out->nz - 1);
    out->z0 = sign > 0 ? base : -top;
    // Shots that end within 20 m of each other have one space between them; those further along the same gallery are joined to it.
    const size_t n = rays.size();
    std::vector<std::vector<size_t>> parts;
    for (size_t i = 0; i < n; i++) parts.push_back({i});
    auto apart = [&](size_t a, size_t b) { return flat(rays[a].to - rays[b].to); };
    for (;;) {
        double least = 20;
        size_t x = 0, y = 0;
        for (size_t a = 0; a < parts.size(); a++) for (size_t b = 0; b < a; b++) {
            double most_ = 0;
            for (size_t i : parts[a]) for (size_t j : parts[b]) most_ = std::max(most_, apart(i, j));
            if (most_ < least) { least = most_; x = a; y = b; }
        }
        if (least >= 20) break;
        parts[y].insert(parts[y].end(), parts[x].begin(), parts[x].end());
        parts.erase(parts.begin() + x);
    }
    std::vector<std::pair<size_t, size_t>> links;
    for (size_t a = 0; a < parts.size(); a++) for (size_t b = 0; b < a; b++) {
        std::pair<size_t, size_t> best;
        double least = 1e9;
        for (size_t i : parts[a]) for (size_t j : parts[b]) if (apart(i, j) < least) { least = apart(i, j); best = {i, j}; }
        if (least < 8) links.push_back(best);
    }
    // A shot that ended far below the end of another one near by met the wall, not the roof.
    std::vector<size_t> order, over(n);
    for (size_t i = 0; i < n; i++) {
        order.push_back(i);
        over[i] = i;
        double least = 1e9;
        for (size_t j = 0; j < n; j++) { const double h = sign * (rays[j].to.z - rays[i].to.z), d = apart(i, j); if (h > 1 && d < std::min(0.4 * h + 1, 7.0) && d < least) { least = d; over[i] = j; } }
    }
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return sign * rays[a].to.z > sign * rays[b].to.z; });
    out->outline.resize(side.v.size() * out->nz);
    for (int k = 0; k < out->nz; k++) {
        const double z = base + k * out->dz;   // upwards for a gallery, downwards for a pit
        std::vector<Vec> p(n), high(n);   // where the shot is at this height, and where it will be: the walls of a gallery stand upright, they do not lean out like the shots
        std::vector<double> w(n);
        for (size_t i : order) {   // the highest first
            const double a = sign * (rays[i].from.z - origin.z), b = sign * (rays[i].to.z - origin.z), u = clamp((z - a) / std::max(0.01, b - a), 0, 1), least = over[i] == i ? narrow : 0.3;
            p[i] = rays[i].from - origin + (rays[i].to - rays[i].from) * u;
            high[i] = rays[i].from - origin + (rays[i].to - rays[i].from) * (n > 1 ? std::min(1.0, 3 * u) : u);
            const double inside = lone ? std::min(0.5, (sign > 0 ? spots.at(rays[i].station).up : spots.at(rays[i].station).down) / std::max(0.01, b - a)) : 0;   // in the room it is as wide as where it leaves it
            w[i] = least + (wide - least) * pow(1 - clamp((u - inside) / (1 - inside), 0, 1), lone ? 1.0 : 1.3);
            if (lone && sign < 0) {   // whoever measured down a pit stood at its edge
                const Vec d = rays[i].to - rays[i].from;
                p[i] = high[i] = p[i] + (flat(d) > 0.3 ? Vec(d.x, d.y) * (1 / flat(d)) : along) * (0.8 * wide * (1 - u));
            }
            const size_t j = over[i];
            if (z <= b || j == i) continue;
            const double c = sign * (rays[j].to.z - origin.z), f = clamp((z - b) / std::max(0.01, c - b), 0, 1);   // above a wall that was hit the space closes in on what is higher
            p[i] = p[i] + (p[j] - p[i]) * f; high[i] = high[i] + (high[j] - high[i]) * f; w[i] += (w[j] - w[i]) * f;
        }
        auto ring = [&](std::vector<Vec> &q, size_t i) { for (const Vec &at : {p[i], high[i]}) for (int m = 0; m < 10; m++) q.push_back(at + along * (longer * w[i] * cos(m * M_PI / 5)) + Vec(-along.y, along.x) * (w[i] * sin(m * M_PI / 5))); };   // chimneys follow a joint in the rock
        std::vector<std::vector<Vec>> pieces;
        for (auto &part : parts) { std::vector<Vec> q; for (size_t i : part) ring(q, i); pieces.push_back(hull(q)); }
        for (auto &l : links) { std::vector<Vec> q; ring(q, l.first); ring(q, l.second); pieces.push_back(hull(q)); }
        for (int j = 0; j < side.ny; j++) for (int i = 0; i < side.nx; i++) {
            double d = 1e9;
            for (auto &q : pieces) d = std::min(d, toPolygon(side.x(i), side.y(j), q.data(), (int)q.size()));
            side(i, j) = (float)d;
        }
        side.blur();
        std::copy(side.v.begin(), side.v.end(), out->outline.begin() + (sign > 0 ? k : out->nz - 1 - k) * side.v.size());
    }
    std::vector<Point> ends;
    for (size_t i = 0; i < n; i++) if (over[i] == i) ends.push_back({rays[i].to.x - origin.x, rays[i].to.y - origin.y, rays[i].to.z - origin.z});
    surface(end, ends);
    for (int j = 0; j < start.ny; j++) for (int i = 0; i < start.nx; i++) {   // it begins inside of the hall or passage
        double z = 1e18, near_ = 1e18;
        for (auto &r : rays) {
            const double d = hypot(r.from.x - origin.x - start.x(i), r.from.y - origin.y - start.y(j)), own = sign > 0 ? spots.at(r.station).down : spots.at(r.station).up;
            if (d < near_) { near_ = d; z = r.from.z - origin.z - sign * std::min(own, below ? 1.5 : 0.3); }
        }
        if (below) { const Vec q = Vec(start.x(i), start.y(j)) + origin - hallAt; const double h = (sign > 0 ? below->floorAt(q) : below->roofAt(q)) + hallAt.z - origin.z; z = sign > 0 ? std::max(h, z) : std::min(h, z); }
        start(i, j) = (float)z;
    }
    out->x0 = side.x0; out->y0 = side.y0; out->step = side.step; out->nx = side.nx; out->ny = side.ny;
    out->floor = sign > 0 ? start.v : end.v; out->roof = sign > 0 ? end.v : start.v;
    out->corner.assign(side.v.size(), (float)(0.9 * narrow));
    for (auto &r : rays) out->marks.push_back(r.to - origin);
    out->bound();
    return out;
}

// ---- ledges ----

// A stack of blocks, each a box with round edges, turned a little against the next and larger further down. Every block holds the upright line
// through the station, so in any section through it the ground stands on the floor.
static double blockValue(const Tube &t, const Vec &q)
{
    static const double turned[] = {0.15, -0.4, 0.35, -0.2, 0.5}, larger[] = {1, 1.12, 0.95, 1.08, 1};
    const Vec w = q - t.a, d = t.right;
    const int n = std::max(1, (int)ceil(t.da[1] / 4.5));
    double v = 1e9;
    for (int i = 0; i < n; i++) {
        const double from = t.da[1] * i / n, to = t.da[1] * (i + 1) / n, size = t.da[0], c = cos(turned[i % 5]), s = sin(turned[i % 5]);
        const double near_ = 0.8 * size + 0.07 * from, far_ = (1.2 * size + 0.26 * from) * larger[i % 5], half = (size + 0.17 * from) * larger[(i + 2) % 5], r = std::min(0.35, 0.3 * size);
        const double x = w.x * d.x + w.y * d.y, y = w.x * d.y - w.y * d.x, x1 = x * c + y * s, y1 = y * c - x * s, bottom = to + (i + 1 < n ? 1 : 0);
        const Vec e(fabs(x1 - (far_ - near_) / 2) - (far_ + near_) / 2 + r, fabs(y1) - half + r, fabs(-w.z - (from + bottom) / 2) - (bottom - from) / 2 + r);
        const double b = norm(Vec(std::max(e.x, 0.0), std::max(e.y, 0.0), std::max(e.z, 0.0))) + std::min(0.0, std::max(e.x, std::max(e.y, e.z))) - r;
        const double k = 0.3, h = std::max(k - fabs(v - b), 0.0) / k;
        v = std::min(v, b) - h * h * k / 4;
    }
    return v;
}
double ledgeValue(const Tube &t, const Vec &q)   // negative in the rock
{
    if (t.block) return blockValue(t, q);
    const Vec d(t.b.x - t.a.x, t.b.y - t.a.y);
    const double len = norm(d), up = t.a.z - q.z;
    const Vec dir = len > 0.01 ? d * (1 / len) : Vec(1, 0), w(q.x - t.a.x, q.y - t.a.y);
    const double s = dot(w, dir), u = len > 0.01 ? clamp(s / len, 0, 1) : 0, y = w.x * dir.y - w.y * dir.x;
    const double deep = t.da[2] * up;             // from the measured surface into the rock
    const double thick = t.da[1] + (t.db[1] - t.da[1]) * u, e = clamp(deep / thick, 0, 1);
    // A step gets wider towards the ground, the underside of a ledge is round.
    const double half = (t.da[0] + (t.db[0] - t.da[0]) * u) * (t.da[3] > 0 ? 1 : sqrt(1 - 0.8 * e * e)) + t.da[3] * std::max(0.0, deep), k = 0.25;
    double v = std::max(hypot(y, s < 0 ? s : 0) - half, s - len - half);
    for (double w : {-deep, (deep - thick) * 0.8}) { const double h = std::max(k - fabs(v - w), 0.0) / k; v = std::max(v, w) + h * h * k / 4; }
    return v;
}

// The shape while it is being built: tubes with their boxes. Negative where it is open.
struct Solid {
    std::vector<Tube> &tubes;
    std::vector<std::pair<Vec, Vec>> boxes;
    Solid(std::vector<Tube> &t) : tubes(t) { for (auto &x : t) boxes.push_back(x.box()); }
    void add(const Tube &t) { tubes.push_back(t); boxes.push_back(t.box()); }
    double operator()(const Vec &q) const
    {
        double v = 1e9, solid = 1e9;
        for (size_t i = 0; i < tubes.size(); i++) {
            const Vec &lo = boxes[i].first, &hi = boxes[i].second;
            if (q.x < lo.x || q.y < lo.y || q.z < lo.z - 0.5 || q.x > hi.x || q.y > hi.y || q.z > hi.z + 0.5) continue;
            double &w = tubes[i].rock ? solid : v;
            w = std::min(w, tubeValue(tubes[i], q));
        }
        return std::max(v, -solid);
    }
};

// Ground under every station, and rock over those where U ends below the roof. first: not after the passages were bent.
static void makeGround(Scene &sc, std::map<long, Spot> &spots, Solid &value, bool first)
{
    // Somebody went along every shot, so no rock may close one.
    auto closes = [&](const Tube &t, const Vec &here) {
        const auto b = t.box();
        for (auto &l : sc.legs) {
            if (std::max(l.a.x, l.b.x) < b.first.x - 0.3 || std::min(l.a.x, l.b.x) > b.second.x + 0.3 || std::max(l.a.y, l.b.y) < b.first.y - 0.3 || std::min(l.a.y, l.b.y) > b.second.y + 0.3 || std::max(l.a.z, l.b.z) < b.first.z - 0.3 || std::min(l.a.z, l.b.z) > b.second.z + 0.3) continue;
            const double len = norm(l.b - l.a), a = spots[l.from].down, e = spots[l.to].down;
            for (double d = 0; d < len; d += 0.2) if (norm(l.a + (l.b - l.a) * (d / len) - here) > 0.3 && ledgeValue(t, l.a + (l.b - l.a) * (d / len)) < std::min(0.3, 0.7 * (a + (e - a) * d / len) - 0.05)) return true;   // nearer to the floor where the station is on it, and at the edge the shot leaves over the edge
        }
        return false;
    };
    // Everybody stood on something: rock under a station where the passage goes on further down, and over it where U ends below the roof.
    auto inBox = [](const std::pair<Vec, Vec> &b, const Vec &p) { return p.x > b.first.x && p.y > b.first.y && p.z > b.first.z && p.x < b.second.x && p.y < b.second.y && p.z < b.second.z; };
    auto blocked = [&](const Tube &t) {
        const auto b = t.box();
        double n = 0;
        auto line = [&](const Vec &a, const Vec &e, bool leg) {
            if (std::max(a.x, e.x) < b.first.x || std::min(a.x, e.x) > b.second.x || std::max(a.y, e.y) < b.first.y || std::min(a.y, e.y) > b.second.y || std::max(a.z, e.z) < b.first.z || std::min(a.z, e.z) > b.second.z) return;
            const double len = norm(e - a);
            for (double d = 0; d < len; d += 0.3) if (ledgeValue(t, a + (e - a) * (d / len)) < -0.05) { n += leg ? 10 : 1; break; }
        };
        for (auto &l : sc.legs) line(l.a, l.b, true);
        for (auto &o : spots) if (!o.second.legs.empty()) for (double z : {-0.8, 0.2, 1.0}) if (z < o.second.up && -z < o.second.down && ledgeValue(t, o.second.at + Vec(0, 0, z)) < -0.05) { n += 2; break; }
        for (auto &c : sc.cuts) for (int i = 0; i < 4; i++) if (c.has[i] && ledgeValue(t, i == 0 ? c.left : i == 1 ? c.right : i == 2 ? c.up : c.down + Vec(0, 0, 0.3)) < -0.1) n += i < 3 ? 1 : 0.2;
        for (auto &s : sc.splays) { line(s.a, s.b + (s.a - s.b) * (0.3 / std::max(0.3, norm(s.b - s.a))), false); if (inBox(b, s.b) && ledgeValue(t, s.b) < -0.15) n += 2; }   // a measured point must not be buried
        return n;
    };
    auto shelf = [&](const Spot &s, double away, int sign, double room_, bool thin, Tube &best) {   // sign 1: under the station, away metres below it; room_: to the ground
        const Vec p = s.at - Vec(0, 0, sign * away);
        double least = 1e9;
        for (double reach : {3.0, 6.0}) for (int k = 0; k < 24 && (reach < 4 || least > 1e8); k++) {   // farther only if nothing else fits
            const Vec d(cos(k * M_PI / 12), sin(k * M_PI / 12));
            double w = 0;
            while (w < 12 && value(p + d * w - Vec(0, 0, sign * 0.3)) < 0) w += 0.25;
            const double most = thin ? 12 : sign < 0 ? 3 : reach > 3 ? reach : std::min(reach, (away + room_) / 3);   // a longer ledge would be a tongue of rock in the air
            for (int form = 0; form < 9; form++) {   // a step where the ground is near; a ledge where the wall is; else blocks from the floor up; wide or narrow
                const bool mound = form < 3, block = form > 5, slim = form == 2 || form == 5;
                const double lip = form % 3 ? 0.35 : 0.7, wide = slim ? 0.6 : 1;
                if (mound ? sign < 0 || thin || room_ >= 2.5 : block ? sign < 0 || thin || room_ < 0.6 || room_ > 40 : w >= most) continue;
                Tube t;
                t.rock = true;
                t.a = p - d * (lip - 0.5 * wide); t.b = p + d * (w + 1);
                t.right = t.ra = t.rb = Vec(d.y, -d.x);
                t.da[0] = (0.5 + 0.3 * lip) * wide; t.db[0] = (0.9 + 0.4 * w) * wide;
                t.da[1] = mound ? room_ + 0.6 : 0.8; t.db[1] = mound ? room_ + 1 : slim && thin ? 1 + 0.3 * w : 1.2 + 1.1 * w;   // as thick at the wall as it is long
                t.da[2] = sign; t.da[3] = mound ? 0.35 : 0;
                if (mound && w > 3) { t.b = p + d; t.db[0] = 1.3 * wide; }
                for (int i = 2; i < 4; i++) t.db[i] = 0;
                if (block) {
                    t.block = true; t.a = t.b = p; t.right = d;
                    t.da[0] = form == 6 ? 1.2 : form == 7 ? 0.85 : 0.5; t.da[1] = room_ + 1 + 0.1 * room_;
                    for (int i = 0; i < 4; i++) { if (i > 1) t.da[i] = 0; t.db[i] = t.da[i]; }
                }
                bool beside = sign < 0 || s.down <= away + 0.7;   // the measured depth stays open next to it
                for (int m = 0; m < 12 && !beside; m++) for (double e = 0.4; e < 3.6 && !beside; e += 0.4) {
                    const Vec q = s.at + Vec(e * cos(m * M_PI / 6), e * sin(m * M_PI / 6), 0.35 - s.down);
                    beside = ledgeValue(t, q) > 0.35 && value(q) < -0.1;
                }
                // Blocks first: a ledge is only for places where they would be in the way.
                const double cost = (mound ? std::min(w, room_) : block ? 1 : sign < 0 || thin ? w : w + 3) + 6 * blocked(t) + 0.3 * (form % 3) + (beside ? 0 : 6);
                if (cost < least && !closes(t, s.at)) { least = cost; best = t; }
            }
        }
        return least;
    };
    for (auto &kv : spots) {
        const Spot &s = kv.second;
        if (s.legs.empty()) continue;
        const double want = groundUnder(s.down);
        if (!s.hangs) {
            double g = 0.05;
            while (g < 60 && value(s.at - Vec(0, 0, g)) < 0.2) g += 0.1;   // a wall this thin would not stay
            // A thin floor over another passage is made thicker, or a grid would tear it.
            const bool open = g > want + 0.7;
            bool thin = false;
            for (double d = 0.2; d < 1.8 && !open; d += 0.2) thin |= value(s.at - Vec(0, 0, g + d)) < 0.3;
            if (open || thin) {
                Tube t;
                const double cost = shelf(s, want, 1, thin ? 9 : g - want, thin, t);
                if (cost > 1e8) { if (open && first) sc.pitches.push_back(kv.first); continue; }   // it would close a shot: the station is over a pitch
                if (!s.hasDown && cost >= 12) continue;   // nobody measured D here, and it would be in the way
                value.add(t);
                if (open && std::find(sc.ledges.begin(), sc.ledges.end(), kv.first) == sc.ledges.end()) sc.ledges.push_back(kv.first);
            }
        }
        if (!first || !s.hasUp || s.up > 4 || s.up < 0.3) continue;
        double g = s.up;
        while (g < 60 && value(s.at + Vec(0, 0, g)) < 0) g += 0.1;
        Tube t;
        if (g > s.up + 1.5 && shelf(s, s.up, -1, 1e9, false, t) < 6) { value.add(t); }
    }
}

// ---- all of it ----

void makeHalls(Scene &sc, const std::vector<long> &hanging)
{
    if (sc.splays.empty()) return;
    sc.spots = std::make_shared<std::map<long, Spot>>();
    std::map<long, Spot> &spots = *sc.spots;
    for (auto &kv : sc.at) spots[kv.first].at = kv.second;
    for (long id : hanging) if (spots.count(id)) spots[id].hangs = true;
    // A size that is only taken from a neighbour must not carry a hall into the next passage.
    const std::set<long> guessed(sc.assumed.begin(), sc.assumed.end());
    std::set<long> measured;
    for (auto &c : sc.cuts) for (int i = 0; i < 4; i++) if (c.known[i]) measured.insert(c.station);
    for (auto &t : sc.tubes) if (t.leg >= 0) for (int end = 0; end < 2; end++) {
        const long id = end ? sc.legs[t.leg].to : sc.legs[t.leg].from;
        if (guessed.count(id) && !measured.count(id)) for (int k = 0; k < 4; k++) { double &d = (end ? t.db : t.da)[k]; d = std::min(d, k == 3 ? LEDGE : 2.0); }
    }
    for (size_t i = 0; i < sc.legs.size(); i++) for (int end = 0; end < 2; end++) {
        Spot &s = spots[end ? sc.legs[i].to : sc.legs[i].from];
        const Tube &t = sc.tubes[i];
        const double *d = end ? t.db : t.da;
        const Vec &r = end ? t.rb : t.ra;
        s.legs.push_back(i);
        s.up = std::max(s.up, d[2]); s.down = std::max(s.down, d[3]);
        s.half = std::max(0.3, std::min(d[0] + d[1], d[2] + d[3]) / 2);
        for (const Vec &e : {r * -std::max(0.0, d[0]), r * std::max(0.0, d[1])}) s.sides.push_back(e);
    }
    for (auto &c : sc.cuts) if (spots.count(c.station)) {
        Spot &s = spots[c.station];
        if (c.known[2]) s.hasUp = true;
        if (c.known[3]) s.hasDown = true;
        s.up = std::max(s.up, c.up.z - s.at.z); s.down = std::max(s.down, s.at.z - c.down.z);
        if (c.has[0]) s.sides.push_back(c.left - s.at);
        if (c.has[1]) s.sides.push_back(c.right - s.at);
    }
    for (auto &s : sc.splays) if (spots.count(s.station)) spots[s.station].shots.push_back(s.b - s.a);

    // What each shot says: where a wall is, floor or roof, or how far a gallery or a pit reaches.
    std::vector<Lobe> lobes;
    std::vector<Ray> high[2];
    std::map<long, double> room;
    for (auto &kv : spots) {
        const Spot &s = kv.second;
        if (s.shots.empty()) continue;
        auto steep = [](const Vec &v) { return fabs(v.z) > STEEP * flat(v); };
        std::vector<Vec> tips = s.shots;
        for (auto &e : s.sides) if (norm(e) > 0.05) tips.push_back(e);
        std::vector<double> away;
        for (auto &v : tips) if (!steep(v) && flat(v) >= 0.05) away.push_back(flat(v));
        std::sort(away.begin(), away.end());
        Lobe l;
        l.station = kv.first; l.at = s.at;
        l.typical = away.empty() ? s.half : (away[(away.size() - 1) / 2] + away[away.size() / 2]) / 2;
        room[kv.first] = std::max(l.typical, s.half);
        double *own[2] = {&l.up, &l.down};
        const double measured[2] = {s.up, s.down};
        for (int k = 0; k < 2; k++) {   // one height serves the whole chamber: a chimney or a pit must not set it
            const double most = std::max(2 * l.typical, 4.0);
            *own[k] = std::max(0.1, measured[k]);
            if (measured[k] <= most) continue;
            *own[k] = k ? LEDGE : std::min(measured[k], std::max(l.typical, 2.0));
            if (k && s.hangs) *own[k] = std::max(l.typical, 2.0);
            high[k].push_back({kv.first, s.at, s.at + Vec(0, 0, k ? -measured[k] : measured[k]), false});
        }
        std::vector<Vec> rest;
        for (auto &v : tips) {
            const int k = v.z < 0;
            const double z = fabs(v.z);
            if ((steep(v) ? z : z / 0.8) > std::max(*own[k], l.typical) && z > 2) high[k].push_back({kv.first, s.at, s.at + v, true});
            else if (steep(v)) (k ? l.ground : l.roof).push_back(s.at + v);
            else if (flat(v) >= 0.05) rest.push_back(v);
        }
        // Where the neighbours on both sides look further, the shot met something on the floor or under the roof.
        for (auto &v : rest) {
            const double d = atan2(v.y, v.x), far_ = flat(v);
            bool left = false, right = false;
            for (auto &o : rest) {
                const double e = remainder(atan2(o.y, o.x) - d, 2 * M_PI);
                if (flat(o) < 1.3 * far_ + 0.3 || fabs(e) > 0.6) continue;
                if (fabs(e) < 0.17) left = right = true;
                (e > 0 ? left : right) = true;
            }
            if (left && right) { if (v.z > 0.3) l.roof.push_back(s.at + v); else l.ground.push_back(s.at + v); }
            else { l.wall.push_back(s.at + v); l.line.push_back({d, far_}); }
        }
        std::sort(l.line.begin(), l.line.end());
        auto gap = [&] { double g = l.line.size() < 2 ? 7 : 0; for (size_t i = 0; i < l.line.size(); i++) g = std::max(g, i + 1 < l.line.size() ? l.line[i + 1].first - l.line[i].first : l.line[0].first + 2 * M_PI - l.line[i].first); return g; };
        const size_t seen = l.line.size();
        if (gap() > 1.2) for (size_t i : s.legs) {   // where the passage goes on there is no wall to measure
            const Vec d = (sc.legs[i].from == kv.first ? sc.legs[i].b - sc.legs[i].a : sc.legs[i].a - sc.legs[i].b);
            if (flat(d) < 0.3) continue;
            double near_ = 7;
            const double a = atan2(d.y, d.x);
            for (size_t j = 0; j < seen; j++) near_ = std::min(near_, fabs(remainder(l.line[j].first - a, 2 * M_PI)));
            if (near_ > 0.5) l.line.push_back({a, std::min(0.6 * flat(d), l.typical)});
        }
        std::sort(l.line.begin(), l.line.end());
        l.all = seen >= 4 && gap() < 2.8;
        if (l.all) { l.join(); lobes.push_back(l); }
    }

    // Stations that see the same space on the same level share a hall.
    std::vector<int> root(lobes.size());
    for (size_t i = 0; i < root.size(); i++) root[i] = (int)i;
    auto top = [&](int i) { while (root[i] != i) i = root[i] = root[root[i]]; return i; };
    struct Pair { double apart; int a, b; };
    std::vector<Pair> pairs;
    std::set<std::pair<int, int>> clash;
    std::set<std::pair<long, long>> linked;
    for (auto &l : sc.legs) { linked.insert({l.from, l.to}); linked.insert({l.to, l.from}); }
    for (int a = 0; a < (int)lobes.size(); a++) for (int b = 0; b < a; b++) {
        const Lobe &p = lobes[a], &q = lobes[b];
        const double d = flat(p.at - q.at);
        if (d > 80) continue;
        const bool leg = linked.count({p.station, q.station}), hangs = spots[p.station].hangs || spots[q.station].hangs;
        const double sight = d < 0.3 ? 1e9 : p.towards(q.at) + q.towards(p.at);
        if (sight < (leg ? 0.7 : 1) * d) continue;
        const double fp = p.at.z - p.down, fq = q.at.z - q.down, rp = p.at.z + p.up, rq = q.at.z + q.up, common = std::min(rp, rq) - std::max(fp, fq);
        if (fabs(fp - fq) > 0.8 * d + 1.5 && !(hangs && common > 1)) { clash.insert({a, b}); continue; }
        if (leg || common > 0.5 * std::min(rp - fp, rq - fq)) pairs.push_back({d, a, b});
    }
    std::stable_sort(pairs.begin(), pairs.end(), [](const Pair &a, const Pair &b) { return a.apart < b.apart; });
    for (auto &p : pairs) {
        const int a = top(p.a), b = top(p.b);
        if (a == b) continue;
        bool good = true;
        for (auto &c : clash) { const int x = top(c.first), y = top(c.second); good &= !((x == a && y == b) || (x == b && y == a)); }
        if (good) root[a] = b;
    }
    std::map<int, std::vector<int>> groups;
    for (int i = 0; i < (int)lobes.size(); i++) groups[top(i)].push_back(i);
    std::map<long, int> hallOf;
    std::vector<Tube> tubes, halls;
    for (auto &g : groups) {
        const Vec origin = lobes[g.second[0]].at;
        halls.push_back(around(makeHall(lobes, g.second, sc, spots, origin), origin));
        for (int i : g.second) hallOf[lobes[i].station] = (int)halls.size() - 1;
    }
    sc.halls = (long)halls.size();

    // Passages: a shot inside of one hall needs none. At the wall of a hall a passage has its own size, not that of the hall.
    for (size_t i = 0; i < sc.legs.size(); i++) {
        Tube t = sc.tubes[i];
        const auto a = hallOf.find(sc.legs[i].from), b = hallOf.find(sc.legs[i].to);
        if (a != hallOf.end() && b != hallOf.end() && a->second == b->second) continue;
        const double grow = 0.25 * norm(t.b - t.a);
        for (int k = 0; k < 4; k++) {
            const double da = t.da[k], db = t.db[k];
            if (a != hallOf.end()) t.da[k] = std::min(da, std::max(db + 0.5 * grow, 0.5));
            if (b != hallOf.end()) t.db[k] = std::min(db, std::max(da + 0.5 * grow, 0.5));
            if (a != hallOf.end() && b != hallOf.end()) { t.da[k] = std::min(da, 1 + grow); t.db[k] = std::min(db, 1 + grow); }
        }
        // Somebody went through, and a passage thinner than the grid would tear.
        const bool steep = fabs(t.b.z - t.a.z) > norm(t.b - t.a) * 0.7;
        for (double *d : {t.da, t.db}) for (int k = 0; k < 4; k++) d[k] = std::max(d[k], k < 3 || steep ? 0.3 : 0.1);   // a line that runs in the wall would be closed by the least relief
        for (double *d : {t.da, t.db}) for (int k = 0; k < 4; k += 2) { const double lack = 0.8 - std::max(0.0, d[k]) - std::max(0.0, d[k + 1]); if (lack > 0) { d[k] = std::max(0.0, d[k]) + (k ? lack : lack / 2); d[k + 1] = std::max(0.0, d[k + 1]) + (k ? 0 : lack / 2); } }
        // Where the survey ends the passage goes on a little.
        auto end = [&](long station, const double *m) { return spots[station].legs.size() > 1 || hallOf.count(station) ? 0.0 : std::min(4.0, 0.5 * std::min(m[0] + m[1], m[2] + m[3])); };
        t.endA = end(sc.legs[i].from, t.da); t.endB = end(sc.legs[i].to, t.db);
        tubes.push_back(t);
    }
    tubes.insert(tubes.end(), halls.begin(), halls.end());

    // Galleries and pits: shots that end near each other belong to one.
    for (int k = 0; k < 2; k++) {
        const std::vector<Ray> &rays = high[k];
        std::vector<int> up(rays.size());
        for (size_t i = 0; i < up.size(); i++) up[i] = (int)i;
        auto first = [&](int i) { while (up[i] != i) i = up[i] = up[up[i]]; return i; };
        for (size_t i = 0; i < rays.size(); i++) for (size_t j = 0; j < i; j++) {
            const Ray &a = rays[i], &b = rays[j];
            const double lo = std::max(std::min(a.from.z, a.to.z), std::min(b.from.z, b.to.z)), hi = std::min(std::max(a.from.z, a.to.z), std::max(b.from.z, b.to.z));
            if (hi - lo < 2) continue;
            const double x = fabs(a.to.z - a.from.z), y = fabs(b.to.z - b.from.z);
            if (flat(a.to - b.to) < (a.station == b.station && std::min(x, y) > 0.5 * std::max(x, y) ? 16 : 8) && fabs(a.from.z - b.from.z) < 10 && flat(a.from - b.from) < 20) up[first((int)i)] = first((int)j);
        }
        std::map<int, std::vector<Ray>> clusters;
        for (size_t i = 0; i < rays.size(); i++) clusters[first((int)i)].push_back(rays[i]);
        for (auto &c : clusters) {
            const Ray &r = c.second[0];
            const auto h = hallOf.find(r.station);
            Vec along(1, 0);
            for (size_t i : spots[r.station].legs) { const Vec d = sc.legs[i].b - sc.legs[i].a; if (flat(d) > 0.3) { along = Vec(d.x, d.y) * (1 / flat(d)); break; } }
            tubes.push_back(around(makeGallery(c.second, k ? -1 : 1, spots, room, h == hallOf.end() ? nullptr : halls[h->second].hall.get(), h == hallOf.end() ? Vec() : halls[h->second].a, r.from, along), r.from));
            std::set<long> who;
            for (auto &q : c.second) who.insert(q.station);
            const double reach = [&] { double m = 0; for (auto &q : c.second) m = std::max(m, fabs(q.to.z - q.from.z)); return m; }();
            Height x{{who.begin(), who.end()}, reach, k == 1, c.second.size() == 1};
            sc.heights.push_back(x);
        }
    }

    // Points that no hall reaches: a side passage that gets narrower.
    Solid value(tubes);
    for (auto &kv : spots) {
        const Spot &s = kv.second;
        if (!s.legs.empty() && value(s.at + Vec(0, 0, 0.3)) > -0.3) {   // whoever measured here had room to be here
            const double lo = -std::min(s.down, 1.2), hi = std::max(lo + 0.6, std::min(s.up, 1.5)), r = std::min(0.45, (hi - lo) / 2);
            Tube t;
            t.round = true;
            t.right = t.ra = t.rb = Vec(1, 0);
            t.a = s.at + Vec(0, 0, lo + r); t.b = s.at + Vec(0, 0, hi - r);
            for (int i = 0; i < 4; i++) t.da[i] = t.db[i] = i ? 0 : r;
            value.add(t);
        }
        std::vector<Vec> ends = s.shots;
        ends.insert(ends.end(), s.sides.begin(), s.sides.end());
        if (s.hasUp) ends.push_back(Vec(0, 0, s.up));
        for (auto &v : ends) {
            const double len = norm(v);
            if (len < 0.05) continue;
            double from = value(s.at + v) < 0.3 ? len : -1;   // where the shot enters what is still rock
            for (double d = std::min(0.4, len / 2); d < len - 0.3; d += 0.4) if (value(s.at + v * (d / len)) > 0.2) { from = std::max(0.0, d - 0.4); break; }
            if (from >= len) continue;
            if (from < 0) { from = len; while (from > 0.1 && value(s.at + v * (from / len)) > 0) from -= 0.1; }
            const double rest = len - from;
            Tube t;
            t.round = true;
            t.right = t.ra = t.rb = Vec(1, 0);
            t.da[0] = std::max(clamp(0.5 * rest, 0.4, clamp(0.8 * s.half, 0.4, 2.5)), std::min(rest / 5, 2.0));
            t.db[0] = std::min(std::max(0.3, 0.5 * t.da[0]), 0.45 * len);
            t.a = s.at + v * (std::max(0.0, from - 0.5 * t.da[0]) / len);
            t.b = s.at + v * (1 - t.db[0] / len);
            for (int i = 1; i < 4; i++) t.da[i] = t.db[i] = 0;
            value.add(t);
        }
    }

    makeGround(sc, spots, value, true);
    for (auto &t : tubes) t.soft = t.rock ? 0 : clamp(0.5 * t.size(), 0.15, 2.5);
    sc.tubes = tubes;
}

void mendGround(Scene &sc)
{
    if (!sc.spots) return;
    Solid value(sc.tubes);
    makeGround(sc, *sc.spots, value, false);
}
