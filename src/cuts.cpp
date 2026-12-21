// Cross sections at stations, for every format of the map: estimated from the LRUDs, or drawn in the sketch (view cut STATION).
#include <algorithm>
#include <math.h>
#include <set>
#include "sheet.h"

static const char INK[] = " fill=\"none\" stroke=\"#1a1a1a\" stroke-width=\"";
static bool known(double v) { return v > -9000 && v < 9000; }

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

// The way one looks at a station without LRUDs: halfway between the shot that arrives and the one that turns least from it.
static bool facing(const Result &r, long id, double &az)
{
    std::vector<double> in, out;
    for (auto &s : r.shots) {
        if (s.fixed || !s.from || !s.to || s.from == s.to || (s.from != id && s.to != id) || hypot(s.adj[0], s.adj[1]) < 0.01) continue;
        (s.to == id ? in : out).push_back(atan2(s.adj[0], s.adj[1]) * 180 / M_PI);
    }
    if (in.empty() && out.empty()) { az = 0; return false; }
    if (in.empty() || out.empty()) { az = (in.empty() ? out : in)[0]; return true; }
    double turn = 360;
    for (double o : out) if (fabs(remainder(o - in[0], 360)) < fabs(turn)) turn = remainder(o - in[0], 360);
    az = in[0] + turn / 2;
    return true;
}

// The LRUDs at one station with a smooth line between, cut out of the estimated passage.
static bool estimate(CrossCut &q, const Lrud &l, const Scene &sc)
{
    std::vector<Tube> tubes;
    for (size_t i = 0; i < sc.legs.size(); i++) if (sc.legs[i].from == q.station || sc.legs[i].to == q.station) tubes.push_back(sc.tubes[i]);
    for (size_t i = 0; i < sc.splays.size(); i++) if (sc.splays[i].station == q.station) tubes.push_back(sc.tubes[sc.legs.size() + i]);
    const double size = std::max(l.dim[0] + l.dim[1], l.dim[2] + l.dim[3]);
    const Vec here = sc.at.at(q.station);
    for (Tube &t : tubes) {   // of a long shot only what is near
        const double length = norm(t.b - t.a), part = (2 * size + 4) / std::max(length, 0.01);
        if (t.round || t.room || part >= 1) continue;
        const bool atA = norm(t.a - here) < norm(t.b - here);
        const double f = atA ? part : 1 - part;
        const Vec cut = t.a + (t.b - t.a) * f, side = t.ra + (t.rb - t.ra) * f;
        double d[4];
        for (int i = 0; i < 4; i++) d[i] = t.da[i] + (t.db[i] - t.da[i]) * f;
        (atA ? t.b : t.a) = cut; (atA ? t.rb : t.ra) = side; (atA ? t.endB : t.endA) = 0;
        std::copy(d, d + 4, atA ? t.db : t.da);
    }
    const Vec zeroAt = fieldOrigin(tubes);
    Field f;
    if (!f.build(shifted(tubes, zeroAt * -1), std::min(0.4, std::max(0.03, size / 60)))) return false;
    const Vec p = here - zeroAt;
    for (int i = 0; i < 72; i++) {
        const double t = i * M_PI / 36, step = f.cell / 2;
        const Vec d = q.right * cos(t) + Vec(0, 0, sin(t));
        double e = 0, last = f.exact(p), v = last;
        while (e < 200 && (v = f.exact(p + d * (e + step))) < 0) { e += step; last = v; }
        e = std::max(0.03, e + (v > last ? step * std::min(1.0, std::max(0.0, -last / (v - last))) : 0));
        const Vec x(e * cos(t), e * sin(t));
        q.shape.push_back(x);
        q.l = std::max(q.l, -x.x); q.r = std::max(q.r, x.x); q.down = std::max(q.down, -x.y); q.up = std::max(q.up, x.y);
    }
    return true;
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
    if (want == "none") return OK;
    if (!plan) { if (c.has("cuts") || !drawn.empty()) c.out.diags.push_back({"info", "", "Cross sections are left out: they need the plan, where their places are marked (see --views)", 0, 0}); return OK; }
    const Scene &sc = plan->sc;
    std::map<long, const Lrud *> full;
    std::map<long, std::vector<const Lrud *>> faced;   // more than one where surveys meet
    for (auto &l : r.lruds) {
        if (l.splay || !sc.at.count(l.station) || !(fabs(l.azimuth) < 1000)) continue;
        faced[l.station].push_back(&l);
        bool all = true;
        for (int i = 0; i < 4; i++) all &= known(l.dim[i]);
        if (all && l.dim[0] + l.dim[1] > 0.2 && l.dim[2] + l.dim[3] > 0.2) full[l.station] = &l;
    }
    std::map<long, int> ways;
    std::set<long> steep;
    for (auto &l : sc.legs) { ways[l.from]++; ways[l.to]++; if (fabs(l.b.z - l.a.z) > 1.7 * hypot(l.b.x - l.a.x, l.b.y - l.a.y)) { steep.insert(l.from); steep.insert(l.to); } }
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
        for (long id : order) if ((full.count(id) || drawn.count(id)) && !has(id)) { chosen.push_back(id); asked.insert(id); }
        if (chosen.empty()) c.out.diags.push_back({"info", "", "No cross sections: no station has a complete LRUD (left, right, up and down)", 0, 0});
    }
    else if (want == "auto" || want == "drawn") {
        automatic = true;
        chosen.assign(drawn.begin(), drawn.end());
        const double apart = 0.12 * hypot(plan->hi.x - plan->lo.x, plan->hi.y - plan->lo.y);
        // A section says more inside the passage than at its end, and little in a shaft.
        auto good = [&](long id) { return ways[id] > 1 && !steep.count(id); };
        bool inner = false;
        for (auto &f : full) inner |= good(f.first);
        while (want == "auto" && chosen.size() < 4) {   // the largest, then those farthest from the others
            long best = 0;
            double most = 0;
            for (auto &f : full) {
                if (inner ? !good(f.first) : steep.count(f.first) > 0) continue;
                const float *d = f.second->dim;
                double score = chosen.empty() ? (d[0] + d[1]) * (d[2] + d[3]) : 1e18;
                for (long s : chosen) score = std::min(score, norm(plan->flat(sc.at.at(s)) - plan->flat(sc.at.at(f.first))));
                if (!chosen.empty() && score < apart) continue;
                if (score > most) { most = score; best = f.first; }
            }
            if (!best) break;
            chosen.push_back(best);
        }
    }
    else {
        for (size_t i = 0; i <= want.size();) {
            const size_t e = std::min(want.size(), want.find(',', i));
            const std::string s = want.substr(i, e - i);
            i = e + 1;
            long id = 0;
            for (auto &kv : sc.at) if (name(kv.first) == s) id = kv.first;
            if (!id || (!full.count(id) && !drawn.count(id))) return c.fail("--cuts: " + (id ? "station " + s + " has no complete LRUD (left, right, up and down) and no wall in the sketch (view cut " + s + ")" : "no station " + s), id ? USAGE_ERROR : NOT_FOUND);
            if (!has(id)) chosen.push_back(id);
            asked.insert(id);
        }
        for (long id : drawn) if (!has(id)) extra.push_back(id);
        sorted(extra);
        chosen.insert(chosen.end(), extra.begin(), extra.end());
    }
    oneRow = automatic && drawn.empty() && style != Usual;

    for (long s : chosen) {
        CrossCut q;
        q.station = s;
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
        else if (!q.drawn) az = full[s]->azimuth;
        else if (facing(r, s, az)) c.out.diags.push_back({"info", "", "The section drawn at station " + name(s) + " has no LRUD to say which way it looks; its left and right are taken along the shots there, towards " + num(fmod(az + 720, 360), 0) + " degrees", 0, 0});
        else c.out.diags.push_back({"info", "", "The section drawn at station " + name(s) + " is taken to look north: there is neither an LRUD nor a horizontal shot", 0, 0});
        az *= M_PI / 180;
        q.right = Vec(cos(az), -sin(az));
        if (!q.drawn) { if (!estimate(q, *full[s], sc)) continue; }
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
    for (size_t i = all.size(); i--;) if (!all[i].asked) { all.erase(all.begin() + i); letter(); return true; }
    return false;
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
    for (auto &q : all) sizes.push_back(std::max(q.l + q.r, q.up + q.down));
    std::sort(sizes.begin(), sizes.end());
    const double largest = sizes.back(), middle = sizes[sizes.size() / 2], beside = 2 * side(u);
    auto wrap = [&](double s, double W) {
        const double m = 1000 / s;
        double x = 0, h = 0;
        rows.assign(1, 0);
        high.clear();
        for (size_t i = 0; i < all.size(); i++) {
            const Extent e = extent(all[i], m, u);
            const double w = e.l + e.r + beside;
            if (w > W) return false;
            if (x + w > W) { if (oneRow) return false; rows.push_back(i); high.push_back(h); x = h = 0; }
            x += w;
            h = std::max(h, std::max(e.up + e.down, oneRow ? 0 : 3 * u));
        }
        high.push_back(h);
        height = (style == Bare ? 11 : 16) * u + (rows.size() - 1) * 5 * u;
        for (double v : high) height += v;
        scale = s;
        return height <= most;
    };
    auto place = [&](double s) {
        if (!wrap(s, W)) return false;
        const size_t least = rows.size();
        double w = W;
        while (least > 1 && wrap(s, w * 0.98) && rows.size() == least) w *= 0.98;   // rows of about the same length
        return least == 1 || wrap(s, w);
    };
    if (oneRow) {
        double f = 1;
        for (double t : {1.0, 2.0, 2.5, 4.0, 5.0, 10.0, 20.0}) { f = t; if (largest * (1000 / n) * t >= 16 * u) break; }
        return place(n / f);
    }
    // At the scale of the sheet, larger if that says nothing. Smaller only if somebody fixed that scale, and not below what one can read.
    static const double scales[] = {10, 20, 25, 50, 100, 200, 250, 500, 1000, 2000, 2500, 5000, 10000, 20000, 25000, 50000, 100000};
    const double least = (style == Usual ? 8 : 16) * u;
    double full = 1e9;                         // the smallest one with symbols or texts in it
    for (auto &q : all) for (auto &i : q.items) if (i.kind == "symbol" || i.kind == "text") full = std::min(full, std::max(q.l + q.r, q.up + q.down));
    double s = n;
    for (int i = 16; i >= 0 && scales[i] >= n / 20 && (largest * 1000 / s < least || middle * 1000 / s < 0.55 * least || full * 1000 / s < 15 * u); i--) if (scales[i] < n) s = scales[i];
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
    const double m = 1000 / scale, beside = side(u), wide = std::max(1.0, sqrt(u));
    const bool mixed = count(true) && count(false);   // then an estimate has to look like one
    auto width = [&](double v) { return std::string(INK) + mm(v * wide) + "\""; };
    o.open("cross-sections", tr ? "Enine kesitler" : "Cross sections");
    if (style != Bare) o.rect(x, y, w, height, style == Framed ? width(0.18) : std::string(INK) + "0.25\"");
    if (style == Bare) { if (scale != sheetScale) o.write(x, y + 3 * u, 2.4 * u, "Enine kesitler 1:" + plain(scale)); }
    else if (style == Framed) o.write(x + w / 2, y + 5 * u, 3.4 * u, "ENİNE KESİTLER" + (scale == sheetScale ? std::string() : "  (Ölçek 1:" + plain(scale) + ")"), " text-anchor=\"middle\" font-weight=\"bold\"");
    else o.write(x + 2, y + 5, 3.2, std::string(tr ? "Enine kesitler" : "Cross sections") + (scale == sheetScale ? "" : " 1:" + plain(scale)), " font-weight=\"bold\"");
    const std::string weight = style == Bare ? " text-anchor=\"middle\"" : " text-anchor=\"middle\" font-weight=\"bold\"";
    double floor = y + height - 4 * u, gap = 1e9;
    for (double v : high) floor -= v + 5 * u;
    for (size_t row = 0; row < rows.size(); row++) {
        const size_t from = rows[row], to = row + 1 < rows.size() ? rows[row + 1] : all.size();
        floor += high[row] + 5 * u;            // all of a row on one line
        double sum = 0;
        for (size_t i = from; i < to; i++) { const Extent e = extent(all[i], m, u); sum += (e.l + e.r) + 2 * beside; }
        gap = std::min(gap, (w - sum) / (to - from));
        double at = x + gap / 2 + beside;
        for (size_t n = from; n < to; n++) {
            const CrossCut &q = all[n];
            const Extent e = extent(q, m, u);
            const double cx = at + e.l, cy = floor - e.down, mid = cy - (e.up - e.down) / 2, off = std::max(3.4 * u, 2 * u + (byStation ? textWidth(q.name + "'", 2.8 * u) / 2 : 0));
            auto page = [&](const Line &l) { Line r; for (auto &p : l) r.push_back(Vec(cx + p.x * m, cy - p.y * m)); return r; };
            std::vector<Line> closed;
            if (!q.shape.empty()) closed.push_back(flattened(page(q.shape), true));
            for (auto &i : q.items) if (i.kind == "wall" && i.closed) closed.push_back(flattened(page(i.p), true));
            if (!q.shape.empty()) o.add("<path d=\"" + curve(page(q.shape), true) + "\"" + (mixed ? width(0.3) + " stroke-dasharray=\"1.2 0.8\"" : style == Usual ? std::string(" fill=\"#f1ede3\" stroke=\"#1a1a1a\" stroke-width=\"0.5\"") : width(style == Bare ? 0.6 : 0.45)) + " stroke-linejoin=\"round\"/>");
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
                else o.add("<path d=\"" + curve(l, i.closed) + "\"" + width(i.kind == "line" ? 0.22 : style == Bare ? 0.6 : 0.5) + (i.kind == "presumed" ? " stroke-dasharray=\"2 1.2\"" : "") + " stroke-linecap=\"round\" stroke-linejoin=\"round\"/>");
                if (i.kind != "wall") used.insert(i.kind);
            }
            for (auto &i : q.items) if (i.kind == "symbol") for (auto &p : page(i.p)) { signs.place(o, i.name, p.x, p.y, i.size > 0 ? i.size : 3 * u, i.turn); used.insert("symbol " + i.name); }
            for (auto &i : q.items) if (i.kind == "text") { const Line p = page(i.p); o.write(p[0].x, p[0].y, 2.2 * u, i.words, " text-anchor=\"middle\""); }
            o.write(at - off, mid + u, 2.8 * u, q.name, weight);
            o.write(cx + e.r + off, mid + u, 2.8 * u, q.name + "'", weight);
            at += (e.l + e.r) + 2 * beside + gap;
        }
    }
    o.close();
}

void CrossCuts::marks(Svg &o, const View &v, const std::function<Vec(const Vec &)> &on, double u, const std::vector<Line> &walls, std::vector<Vec> &ink, std::vector<Box> &taken)
{
    if (all.empty()) return;
    const double k = on(Vec(1, 0)).x - on(Vec(0, 0)).x;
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
            const Vec f = p + dir * (s * (edge - 1.2 * u)), t = p + dir * (s * (edge + 3.2 * u + more)), n = p + dir * (s * (edge + 5.2 * u + more));
            o.line(f.x, f.y, t.x, t.y, " stroke=\"#1a1a1a\" stroke-width=\"" + mm(0.4 * u) + "\"");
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
        for (auto &a : list) strokes(a.p + a.dir * (a.edge - 1.2 * u), a.p + a.dir * (a.edge + 1.2 * u));   // these are drawn in any case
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
        for (auto &a : list) { const Vec f = a.p + a.dir * (a.edge - 1.2 * u), t = a.p + a.dir * (a.edge + 1.2 * u + a.length); o.line(f.x, f.y, t.x, t.y, " stroke=\"#1a1a1a\" stroke-width=\"" + mm(0.4 * u) + "\""); }
        for (size_t i = 0; i < all.size(); i++) if (!named[i]) hidden.push_back(i);
    }
    o.close();
}

void CrossCuts::report(Command &c, const Result &r, double sheetScale) const
{
    if (all.empty()) return;
    std::string names, lists[2], unmarked;
    for (auto &q : all) {
        const std::string s = text(stationName(r, q.station));
        names += (names.empty() ? "" : ", ") + (byStation ? s : q.name + "=" + s);
        lists[q.drawn] += (lists[q.drawn].empty() ? "" : ", ") + s;
    }
    for (size_t i : hidden) unmarked += (unmarked.empty() ? "" : ", ") + all[i].name;
    c.out.summary.push_back({"cross_sections", quoted(names)});
    if (!lists[1].empty()) c.out.summary.push_back({"cross_sections_from_sketch", quoted(lists[1])});
    if (!lists[0].empty()) c.out.summary.push_back({"cross_sections_estimated_from_lrud", quoted(lists[0])});
    if (scale != sheetScale) c.out.summary.push_back({"cross_section_scale", quoted("1:" + plain(scale))});
    if (!unmarked.empty()) c.out.diags.push_back({"info", "", "No room on the plan for the names of the cross sections " + unmarked + "; only their places are marked. A larger scale or page, or fewer --cuts, would show them", 0, 0});
}
