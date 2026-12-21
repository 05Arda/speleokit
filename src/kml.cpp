// export kml: the cave on the satellite picture of Google Earth. The file is in WGS 84, whatever the project uses.
#include <algorithm>
#include <math.h>
#include <set>
#include <string.h>
#include "output.h"
#include "sheet.h"

namespace {

const double A = 6378137, F = 1 / 298.257223563, E2 = F * (2 - F), RAD = M_PI / 180;   // WGS 84
const double UNSET = 1e-12;   // declination in degrees: marks compass readings that nobody corrected

struct Globe { double lat = 0, lon = 0; };

Vec earth(double lat, double lon, double h)   // geocentric
{
    const double s = sin(lat * RAD), k = cos(lat * RAD), n = A / sqrt(1 - E2 * s * s);
    return Vec((n + h) * k * cos(lon * RAD), (n + h) * k * sin(lon * RAD), (n * (1 - E2) + h) * s);
}

Globe geodetic(const Vec &p)
{
    const double r = hypot(p.x, p.y);
    double lat = atan2(p.z, r * (1 - E2));
    for (int i = 0; i < 6; i++) { const double s = sin(lat); lat = atan2(p.z + E2 * A / sqrt(1 - E2 * s * s) * s, r); }
    return {lat / RAD, atan2(p.y, p.x) / RAD};
}

// From survey coordinates to the globe.
struct Placing {
    bool utm = false;
    int zone = 0, datum = 0;
    Vec anchor;              // in survey coordinates; the rest for a plane that touches the ellipsoid there
    Place at;
    double turn = 0;         // from grid to true north, degrees
    bool find(const Vec &p, Globe &g) const
    {
        if (utm) return utmToLatLon(p.x, p.y, zone, datum, g.lat, g.lon) && toWgs84(g.lat, g.lon, datum);
        const Vec d = p - anchor;
        const double st = sin(turn * RAD), ct = cos(turn * RAD), e = d.x * ct + d.y * st, n = d.y * ct - d.x * st;
        const double sa = sin(at.lat * RAD), ca = cos(at.lat * RAD), so = sin(at.lon * RAD), co = cos(at.lon * RAD);
        g = geodetic(earth(at.lat, at.lon, at.elev) + Vec(-so, co, 0) * e + Vec(-sa * co, -sa * so, ca) * n + Vec(ca * co, ca * so, sa) * d.z);
        return true;
    }
};

struct Writer {
    std::string s;
    int depth = 0;
    void add(const std::string &l) { s += std::string(depth * 2, ' ') + l + "\n"; }
    void open(const std::string &l) { add(l); depth++; }
    void close(const std::string &tag) { depth--; add("</" + tag + ">"); }
    void text(const std::string &tag, const std::string &t) { if (!t.empty()) add("<" + tag + ">" + xml(t) + "</" + tag + ">"); }
    void about(const std::string &t)   // a description is HTML
    {
        std::string h;
        for (size_t i = 0; i <= t.size();) { const size_t e = std::min(t.size(), t.find('\n', i)); h += (i ? "<br/>" : "") + xml(t.substr(i, e - i)); i = e + 1; }
        add("<description><![CDATA[" + h + "]]></description>");
    }
};

bool isEntrance(const std::string &flag)
{
    std::string f = text(flag);
    for (char &ch : f) ch = (char)((unsigned char)ch < 128 ? tolower(ch) : ch);
    for (const char *w : {"entrance", "giriş", "giris", "gİrİŞ", "gİrİs"}) if (f.find(w) != std::string::npos) return true;
    return false;
}

double area(const Line &l)
{
    double a = 0;
    for (size_t i = 0; i < l.size(); i++) { const Vec &p = l[i], &q = l[(i + 1) % l.size()]; a += (p.x * q.y - q.x * p.y) / 2; }
    return a;
}

struct Island { Line outer; std::vector<Line> holes; };

// The outline that the maps draw: outer lines run counterclockwise, holes clockwise.
std::vector<Island> passages(const Scene &sc)
{
    std::vector<Island> out;
    if (!sc.measured || sc.tubes.empty()) return out;
    Vec lo(1e18, 1e18), hi(-1e18, -1e18);
    auto grow = [&](const Vec &p) { lo = Vec(std::min(lo.x, p.x), std::min(lo.y, p.y)); hi = Vec(std::max(hi.x, p.x), std::max(hi.y, p.y)); };
    for (auto &kv : sc.at) grow(kv.second);
    for (auto &s : sc.splays) grow(s.b);
    const double size = std::max(hi.x - lo.x, hi.y - lo.y);
    const Vec zero = fieldOrigin(sc.tubes);
    Field f;
    f.build(shifted(sc.tubes, zero * -1), outlineCell(sc.tubes, size));
    std::vector<Line> holes;
    for (Line &l : f.outline(2, std::max(size / 1500, 0.02))) {
        for (Vec &p : l) p = Vec(p.x + zero.x, p.y + zero.y);
        if (area(l) > 0) out.push_back({l, {}}); else holes.push_back(l);
    }
    for (Line &h : holes) {   // to the smallest shape around it
        Island *best = nullptr;
        for (Island &s : out) {
            size_t in = 0;
            for (const Vec &p : h) in += insideLines(p, {s.outer});
            if (2 * in > h.size() && (!best || area(s.outer) < area(best->outer))) best = &s;
        }
        if (best) best->holes.push_back(h);
    }
    std::sort(out.begin(), out.end(), [](const Island &a, const Island &b) { return area(a.outer) > area(b.outer); });
    return out;
}

std::string listed(const std::set<std::string> &names)
{
    std::string s;
    size_t n = 0;
    for (auto &w : names) if (++n <= 10) s += (s.empty() ? "" : ", ") + w;
    return s + (n > 10 ? " and " + str((long)n - 10) + " more" : "");
}

// Compass readings in the drawing that nobody corrected for declination: names of their surveys.
std::set<std::string> uncorrected(const Result &r, const std::map<long, int> &shown, double value = UNSET)
{
    std::set<std::string> out;
    for (auto &s : r.shots) if (s.compass && s.declination == value && shown.count(s.from)) out.insert(text(s.survey));
    return out;
}

}  // namespace

int kmlFile(Command &c, std::string &kml)
{
    static const char *const known[] = {"json", "csv", "limit", "encoding", "branch", "check-duplicates", "float", "component", "force", "title", "lang", "at", "decl"};
    for (auto &o : c.opts) if (std::find_if(std::begin(known), std::end(known), [&](const char *k) { return o.first == k; }) == std::end(known)) return c.fail("--" + o.first + " does not apply to kml", USAGE_ERROR);
    const std::string lang = c.get("lang", "en");
    if (lang != "en" && lang != "tr") return c.fail("--lang is en or tr", USAGE_ERROR);
    auto word = [&](const char *en, const char *tr) { return std::string(lang == "tr" ? tr : en); };
    if (lang == "tr" && !c.has("encoding")) turkish = true;
    Placing put;
    if (c.has("at") && !readPlace(c.get("at"), put.at)) return c.fail("--at is \"[STATION] LATITUDE LONGITUDE [ELEVATION]\" in degrees with decimals, WGS 84, for example \"0 37.12345 31.54321 1240\"", USAGE_ERROR);
    double wanted = 0;
    if (c.has("decl")) {
        char *end;
        const std::string v = c.get("decl");
        wanted = strtod(v.c_str(), &end);
        if (end == v.c_str() || *end || !(fabs(wanted) <= 90)) return c.fail("--decl is the declination in degrees, east positive; 0 if the compass readings already count from true north", USAGE_ERROR);
    }
    int code = c.loadProjectArg();
    if (code || (code = loadSettings(c))) return code;
    CompileOptions co;
    Result r;
    co.declination = [](int, int, int) { return UNSET; };
    if ((code = c.compile(co, r))) return code;
    auto info = [&](const std::string &s) { c.out.diags.push_back({"info", "", s, 0, 0}); };
    auto warn = [&](const std::string &s) { c.out.diags.push_back({"warning", "", s, 0, 0}); };
    auto add = [&](const char *k, const std::string &v) { c.out.summary.push_back({k, v}); };
    auto name = [&](long id) { return text(stationName(r, id)); };
    auto find = [&](const std::string &n) { for (auto &s : r.stations) if (stationKey(name(s.id)) == stationKey(n)) return &s; return (Station *)nullptr; };
    const int only = c.has("component") ? (int)c.number("component", 0) : 0;
    if (c.has("component") && (only < 1 || only > (int)r.components.size())) return c.fail("There is no component " + c.get("component"), NOT_FOUND);

    // The entrance: what somebody said, else flags in the survey.
    std::vector<long> doors;
    const Setting *door = settingFor(c, "entrance"), *place = settingFor(c, "coordinates");
    if (door) { if (const Station *s = find(door->value)) doors.push_back(s->id); }
    else for (auto &f : r.flags) if (isEntrance(f.flag) && std::find(doors.begin(), doors.end(), f.station) == doors.end()) doors.push_back(f.station);

    std::set<int> parts;
    std::string caveat;  // goes into the file
    const std::string command = "speleokit fact \"" + c.arg(0) + "\" ", branch = text(c.branch->title.empty() ? c.branch->baseName() : c.branch->title);
    if (!r.datum.empty()) for (size_t i = 0; i < r.components.size(); i++) if (r.components[i].fixed && (!only || only == (int)i + 1)) parts.insert((int)i + 1);
    put.utm = !parts.empty();
    bool heights = true;
    double lift = 0;     // from survey heights to elevations
    if (put.utm) {
        for (const char *o : {"at", "decl"}) if (c.has(o)) return c.fail(std::string("--") + o + " does not apply: the project has coordinates of its own (" + r.datum + ", UTM zone " + str(r.zone) + ")", USAGE_ERROR);
        put.zone = r.zone;
        put.datum = r.datumIndex;
        add("position", quoted("coordinates of the project, " + r.datum + ", UTM zone " + str(r.zone)));
    }
    else {
        if (!c.has("at")) {
            if (!place) {
                bool control = false;
                for (auto &k : r.components) control |= k.fixed;
                return c.fail("nobody has said where the cave is: the project is not tied to real coordinates, and there is no fact \"coordinates\". Ask for the position of one station (for example GPS at the entrance: WGS 84, degrees with decimals), then: " +
                              command + "coordinates \"" + (doors.empty() ? "STATION" : name(doors[0])) + " LAT LON ELEV\"  (ELEV in metres, may be left out), or for this file only: --at \"" + (doors.empty() ? "STATION" : name(doors[0])) + " LAT LON ELEV\"" +
                              (control ? ". The survey has #FIX points: if they are UTM, give the project its reference instead: speleokit set \"" + c.arg(0) + "\" PROJECT reference=LAT,LON grid=on --write (and --datum if it is not WGS 1984)" : ""), NOT_FOUND);
            }
            readPlace(place->value, put.at);
            usedSetting(c, *place);
        }
        const std::string whose = c.has("at") ? "--at" : "the fact coordinates";
        const Station *s = nullptr;
        if (put.at.station.empty()) {
            if (!door && doors.size() != 1) return c.fail(whose + " names no station, so it is the entrance, but " + (doors.empty() ? "the entrance is not known" : "several stations are flagged as entrance") + ". Say which station it is: " +
                                                          command + "entrance STATION, or put the station in front of the latitude", NOT_FOUND);
            if (door) usedSetting(c, *door);
            put.at.station = door ? door->value : name(doors[0]);
        }
        if (!(s = find(put.at.station))) return c.fail("station " + put.at.station + ", whose position " + whose + (c.has("at") ? " gives" : " give") + ", is not in " + (c.has("branch") ? "the branch " + branch + "; choose the book or survey that has it with --branch" : "the project (detached surveys are not compiled)") +
                                                       ", or give the position of another station with --at", NOT_FOUND);
        if (only && only != s->component) return c.fail("station " + put.at.station + ", whose position is known, is in component " + str(s->component) + ", not in " + str(only) + "; give a station of component " + str(only) + " with --at", NOT_FOUND);
        parts.insert(s->component);
        const long id = s->id;
        std::map<long, int> shown;
        for (auto &x : r.stations) if (parts.count(x.component)) shown[x.id] = x.component;

        // North: Walls adds a declination only if the surveys or the project say so.
        const std::set<std::string> bare = uncorrected(r, shown), zero = uncorrected(r, shown, 0);
        const auto igrf = [&put](int y, int m, int d, double &v) { return declinationAt(put.at.lat, put.at.lon, put.at.hasElev ? put.at.elev : 0, y, m, d, v); };
        double sum = 0;
        long dated = 0;
        std::set<std::string> undated;
        for (auto &x : r.shots) if (x.compass && x.declination == UNSET && shown.count(x.from)) {
            int y, m, d;
            double v;
            if (sscanf(x.date.c_str(), "%d-%d-%d", &y, &m, &d) == 3 && igrf(y, m, d, v)) { sum += v; dated++; }
            else undated.insert(text(x.survey));
        }
        const double mean = dated ? sum / dated : 0;
        const bool turned = !bare.empty() && (c.has("decl") ? wanted != 0 : dated > 0);
        if (turned) {
            if (c.has("decl")) co.declination = [wanted](int, int, int) { return wanted; };
            else co.declination = [igrf, mean](int y, int m, int d) { double v; return y && igrf(y, m, d, v) ? v : mean; };
            c.out.diags.erase(c.out.diags.begin(), c.out.diags.begin() + r.diags.size());   // the same come again
            co.floats.clear();
            if ((code = c.compile(co, r))) return code;
        }
        double least = 1e9, most = -1e9;
        for (auto &x : r.shots) if (x.compass && shown.count(x.from) && x.declination != UNSET && x.declination) { least = std::min(least, x.declination); most = std::max(most, x.declination); }
        const std::string range = most < least ? "" : most - least < 0.005 ? num(most, 2) : num(least, 2) + " to " + num(most, 2);
        if (bare.empty()) {
            add("north", quoted(most < least ? "as in the surveys, which give no declination or DECL=0" : "true; the surveys and the project correct the compass themselves"));
            if (!range.empty()) add("declination", quoted(range));
        }
        else if (turned) {
            add("north", quoted(c.has("decl") ? "true; the compass readings were turned by --decl" : "true; the compass readings were turned by the declination (IGRF) of this place and of the survey dates"));
            add("declination", quoted(range));
            if (!c.has("decl") && !undated.empty()) warn("Surveys without a usable date were turned by the mean declination of the others, " + num(mean, 2) + " degrees: " + listed(undated));
        }
        else if (c.has("decl")) add("north", quoted("true; --decl 0 says the compass readings count from true north"));
        else {
            add("north", quoted("magnetic"));
            caveat = word("The drawing is turned by the magnetic declination, which is not known.", "Çizim, bilinmeyen manyetik sapma kadar dönüktür.");
            double v;
            warn("The surveys have no usable dates and no declination, so north is magnetic and the drawing is turned around station " + put.at.station + " by the unknown declination" +
                 (igrf(2020, 1, 1, v) ? " (in 2020 it was " + num(v, 1) + " degrees there)" : "") + ". Ask when the cave was surveyed: put #DATE into the surveys, or give --decl DEGREES");
        }
        if (!zero.empty() && (turned || most >= least)) warn("Surveys that give DECL=0, or #UNITS RESET after which no DECL= or #DATE comes, were taken to count from true north: " + listed(zero));

        s = nullptr;
        for (auto &x : r.stations) if (x.id == id) s = &x;
        put.anchor = Vec(s->e, s->n, s->u);
        if (!r.datum.empty()) if (const PRJREF *ref = c.branch->assignedRef()) put.turn = ref->conv;   // no #FIX, but grid north
        heights = put.at.hasElev;
        lift = put.at.elev - s->u;
        c.out.summary.insert(c.out.summary.begin(), {"position", quoted(whose + ": station " + put.at.station + " at " + num(put.at.lat, 6) + ", " + num(put.at.lon, 6) + (heights ? ", " + num(put.at.elev, 1) + " m" : ""))});
        if (!heights) info("The elevation of station " + put.at.station + " is not known, so the file has only depths");
    }

    std::map<long, Vec> at;
    std::map<long, Globe> where;
    std::map<long, int> shown;
    std::string left;
    for (auto &s : r.stations) if (parts.count(s.component)) {
        at[s.id] = Vec(s.e, s.n, s.u);
        shown[s.id] = s.component;
        if (!put.find(at[s.id], where[s.id])) return c.fail("the coordinates of station " + name(s.id) + " are outside of what UTM zone " + str(r.zone) + " can express: check the #FIX points and the reference", FAILURE);
    }
    if (put.utm) {
        const std::set<std::string> bare = uncorrected(r, shown);
        if (!bare.empty()) warn("The compass readings of these surveys are not corrected for declination, so they are turned around the #FIX points: " + listed(bare) + ". Give them #DATE and set dates=on (see: set), or DECL=");
        Place p;
        const Station *s = place && readPlace(place->value, p) ? find(p.station.empty() && door ? door->value : p.station) : nullptr;
        if (s && where.count(s->id)) {
            const double away = norm(earth(p.lat, p.lon, 0) - earth(where[s->id].lat, where[s->id].lon, 0));
            if (away > 10) warn("The fact coordinates and the project disagree by " + num(away, 0) + " m at station " + name(s->id) + "; the project was used. Check the #FIX points, zone and datum");
        }
    }
    for (int i = 1; i <= (int)r.components.size(); i++) if (!parts.count(i)) {
        long first = 0;   // by its full name, with prefix
        for (auto &s : r.stations) if (s.component == i && (!first || s.id < first)) first = s.id;
        left += (left.empty() ? "" : "; ") + str(i) + " (with station " + (first ? name(first) : text(r.components[i - 1].reference)) + ", " + num(r.components[i - 1].length, 0) + " m)";
    }
    if (!left.empty()) warn(std::string("Left out, because ") + (only ? "only component " + str(only) + " was asked for" : put.utm ? "no #FIX point says where they are" : "nothing connects them to station " + put.at.station) + ": component " + left);

    doors.erase(std::remove_if(doors.begin(), doors.end(), [&](long d) { return !where.count(d); }), doors.end());
    if (doors.empty()) info(door ? "The entrance, station " + door->value + ", is not in the part shown, so it is not marked" : "The entrance is not known, so it is not marked: " + command + "entrance STATION");
    else if (door) usedSetting(c, *door);
    const bool measuredFrom = !doors.empty() || !put.utm;
    const double zero = doors.empty() ? put.anchor.z : at[doors[0]].z;
    if (doors.size() > 1) info("Several stations are flagged as entrance; depths count from " + name(doors[0]));
    auto heightOf = [&](long id) {
        std::string s;
        const double z = at[id].z, d = z - zero;
        if (heights) s = word("Elevation: ", "Rakım: ") + num(z + lift, 1) + " m";
        if (!measuredFrom) return s;
        s += s.empty() ? "" : "\n";
        if (doors.empty()) return s + word("Height from station ", "Şu istasyona göre yükseklik: ") + put.at.station + (lang == "tr" ? ", " : ": ") + num(d, 1) + " m";
        return s + (d > 0.05 ? word("Above the entrance: ", "Girişten yukarıda: ") : word("Depth from the entrance: ", "Girişe göre derinlik: ")) + num(fabs(d), 1) + " m";
    };
    auto spot = [&](const Globe &g) { return num(g.lon, 8) + "," + num(g.lat, 8); };

    Writer o;
    std::string title = c.get("title");
    if (title.empty()) for (auto *s : settingsFor(c, "sheet")) if (s->name == "ad") { title = s->value; usedSetting(c, *s); }
    if (title.empty()) title = branch;
    double length = 0, low = 1e18, high = -1e18;
    for (int i : parts) length += r.components[i - 1].length;
    for (auto &kv : at) { low = std::min(low, kv.second.z); high = std::max(high, kv.second.z); }
    o.add("<?xml version=\"1.0\" encoding=\"UTF-8\"?>");
    o.open("<kml xmlns=\"http://www.opengis.net/kml/2.2\">");
    o.open("<Document>");
    o.text("name", title);
    o.add("<open>1</open>");
    o.about(word("Length: ", "Uzunluk: ") + num(length, 0) + " m\n" + word("Vertical extent: ", "Düşey uzanım: ") + num(high - low, 0) + " m\n" +
           word("The cave lies below the ground; its plan is drawn on the surface. The passage outline is an estimate from the measured widths.", "Mağara yer altındadır; planı yüzeye çizilmiştir. Galeri sınırları ölçülen genişliklerden kestirilmiştir.") +
           (put.utm ? "" : "\n" + word("Placed by one station: ", "Tek istasyona göre yerleştirildi: ") + put.at.station) + (caveat.empty() ? "" : "\n" + caveat));
    o.add("<Style id=\"entrance\"><IconStyle><color>ff0000ff</color><scale>1.1</scale></IconStyle></Style>");
    o.add("<Style id=\"line\"><LineStyle><color>ff0055ff</color><width>2</width></LineStyle></Style>");
    o.add("<Style id=\"station\"><IconStyle><scale>0.4</scale><Icon><href>http://maps.google.com/mapfiles/kml/shapes/placemark_circle.png</href></Icon></IconStyle><LabelStyle><scale>0.7</scale></LabelStyle></Style>");
    o.add("<Style id=\"passage\"><LineStyle><color>ffffffff</color><width>1.5</width></LineStyle><PolyStyle><color>80ffaa00</color></PolyStyle></Style>");
    auto folder = [&](const std::string &n) { o.open("<Folder>"); o.text("name", n); };
    auto point = [&](long id, const char *style, bool on, const std::string &more) {
        o.open("<Placemark>");
        o.text("name", more.empty() ? name(id) : more);
        if (!on) o.add("<visibility>0</visibility>");
        o.about((more.empty() ? "" : word("Station: ", "İstasyon: ") + name(id) + "\n") + heightOf(id) + (more.empty() ? "" : "\nWGS 84: " + num(where[id].lat, 6) + ", " + num(where[id].lon, 6)));
        o.add(std::string("<styleUrl>#") + style + "</styleUrl>");
        o.add("<Point><altitudeMode>clampToGround</altitudeMode><coordinates>" + spot(where[id]) + "</coordinates></Point>");
        o.close("Placemark");
    };
    if (!doors.empty()) {
        folder(word("Entrance", "Giriş"));
        for (long d : doors) point(d, "entrance", true, doors.size() > 1 ? word("Entrance ", "Giriş ") + name(d) : word("Entrance", "Giriş"));
        o.close("Folder");
    }

    long surveys = 0;
    folder(word("Survey line", "Ölçüm hattı"));
    for (auto &v : r.surveys) {
        std::vector<std::vector<long>> lines;
        std::set<std::string> dates;
        double metres = 0;
        for (auto &s : r.shots) {
            if (s.survey != v.name.substr(0, 8) || s.fixed || s.from == s.to || !where.count(s.from) || !where.count(s.to)) continue;
            if (!s.date.empty()) dates.insert(s.date);
            metres += sqrt(s.raw[0] * s.raw[0] + s.raw[1] * s.raw[1] + s.raw[2] * s.raw[2]);
            if (lines.empty() || lines.back().back() != s.from) lines.push_back({s.from});
            lines.back().push_back(s.to);
        }
        if (lines.empty()) continue;
        surveys++;
        o.open("<Placemark>");
        o.text("name", text(v.title.empty() ? v.name : v.title));
        o.about(word("Survey: ", "Ölçüm: ") + text(v.name) + "\n" + (dates.empty() ? "" : word("Date: ", "Tarih: ") + listed(dates) + "\n") + word("Length: ", "Uzunluk: ") + num(metres, 1) + " m");
        o.add("<styleUrl>#line</styleUrl>");
        o.open("<MultiGeometry>");
        for (auto &l : lines) {
            std::string p;
            for (long id : l) p += (p.empty() ? "" : " ") + spot(where[id]);
            o.add("<LineString><tessellate>1</tessellate><altitudeMode>clampToGround</altitudeMode><coordinates>" + p + "</coordinates></LineString>");
        }
        o.close("MultiGeometry");
        o.close("Placemark");
    }
    o.close("Folder");

    folder(word("Stations", "İstasyonlar"));
    o.add("<visibility>0</visibility>");
    for (auto &kv : where) point(kv.first, "station", false, "");
    o.close("Folder");

    std::vector<Island> shapes;
    long holes = 0;
    for (int i : parts) for (auto &s : passages(makeScene(r, i, 90, 0))) { holes += (long)s.holes.size(); shapes.push_back(s); }
    bool measured = false;
    for (int i : parts) measured |= makeScene(r, i, 90, 0).measured;
    if (shapes.empty() && measured) warn("The passage is too narrow for an outline of a cave this long, so only the line is in the file; try --branch with a smaller part");
    else if (shapes.empty()) info("No passage dimensions (LRUD) or wall shots, so there is no passage outline");
    else {
        folder(word("Passage (estimated)", "Galeri (tahmini)"));
        bool outside = false;
        auto ring = [&](const char *tag, Line l) {
            // KML wants outer lines counterclockwise and inner ones clockwise, as they are; closed by the first point.
            std::string p;
            l.push_back(l[0]);
            for (const Vec &q : l) { Globe g; outside |= !put.find(Vec(q.x, q.y, put.anchor.z), g); p += (p.empty() ? "" : " ") + spot(g); }
            o.add(std::string("<") + tag + "><LinearRing><coordinates>" + p + "</coordinates></LinearRing></" + tag + ">");
        };
        for (size_t i = 0; i < shapes.size(); i++) {
            o.open("<Placemark>");
            o.text("name", word("Passage", "Galeri") + (shapes.size() > 1 ? " " + str((long)i + 1) : ""));
            o.about(word("Estimated from the passage dimensions measured at the stations", "İstasyonlarda ölçülen galeri boyutlarından kestirilmiştir"));
            o.add("<styleUrl>#passage</styleUrl>");
            o.open("<Polygon>");
            o.add("<tessellate>1</tessellate>");
            o.add("<altitudeMode>clampToGround</altitudeMode>");
            ring("outerBoundaryIs", shapes[i].outer);
            for (auto &h : shapes[i].holes) ring("innerBoundaryIs", h);
            o.close("Polygon");
            o.close("Placemark");
        }
        o.close("Folder");
        if (outside) return c.fail("the passage outline is outside of what the UTM zone can express", FAILURE);
        info("The passage outline is estimated from the LRUDs and wall shots; Google Earth shows everything on the surface, elevations and depths are in the descriptions");
    }
    o.close("Document");
    o.close("kml");
    kml = o.s;
    std::string named;
    for (long d : doors) named += (named.empty() ? "" : ", ") + name(d);
    if (!named.empty()) add("entrance", quoted(named));
    add("surveys", str(surveys));
    add("stations", str((long)where.size()));
    add("passage_polygons", str((long)shapes.size()));
    if (holes) add("passage_holes", str(holes));
    warn("This file gives the exact place of the cave away. Ask the user before it is shared or uploaded");
    return OK;
}
