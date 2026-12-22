// cuts: which stations are worth a cross section, and why. --cuts auto takes the best of the same list.
#include <algorithm>
#include <math.h>
#include <set>
#include <sstream>
#include "cuts.h"
#include "output.h"

bool facing(const Result &r, long id, double &az)
{
    std::vector<double> in, out;   // halfway between the shot that arrives and the one that turns least from it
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

static double widestGap(std::vector<double> a)   // between directions in degrees
{
    if (a.empty()) return 360;
    std::sort(a.begin(), a.end());
    double most = a[0] + 360 - a.back();
    for (size_t i = 1; i < a.size(); i++) most = std::max(most, a[i] - a[i - 1]);
    return most;
}
static double angle(const Vec &p) { return atan2(p.y, p.x) * 180 / M_PI; }

// Points around the station, seen along azimuth: shots that leave the plane by less than slant (a tangent), and measured dimensions.
static std::vector<Vec> around(const Scene &sc, long station, double azimuth, double slant)
{
    const double t = azimuth * M_PI / 180;
    std::vector<Vec> out;
    for (auto &s : sc.splays) {
        if (s.station != station) continue;
        const Vec d = s.b - s.a, p(d.x * cos(t) - d.y * sin(t), d.z);
        const double off = fabs(d.x * sin(t) + d.y * cos(t));
        if (norm(d) > 0.05 && (off <= slant * norm(p) || off < 0.1)) out.push_back(p);
    }
    return out;
}
static std::vector<Vec> dimensions(const Lrud *l, bool sides)
{
    static const Vec way[] = {Vec(-1, 0), Vec(1, 0), Vec(0, 1), Vec(0, -1)};
    std::vector<Vec> out;
    if (l) for (int i = sides ? 0 : 2; i < 4; i++) if (measuredDim(l->dim[i])) out.push_back(way[i] * std::max(0.02, (double)l->dim[i]));
    return out;
}

// Surveyors who want a section shoot at the walls all around in one plane. It is seldom exactly that of left and right, so the section turns to it.
Plane cutPlane(const Scene &sc, long station, const Lrud *l, double azimuth)
{
    Plane best;
    double most = 0;
    for (double turn : {0.0, 2.5, -2.5, 5.0, -5.0, 7.5, -7.5, 10.0, -10.0, 12.5, -12.5, 15.0, -15.0, 17.5, -17.5, 20.0, -20.0, 22.5, -22.5, 25.0, -25.0, 27.5, -27.5, 30.0, -30.0, 32.5, -32.5, 35.0, -35.0, 37.5, -37.5, 40.0, -40.0}) {
        std::vector<Vec> p = around(sc, station, azimuth + turn, 0.2), own = dimensions(l, fabs(turn) < 13);
        const int shots = (int)p.size();
        if (shots < 8) continue;
        std::set<int> parts;
        for (auto &q : p) parts.insert((int)floor(angle(q) / 30));
        std::sort(p.begin(), p.end(), [](const Vec &a, const Vec &b) { return angle(a) < angle(b); });
        std::vector<Vec> ring;
        for (auto &q : p) if (ring.empty() || angle(q) - angle(ring.back()) > 2.5) ring.push_back(q); else if (norm(q) > norm(ring.back())) ring.back() = q;
        for (auto &d : own) { bool there = false; for (auto &q : p) there |= fabs(remainder(angle(q) - angle(d), 360)) < 25; if (!there) ring.push_back(d); }
        std::vector<double> a;
        for (auto &q : ring) a.push_back(angle(q));
        const double score = 10 * (double)parts.size() + 0.5 * shots - 0.1 * fabs(turn);
        if (parts.size() < 6 || widestGap(a) > 100 || score <= most) continue;
        most = score;
        std::stable_sort(ring.begin(), ring.end(), [](const Vec &a, const Vec &b) { return angle(a) < angle(b); });
        best.azimuth = azimuth + turn;
        best.ring = ring;
        best.shots = shots;
    }
    if (best.ring.empty()) best.azimuth = azimuth;
    const double t = best.azimuth * M_PI / 180;
    best.right = Vec(cos(t), -sin(t));
    best.ahead = Vec(sin(t), cos(t));
    return best;
}

bool shotsEnough(const Scene &sc, long station, const Lrud *l, double azimuth)
{
    std::vector<double> a;
    for (auto &p : around(sc, station, azimuth, 0.7)) a.push_back(angle(p));
    const size_t shots = a.size();
    for (auto &p : dimensions(l, true)) a.push_back(angle(p));
    return shots && a.size() >= 4 && widestGap(a) <= 150;
}

// ---- what the notes say ----

struct Telling { const char *what; double weight; const char *words; };   // a word that ends in * goes on with any letters; words() has taken the accents off
static const Telling telling[] = {
    {"a ledge or balcony", 3, "balkon* teras* cikinti cikintili cikintisi ledge ledges balcon* shelf shelves terrace*"},
    {"a waterfall", 3, "selale* caglayan* waterfall* cascade*"},
    {"formations", 3, "olusum* damlatas* sarkit* dikit* sutun* perde perdeler akmatas* kristal* makarna* traverten* formation* stalag* stalac* stalak* column columns curtain* drapery flowstone* crystal* straw straws gour gours rimstone speleothem*"},
    {"a big rock", 2.5, "kaya* blok* tas taslar tasi moloz* cokuntu* rock rocks boulder* breakdown block blocks"},
    {"a hall or room", 2.5, "oda* salon* galeri* hall halls chamber* room rooms gallery"},
    {"a narrow place", 2, "dar dari darlik daral* takil* takilgec* surunme* narrow* tight squeeze* crawl* constriction*"},
    {"water", 2, "su suya suyu suyun sudan sulu suda gol golu golcuk golet dere deresi akarsu* sifon* water lake lakes pool pools sump* siphon* stream* river*"},
    {"an opening in the roof", 1.5, "baca* bacasi tavanda chimney* aven avens"},
    {"mud or sand", 1, "camur* kum kumlu kumluk cakil* mud muddy sand sandy gravel clay"},
};

static std::vector<std::string> split(const std::string &s) { std::istringstream in(s); std::vector<std::string> w; for (std::string x; in >> x;) w.push_back(x); return w; }

static bool among(const std::string &word, const std::string &list)
{
    for (auto &l : split(list)) if (l.back() == '*' ? !word.compare(0, l.size() - 1, l, 0, l.size() - 1) : word == l) return true;
    return false;
}

static bool denied(const std::vector<std::string> &w, size_t i)   // "su yok", "no water"
{
    return (i + 1 < w.size() && among(w[i + 1], "yok degil gerekmez")) || (i && among(w[i - 1], "no not without"));
}

static bool asksForSection(const std::vector<std::string> &w)
{
    for (size_t i = 0; i < w.size(); i++) {
        if (denied(w, i)) continue;
        if (among(w[i], "kesit kesiti kesitler kesitleri kesitin kesitli enkesit enkesiti xsection xsect")) return true;
        if (!among(w[i], "section sections")) continue;
        if (i && among(w[i - 1], "cross x")) return i < 2 || !among(w[i - 2], "no not without");
        // "a muddy section of the cave" asks for nothing
        const bool part = (i + 1 < w.size() && among(w[i + 1], "of is was with has between from to starts ends")) || (i && among(w[i - 1], "this next last first upper lower long whole narrow muddy wet dry low high steep wide"));
        if (!part) return true;
    }
    return false;
}

static std::string list(const std::vector<std::string> &v) { std::string s; for (auto &x : v) s += (s.empty() ? "" : ", ") + x; return s; }

std::vector<CutPlace> cutPlaces(const Result &r, const Scene &sc, const std::vector<NoteSign> &signs, const std::vector<Item> &sketch, const std::set<long> &drawn)
{
    std::map<long, const Lrud *> full, any;
    for (auto &l : r.lruds) {
        if (l.splay || !sc.at.count(l.station) || !(fabs(l.azimuth) < 1000)) continue;
        bool all = true;
        for (int i = 0; i < 4; i++) all &= measuredDim(l.dim[i]);
        any[l.station] = &l;
        if (all && l.dim[0] + l.dim[1] > 0.2 && l.dim[2] + l.dim[3] > 0.2) full[l.station] = &l;
    }
    std::map<long, std::set<long>> next;
    std::set<long> steep;
    for (auto &l : sc.legs) { next[l.from].insert(l.to); next[l.to].insert(l.from); if (fabs(l.b.z - l.a.z) > 1.7 * hypot(l.b.x - l.a.x, l.b.y - l.a.y)) { steep.insert(l.from); steep.insert(l.to); } }
    auto area = [&](long id) { const float *d = full.at(id)->dim; return (d[0] + d[1]) * (d[2] + d[3]); };
    long largest = 0, smallest = 0;
    for (auto &f : full) { if (!largest || area(f.first) > area(largest)) largest = f.first; if (!smallest || area(f.first) < area(smallest)) smallest = f.first; }
    std::map<long, std::string> notes;
    for (auto &n : r.notes) if (sc.at.count(n.station)) { std::string &t = notes[n.station]; t += (t.empty() ? "" : "; ") + text(n.text); }

    std::vector<CutPlace> list_;
    std::set<long> seen;
    std::vector<long> order;               // as surveyed
    for (auto &s : r.shots) { order.push_back(s.from); order.push_back(s.to); }
    for (auto &kv : sc.at) order.push_back(kv.first);
    for (long id : order) {
        if (!sc.at.count(id) || !seen.insert(id).second) continue;
        CutPlace p;
        p.station = id;
        if (notes.count(id)) p.note = notes[id];
        double az = 0;
        const Lrud *l = full.count(id) ? full[id] : any.count(id) ? any[id] : nullptr;
        if (l) az = l->azimuth; else facing(r, id, az);
        const Plane plane = cutPlane(sc, id, l, az);
        p.how = drawn.count(id) ? "drawn" : plane.shots ? "wall shots" : full.count(id) ? "LRUD" : shotsEnough(sc, id, l, az) ? "wall shots" : "";
        const std::vector<std::string> w = split(wordKey(p.note));
        if (asksForSection(w)) { p.asks = true; p.reasons.push_back("its note asks for a section"); p.score += 10; }
        if (plane.shots) { p.reasons.push_back("the surveyors measured its outline (" + str(plane.shots) + " wall shots in one plane)"); p.score += 3; }
        if (drawn.count(id)) { p.reasons.push_back("the sketch has a section here"); p.score += 3; }
        std::vector<std::string> told, there;
        double first = 0, more = 0;
        for (auto &t : telling) for (size_t i = 0; i < w.size(); i++) if (among(w[i], t.words) && !denied(w, i)) { told.push_back(t.what); if (!first) first = t.weight; else more += t.weight; break; }
        for (auto &s : signs) if (s.station == id) {
            const std::string name = s.sign == "boulders" ? "a big rock" : s.sign == "water" ? "water" : s.sign == "clay" || s.sign == "soil" || s.sign == "gravel" ? "mud or sand" : s.sign == "pit" || s.sign == "bolt" ? "" : "formations";
            if (name.empty() || std::find(told.begin(), told.end(), name) != told.end()) { if (s.fact && !name.empty() && std::find(there.begin(), there.end(), s.sign) == there.end()) there.push_back(s.sign); continue; }
            told.push_back(name);
            if (!first) first = 2; else more += 1;
        }
        if (!told.empty()) { p.reasons.push_back("its note tells of " + list(told)); p.score += first + 0.5 * more; }
        const Vec here(sc.at.at(id).x, sc.at.at(id).y);
        for (auto &i : sketch) {
            const bool thing = (i.kind == "symbol" && i.name != "arrow" && i.name != "entrance" && i.name != "continues" && i.name != "pit" && i.name != "bolt" && i.name != "anchor" && i.name != "draught") || i.kind == "boulder" || i.kind == "water" || i.kind == "area" || i.kind == "stream" || i.kind == "block";
            if (!i.line || !thing) continue;
            double least = 1e9;
            for (auto &q : i.p.size() > 1 && i.kind != "symbol" ? flattened(i.p, i.closed) : i.p) least = std::min(least, norm(q - here));
            const std::string what = i.kind == "symbol" || i.kind == "area" ? i.name : i.kind;
            if (least > CUT_REACH && !(i.closed && insideLines(here, {flattened(i.p, true)}))) continue;
            if (std::find(there.begin(), there.end(), what) == there.end()) there.push_back(what);
        }
        if (!there.empty()) { p.reasons.push_back("sketch or facts have here: " + list(there)); p.score += std::min(3.0, 1 + 0.5 * there.size()); }
        if (full.count(id)) {
            const float *d = full[id]->dim;
            p.width = d[0] + d[1]; p.height = d[2] + d[3];
            const std::string size = " (" + num(p.width, 1) + " m wide, " + num(p.height, 1) + " m high)";
            if (id == largest) { p.reasons.push_back("the largest section of all" + size); p.score += 3; }
            else if (id == smallest && full.size() > 2) { p.reasons.push_back("the smallest of all" + size); p.score += 1.5; }
            if (p.width >= 3 * p.height && p.width > 1.5) { p.reasons.push_back("low and wide" + size); p.score += 1.5; }
            if (p.height >= 3 * p.width && p.height > 1.5) { p.reasons.push_back("high and narrow" + size); p.score += 1.5; }
            std::vector<double> beside;
            for (long n : next[id]) if (full.count(n)) beside.push_back(area(n));
            std::sort(beside.begin(), beside.end());
            if (!beside.empty()) {
                const double times = area(id) / beside[beside.size() / 2];
                if (times >= 4 && id != largest) { p.reasons.push_back("much larger than the stations next to it"); p.score += 1.5; }
                if (times <= 0.25 && id != smallest) { p.reasons.push_back("much smaller than the stations next to it"); p.score += 1; }
            }
        }
        if (next[id].size() > 2) { p.reasons.push_back("passages meet here"); p.score += 1; }
        if (!full.count(id) && !drawn.count(id)) { p.against.push_back(p.how.empty() ? "left, right, up or down is missing: no section possible" : "left, right, up or down is missing; the wall shots stand in"); p.score -= p.how.empty() ? 3 : 0.5; }
        if (steep.count(id)) { p.against.push_back("at a pitch"); p.score -= 2; p.poor = true; }
        if (next[id].size() < 2) { p.against.push_back("at a dead end"); p.score -= 1.5; p.poor = true; }
        list_.push_back(p);
    }

    // One after the other: the value of a place falls beside one that is taken and grows with the distance from all of them.
    Vec lo(1e18, 1e18), hi(-1e18, -1e18);
    for (auto &kv : sc.at) { lo = Vec(std::min(lo.x, kv.second.x), std::min(lo.y, kv.second.y)); hi = Vec(std::max(hi.x, kv.second.x), std::max(hi.y, kv.second.y)); }
    const double across = std::max(1.0, norm(hi - lo));
    std::vector<double> apart(list_.size(), 1e18);
    std::vector<size_t> by(list_.size());
    std::vector<char> taken(list_.size());
    std::vector<CutPlace> out;
    for (size_t n = 0; n < list_.size(); n++) {
        size_t best = list_.size();
        for (size_t i = 0; i < list_.size(); i++) {
            CutPlace &p = list_[i];
            if (taken[i]) continue;
            p.value = (p.asks ? 1000 : 0) + (p.how.empty() ? -100 : 0) + p.score + (n ? 3 * std::min(1.0, apart[i] / (0.3 * across)) - (apart[i] < 0.04 * across && !p.asks ? 3 : 0) : 0);
            if (best == list_.size() || p.value > list_[best].value + 1e-9) best = i;
        }
        CutPlace &p = list_[best];
        taken[best] = 1;
        if (n && apart[best] < 0.04 * across && !p.asks) p.against.push_back("only " + num(apart[best], 0) + " m from " + text(stationName(r, list_[by[best]].station)) + ", which is better");
        out.push_back(p);
        if (!p.how.empty()) for (size_t i = 0; i < list_.size(); i++) { const double d = norm(sc.at.at(list_[i].station) - sc.at.at(p.station)); if (d < apart[i]) { apart[i] = d; by[i] = best; } }
    }
    return out;
}

std::vector<long> autoCuts(const std::vector<CutPlace> &ranked, const Scene &sc, size_t most)
{
    Vec lo(1e18, 1e18), hi(-1e18, -1e18);
    for (auto &kv : sc.at) { lo = Vec(std::min(lo.x, kv.second.x), std::min(lo.y, kv.second.y)); hi = Vec(std::max(hi.x, kv.second.x), std::max(hi.y, kv.second.y)); }
    bool inner = false;   // a section says more inside the passage than at its end, and little in a shaft
    for (auto &p : ranked) inner |= !p.how.empty() && !p.poor;
    std::vector<long> out;
    for (auto &p : ranked) {
        if (p.how.empty() || p.how == "drawn") continue;
        double least = 1e18;
        for (long s : out) least = std::min(least, norm(sc.at.at(s) - sc.at.at(p.station)));
        if (p.asks || (out.size() < most && !(inner && p.poor) && least >= 0.12 * norm(hi - lo))) out.push_back(p.station);
    }
    return out;
}

int quietSigns(Command &c, const Result &r, const Scene &sc, bool notes, std::vector<NoteSign> &out)
{
    const std::vector<Diag> diags = c.out.diags;
    const auto summary = c.out.summary;
    if (const int code = noteSigns(c, r, sc, out, nullptr, notes)) return code;
    c.out.diags = diags;
    c.out.summary = summary;
    return OK;
}

int cmdCuts(Command &c)
{
    if (const int code = mapFacts(c, {"sketch"})) return code;
    CompileOptions co;
    Result r;
    if (const int code = c.compile(co, r)) return code;
    const int comp = (int)c.number("component", 1);
    if (comp < 1 || comp > (int)r.components.size()) return c.fail("There is no component " + c.get("component", "1"), NOT_FOUND);
    if (r.components.size() > 1) c.out.diags.push_back({"info", "", "Only component " + str(comp) + " of " + str((long)r.components.size()) + " is listed (see --component)", 0, 0});
    const Scene sc = makeScene(r, comp, 90, 0);
    std::vector<NoteSign> signs;
    if (const int code = quietSigns(c, r, sc, true, signs)) return code;
    Sketch plan, cuts;
    std::set<long> drawn;
    if (c.has("sketch")) {
        if (const int code = readPlanSketch(c, r, sc, plan)) return code;
        if (const int code = readCutSketch(c, r, sc, cuts)) return code;
        for (auto &i : cuts.items) for (auto &kv : sc.at) if (i.kind == "wall" && text(stationName(r, kv.first)) == i.at) drawn.insert(kv.first);
    }
    const std::vector<CutPlace> ranked = cutPlaces(r, sc, signs, plan.items, drawn);
    auto names = [&](const std::vector<long> &v) { std::string s; for (long id : v) s += (s.empty() ? "" : ",") + text(stationName(r, id)); return quoted(s); };
    Table t{"cuts", {"#rank", "station", "asks", "possible", "#score", "#width", "#height", "note", "reasons", "against"}, {}};
    std::vector<long> asks, cannot;
    long quiet = 0;
    for (auto &p : ranked) {
        if (p.asks) (p.how.empty() ? cannot : asks).push_back(p.station);
        if (p.reasons.empty() && p.note.empty()) { quiet++; continue; }
        std::string why, not_;
        for (auto &x : p.reasons) why += (why.empty() ? "" : "; ") + x;
        for (auto &x : p.against) not_ += (not_.empty() ? "" : "; ") + x;
        t.rows.push_back({str((long)t.rows.size() + 1), stationName(r, p.station), p.asks ? "yes" : "no", p.how.empty() ? "no" : p.how, num(p.score, 1), p.width < 0 ? "" : num(p.width, 1), p.height < 0 ? "" : num(p.height, 1), p.note, why, not_});
    }
    c.out.summary.push_back({"stations", str((long)ranked.size())});
    c.out.summary.push_back({"asked_for_in_notes", names(asks)});
    if (!cannot.empty()) c.out.summary.push_back({"asked_for_but_not_possible", names(cannot)});
    if (!drawn.empty()) c.out.summary.push_back({"drawn_in_sketch", names(std::vector<long>(drawn.begin(), drawn.end()))});
    c.out.summary.push_back({"auto", names(autoCuts(ranked, sc, 4))});
    if (quiet) c.out.diags.push_back({"info", "", str(quiet) + " stations without a note and without anything special are not listed", 0, 0});
    if (!cannot.empty()) c.out.diags.push_back({"info", "", "A section that a note asks for but that is not possible from the measurements can be drawn: view cut STATION in the sketch file", 0, 0});
    c.out.tables.push_back(std::move(t));
    return OK;
}
