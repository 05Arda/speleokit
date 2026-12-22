// The last step before the surface of a model: space and rock too thin to be real or to show on the grid go, edges become round.
#include <algorithm>
#include <atomic>
#include <math.h>
#include <thread>
#include "shape.h"

typedef std::vector<float> Values;   // 512 for each block, in cells
static const float FAR_ = 4;         // cells: beyond this the distance does not matter

struct Blocks {
    std::vector<int> i, j, k;                  // place of each block
    std::vector<int> next;                     // its six neighbours: -x +x -y +y -z +z; -1: none, rock
    std::map<std::tuple<int, int, int>, int> index;
    size_t size() const { return i.size(); }
    template <class F> void each(F f) const    // blocks do not depend on each other
    {
        const size_t hands = std::min<size_t>(16, std::max(1u, std::thread::hardware_concurrency()));
        std::atomic<size_t> turn(0);
        auto run = [&] { for (size_t b; (b = turn++) < size();) f(b); };
        std::vector<std::thread> threads;
        for (size_t h = 1; h < hands; h++) threads.emplace_back(run);
        run();
        for (auto &t : threads) t.join();
    }
    // The point beside c in block b
    float beside(const Values &v, size_t b, int c, int side, float outside) const
    {
        static const int step[3] = {1, 8, 64};
        const int axis = side >> 1, s = step[axis], at = c / s & 7;
        if (side & 1) { if (at < 7) return v[b * 512 + c + s]; }
        else if (at) return v[b * 512 + c - s];
        const int n = next[b * 6 + side];
        return n < 0 ? outside : v[(size_t)n * 512 + c + (side & 1 ? -7 : 7) * s];
    }
    // f(value, where) for every grid point in a box given in cells
    template <class F> void inside(Values &v, const Vec &lo, const Vec &hi, F f) const
    {
        const int a[3] = {(int)ceil(lo.x), (int)ceil(lo.y), (int)ceil(lo.z)}, e[3] = {(int)floor(hi.x), (int)floor(hi.y), (int)floor(hi.z)};
        for (int bk = a[2] >> 3; bk <= e[2] >> 3; bk++) for (int bj = a[1] >> 3; bj <= e[1] >> 3; bj++) for (int bi = a[0] >> 3; bi <= e[0] >> 3; bi++) {
            auto it = index.find(std::make_tuple(bi, bj, bk));
            if (it == index.end()) continue;
            float *p = &v[(size_t)it->second * 512];
            for (int z = std::max(a[2], bk * 8); z <= std::min(e[2], bk * 8 + 7); z++) for (int y = std::max(a[1], bj * 8); y <= std::min(e[1], bj * 8 + 7); y++) for (int x = std::max(a[0], bi * 8); x <= std::min(e[0], bi * 8 + 7); x++)
                f(p[(x & 7) | (y & 7) << 3 | (z & 7) << 6], Vec(x, y, z));
        }
    }
    double at(const Values &v, const Vec &p) const
    {
        const int x = (int)floor(p.x), y = (int)floor(p.y), z = (int)floor(p.z);
        double sum = 0;
        for (int n = 0; n < 8; n++) {
            const int a = x + (n & 1), b = y + (n >> 1 & 1), c = z + (n >> 2);
            auto it = index.find(std::make_tuple(a >> 3, b >> 3, c >> 3));
            const double w = it == index.end() ? FAR_ : v[(size_t)it->second * 512 + ((a & 7) | (b & 7) << 3 | (c & 7) << 6)];
            sum += w * fabs(1 - (n & 1) - (p.x - x)) * fabs(1 - (n >> 1 & 1) - (p.y - y)) * fabs(1 - (n >> 2) - (p.z - z));
        }
        return sum;
    }
    // Makes the values true distances to the surface where they are 0, up to FAR_ (eikonal equation, solved from the surface outwards)
    void distances(Values &v) const
    {
        Values d(v.size());
        std::vector<char> fixed(v.size());
        each([&](size_t b) { for (int c = 0; c < 512; c++) {
            const float here = v[b * 512 + c];
            double sum = 0;
            for (int axis = 0; axis < 3; axis++) {
                double least = 2;
                for (int side = 2 * axis; side < 2 * axis + 2; side++) { const float n = beside(v, b, c, side, FAR_); if ((n < 0) != (here < 0)) least = std::min(least, (double)here / (here - n)); }
                if (least < 2) sum += 1 / std::max(1e-6, least * least);
            }
            fixed[b * 512 + c] = sum > 0;
            d[b * 512 + c] = sum > 0 ? (float)(1 / sqrt(sum)) : FAR_;
        } });
        Values was;
        for (int turn = 0; turn < 6; turn++) {
            was = d;
            each([&](size_t b) { for (int n = 0; n < 1024; n++) {   // there and back inside the block, the neighbours as they were
                const int c = n < 512 ? n : 1023 - n;
                float &o = d[b * 512 + c];
                if (fixed[b * 512 + c]) continue;
                double a[3];
                for (int axis = 0; axis < 3; axis++) {
                    const int s = axis ? axis == 1 ? 8 : 64 : 1, at = c / s & 7;
                    const float l = at ? d[b * 512 + c - s] : beside(was, b, c, 2 * axis, FAR_), h = at < 7 ? d[b * 512 + c + s] : beside(was, b, c, 2 * axis + 1, FAR_);
                    a[axis] = std::min(l, h);
                }
                std::sort(a, a + 3);
                double x = a[0] + 1;
                if (x > a[1]) {
                    x = (a[0] + a[1] + sqrt(std::max(0.0, 2 - (a[0] - a[1]) * (a[0] - a[1])))) / 2;
                    if (x > a[2]) { const double m = a[0] + a[1] + a[2], q = a[0] * a[0] + a[1] * a[1] + a[2] * a[2] - 1; x = (m + sqrt(std::max(0.0, m * m - 3 * q))) / 3; }
                }
                if (x < o) o = (float)x;
            } });
        }
        each([&](size_t b) { for (int c = 0; c < 512; c++) v[b * 512 + c] = v[b * 512 + c] < 0 ? -d[b * 512 + c] : d[b * 512 + c]; });
    }
    // Takes away what is thinner than 2 * r and rounds what sticks out. sign: 1 for open space, -1 for rock
    void open(Values &v, const Values &r, float sign) const
    {
        Values e(v.size());
        each([&](size_t b) { for (size_t c = b * 512; c < b * 512 + 512; c++) e[c] = sign * v[c] + r[c]; });
        if (sign < 0) { for (float &x : e) x = -x; distances(e); for (float &x : e) x = -x; }   // no block: rock
        else distances(e);
        each([&](size_t b) { for (size_t c = b * 512; c < b * 512 + 512; c++) v[c] = sign * std::max(sign * v[c], e[c] - r[c]); });
    }
    void blur(Values &v, int times) const
    {
        Values was;
        for (int n = 0; n < 3 * times; n++) {
            was.swap(v);
            v.resize(was.size());
            const int axis = n % 3;
            each([&](size_t b) { for (int c = 0; c < 512; c++) v[b * 512 + c] = 0.5f * was[b * 512 + c] + 0.25f * (beside(was, b, c, 2 * axis, FAR_) + beside(was, b, c, 2 * axis + 1, FAR_)); });
        }
    }
};

// Smooths a mesh without shrinking it (Taubin). No point moves farther than most.
void smoothMesh(std::vector<Vec> &p, std::vector<uint32_t> &t, double most)
{
    std::vector<uint32_t> first(p.size() + 1), to(t.size());   // each edge is in two triangles, once in each direction
    for (uint32_t i : t) first[i + 1]++;
    for (size_t i = 0; i < p.size(); i++) first[i + 1] += first[i];
    std::vector<uint32_t> at(first.begin(), first.end() - 1);
    for (size_t i = 0; i < t.size(); i += 3) for (int k = 0; k < 3; k++) to[at[t[i + k]]++] = t[i + (k + 1) % 3];
    const std::vector<Vec> old = p;
    std::vector<Vec> q(p.size());
    for (int turn = 0; turn < 16; turn++) {
        const double by = turn % 2 ? -0.53 : 0.5;
        for (size_t i = 0; i < p.size(); i++) {
            Vec sum;
            for (uint32_t n = first[i]; n < first[i + 1]; n++) sum = sum + p[to[n]];
            const uint32_t n = first[i + 1] - first[i];
            q[i] = n ? p[i] + (sum * (1.0 / n) - p[i]) * by : p[i];
        }
        p.swap(q);
    }
    for (size_t i = 0; i < p.size(); i++) { const Vec d = p[i] - old[i]; const double l = norm(d); if (l > most) p[i] = old[i] + d * (most / l); }
    // Two triangles after each other are a square: cut it along the diagonal that leaves it flatter.
    auto side = [&](uint32_t a, uint32_t b, uint32_t c) { const Vec n = cross(p[b] - p[a], p[c] - p[a]); const double l = norm(n); return l > 0 ? n * (1 / l) : n; };
    for (size_t i = 0; i + 5 < t.size(); i += 6) {
        const uint32_t a = t[i], b = t[i + 1], c = t[i + 2], d = t[i + 5];
        if (t[i + 3] != a || t[i + 4] != c || dot(side(a, b, c), side(a, c, d)) >= dot(side(b, c, d), side(b, d, a))) continue;
        const uint32_t other[6] = {b, c, d, b, d, a};
        std::copy(other, other + 6, t.begin() + i);
    }
}

void Field::soften(const std::vector<Tube> &tubes, const std::vector<std::pair<Vec, Vec>> &lines, const std::vector<Vec> &points)
{
    std::vector<uint64_t> order;
    for (auto &b : blocks) order.push_back(b.first);
    std::sort(order.begin(), order.end());
    Blocks g;
    const int m = (1 << 21) - 1, o = 1 << 20;
    for (uint64_t k : order) {
        g.i.push_back((int)(k >> 42 & m) - o); g.j.push_back((int)(k >> 21 & m) - o); g.k.push_back((int)(k & m) - o);
        g.index[std::make_tuple(g.i.back(), g.j.back(), g.k.back())] = (int)g.i.size() - 1;
    }
    for (size_t b = 0; b < g.size(); b++) for (int s = 0; s < 6; s++) {
        int p[3] = {g.i[b], g.j[b], g.k[b]};
        p[s >> 1] += s & 1 ? 1 : -1;
        auto it = g.index.find(std::make_tuple(p[0], p[1], p[2]));
        g.next.push_back(it == g.index.end() ? -1 : it->second);
    }
    Values v(g.size() * 512);
    for (size_t b = 0; b < g.size(); b++) { const Block &from = blocks[order[b]]; for (int c = 0; c < 512; c++) v[b * 512 + c] = (float)std::min(1e3, std::max(-1e3, from.v[c] / cell)); }
    const double k = 1 / cell;
    std::vector<double> before;
    for (auto &p : points) before.push_back(g.at(v, p * k));
    const Values raw = v;
    g.distances(v);

    // How thin is too thin: 0.8 m, but at least what the grid can show. Less in and near narrow passages, which somebody went through.
    const float usual = (float)std::min(2.0, std::max(0.9, 0.4 * k));
    Values thin(v.size(), usual), narrow(v.size(), 0);
    for (auto &t : tubes) if (!t.hall && !t.rock) {
        double half = 1e9;
        for (int i = 0; i < (t.round ? 1 : 4); i++) half = std::min(half, std::max(0.05, std::min(t.da[i], t.db[i])));
        if (!t.round) half = std::max(half, std::min(std::min(t.da[0] + t.da[1], t.db[0] + t.db[1]), std::min(t.da[2] + t.da[3], t.db[2] + t.db[3])) / 2);
        half *= k;
        if (half > 2.5 * usual) continue;
        const auto box = t.box();
        const Vec by(2 * usual, 2 * usual, 2 * usual);
        g.inside(thin, box.first * k - by, box.second * k + by, [&](float &r, const Vec &p) { r = std::min(r, (float)(0.4 * half + 0.5 * std::max(0.0, tubeValue(t, p * cell) * k))); });
        g.inside(narrow, box.first * k - by, box.second * k + by, [&](float &w, const Vec &p) { w = std::max(w, (float)(smoothStep(2.5, 1, half) * smoothStep(1.5, 0.3, tubeValue(t, p * cell) * k))); });
    }
    for (auto &t : tubes) if (t.rock) { const auto box = t.box(); g.inside(thin, box.first * k, box.second * k, [](float &r, const Vec &) { r = std::min(r, 0.5f); }); }   // the depth beside a ledge
    g.open(v, thin, 1);
    // A shot stays open, and its end stays on the wall. It does not cut into what was rock from the beginning, nor into the ledge beside it.
    std::vector<std::pair<const Tube *, std::pair<Vec, Vec>>> rocks;
    for (auto &t : tubes) if (t.rock) rocks.push_back({&t, t.box()});
    auto beside = [&](const Vec &q) {   // the distance to the nearest ledge, in cells
        double d = 1e9;
        for (auto &t : rocks) if (q.x > t.second.first.x && q.y > t.second.first.y && q.z > t.second.first.z && q.x < t.second.second.x && q.y < t.second.second.y && q.z < t.second.second.z) d = std::min(d, tubeValue(*t.first, q) * k);
        return d;
    };
    auto clear = [&](double most) {
        for (auto &l : lines) {
            const Vec a = l.first * k, d = l.second * k - a;
            const double len = norm(d);
            for (double s = 0; s <= std::max(0.0, len - 0.7 * most); s += 0.5) {
                const Vec p = a + d * (len > 0 ? s / len : 0);
                const double own = std::min(most, std::max(0.4, g.at(thin, p) / 0.4));   // no wider than a crawl was measured
                if (g.at(v, p) < -0.6 * own || g.at(raw, p) > 1) continue;
                const double free = beside(p * cell), r = std::min(own, std::max(0.4, free));
                if (free < -0.4) continue;
                const Vec by(r + 1, r + 1, r + 1);
                g.inside(v, p - by, p + by, [&](float &x, const Vec &q) { const double y = norm(q - p) - r, h = std::max(1 - fabs(x - y), 0.0); x = (float)(std::min((double)x, y) - h * h / 4); });
            }
        }
    };
    clear(1.1);
    Values rock(v.size(), 0.5f);
    g.open(v, rock, -1);
    g.distances(v);
    const Values sharp = v;
    // Smoothing twice, the second time the other way for what is large: walls stay where they are.
    g.blur(v, 2);
    Values twice = v;
    g.blur(twice, 2);
    for (size_t c = 0; c < v.size(); c++) { const float s = 2 * v[c] - twice[c]; v[c] = s + (sharp[c] - s) * narrow[c]; }
    // Measured points that were on the wall stay on it.
    struct Pin { Vec p; double off; };
    std::map<std::tuple<int, int, int>, std::vector<Pin>> pins;
    const double wide = 1.5;
    for (size_t n = 0; n < points.size(); n++) {
        const Vec p = points[n] * k;
        const double now = g.at(v, p);
        if (fabs(before[n]) > 1 || fabs(now) > 2) continue;
        const Vec by(3 * wide, 3 * wide, 3 * wide), lo = p - by, hi = p + by;
        for (int x = (int)floor(lo.x) >> 3; x <= (int)floor(hi.x) >> 3; x++) for (int y = (int)floor(lo.y) >> 3; y <= (int)floor(hi.y) >> 3; y++) for (int z = (int)floor(lo.z) >> 3; z <= (int)floor(hi.z) >> 3; z++) pins[std::make_tuple(x, y, z)].push_back({p, now});
    }
    g.each([&](size_t b) {
        auto it = pins.find(std::make_tuple(g.i[b], g.j[b], g.k[b]));
        if (it == pins.end()) return;
        for (int c = 0; c < 512; c++) {
            const Vec q(g.i[b] * 8 + (c & 7), g.j[b] * 8 + (c >> 3 & 7), g.k[b] * 8 + (c >> 6));
            double off = 0, all = 0;
            for (auto &p : it->second) { const double d = norm(p.p - q); if (d > 3 * wide) continue; const double w = exp(-d * d / (wide * wide)); all += w; off += w * p.off; }
            v[b * 512 + c] -= (float)(off / std::max(1.0, all));
        }
    });
    // The ledges and blocks that stations stand on, which may be thin.
    for (auto &t : tubes) if (t.rock) {
        const auto box = t.box();
        const Vec by(1, 1, 1);
        g.inside(v, box.first * k - by, box.second * k + by, [&](float &x, const Vec &p) { const double y = -tubeValue(t, p * cell) * k, h = std::max(1 - fabs(x - y), 0.0); x = (float)(std::max((double)x, y) + h * h / 4); });
    }
    clear(0.7);
    for (size_t b = 0; b < g.size(); b++) { Block &to = blocks[order[b]]; for (int c = 0; c < 512; c++) to.v[c] = (float)(v[b * 512 + c] * cell); }
}
