// import of GPS data: GPX files, or a download from a Garmin receiver on a serial port.
#include <expat.h>
#include <math.h>
#include <set>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "gps_port.h"
#include "output.h"

FILE *walls_fopen(const char *name, const char *mode);
extern "C" FILE *gps_fopen(const char *name, const char *mode) { return walls_fopen(name, mode); }

namespace {
struct Gpx {
    std::vector<GpsPoint> points;
    GpsPoint p;
    std::string text, name, comment, symbol, trackName;
    static bool switched;   // to the Turkish code page
    bool inPoint = false, inTrack = false, first = false, bad = false;
    int routes = 0, unnamed = 0;
    long lost = 0;
    std::set<std::string> names;

    static std::string field(const std::string &utf, size_t max, const char *not_)   // one line of project text
    {
        bool ok = true;
        std::string s = ansi(utf, ok), o;
        if (!ok && !turkish) {   // ğ, ş and ı exist in the Turkish code page only
            turkish = true;
            s = ansi(utf, ok);
            if (ok) switched = true;
            else { turkish = false; s = ansi(utf, ok); }
        }
        for (char ch : s) {
            if ((unsigned char)ch <= 32) ch = ' ';
            else if (strchr(not_, ch)) ch = '-';
            if (ch != ' ' || (!o.empty() && o.back() != ' ')) o += ch;
        }
        if (o.size() > max) o.resize(max);
        while (!o.empty() && o.back() == ' ') o.pop_back();
        return o;
    }
    void start(const char *el, const char **a)
    {
        text.clear();
        const std::string e = el;
        if (e == "trk") { inTrack = true; trackName.clear(); }
        else if (e == "rte") routes++;
        else if (e == "trkseg") first = true;
        else if (e == "wpt" || e == "trkpt") {
            memset(&p, 0, sizeof(p));
            p.type = e == "wpt" ? 'W' : first ? 'N' : 'T';
            p.up = 1e25f;
            p.lat = p.lon = 1e9;
            for (; *a; a += 2) { if (!strcmp(a[0], "lat")) p.lat = atof(a[1]); else if (!strcmp(a[0], "lon")) p.lon = atof(a[1]); }
            name.clear(); comment.clear(); symbol.clear();
            inPoint = true;
        }
    }
    void end(const char *el)
    {
        const std::string e = el;
        if (inPoint) {
            if (e == "ele") { char *q; double v = strtod(text.c_str(), &q); if (q != text.c_str() && fabs(v) < 20000) p.up = (float)v; }
            else if (e == "name") name = text;
            else if (e == "cmt" || (e == "desc" && comment.empty())) comment = text;
            else if (e == "sym") symbol = text;
            else if (e == "time") when(text);
            else if (e == "wpt" || e == "trkpt") finish();
        }
        else if (inTrack && e == "name") trackName = text;
        else if (e == "trk") inTrack = false;
        text.clear();
    }
    void when(const std::string &s)
    {
        struct tm t = {};
        int n = 0;
        if (sscanf(s.c_str(), " %d-%d-%dT%d:%d:%d%n", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min, &t.tm_sec, &n) != 6) return;
        t.tm_year -= 1900;
        t.tm_mon--;
        time_t v = timegm(&t);
        size_t z = s.find_first_of("+-", n);
        int h = 0, m = 0;
        if (z != std::string::npos && sscanf(s.c_str() + z + 1, "%d:%d", &h, &m) >= 1) v -= (s[z] == '-' ? -1 : 1) * (h * 3600 + m * 60);
        const struct tm *u = gmtime(&v);
        if (!u || u->tm_year < 0 || u->tm_year > 255) return;
        p.year = u->tm_year + 1900; p.month = u->tm_mon + 1; p.day = u->tm_mday;
        p.hour = u->tm_hour; p.minute = u->tm_min; p.second = u->tm_sec;
    }
    void finish()
    {
        inPoint = false;
        if (!(fabs(p.lat) <= 90 && fabs(p.lon) <= 180)) { bad = true; return; }
        if (p.lon == 180) p.lon = -180;
        if (p.type == 'W') {
            // Names stay within 15 characters, and no two are alike: a name is one station.
            std::string s = field(name, 15, "#:;,/\\\"<>*"), base;
            if (s.empty()) s = "WP" + str(++unnamed);
            if (s != name) lost++;
            base = s;
            for (int i = 2; !names.insert(s).second; i++) { const std::string n = "." + str(i); s = base.substr(0, 15 - n.size()) + n; }
            strcpy(p.name, s.c_str());
            strcpy(p.comment, field(comment.empty() ? symbol : comment, 31, ";").c_str());
        }
        else { strcpy(p.name, field(trackName, 40, "/\;#").c_str()); first = false; }
        points.push_back(p);
    }
};

bool Gpx::switched;

const char *local(const char *n) { const char *c = strrchr(n, ':'); return c ? c + 1 : n; }
}

int importGps(Command &c, const std::string &in, const std::string &wpj)
{
    GpsSource s;
    memset(&s, 0, sizeof(s));
    const std::string what = c.get("gps", "all");
    if (what != "all" && what != "waypoints" && what != "tracks") return c.fail("--gps is waypoints, tracks or all", USAGE_ERROR);
    s.waypoints = what != "tracks";
    s.tracks = what != "waypoints";
    s.csv = c.has("gps-csv");
    const double gap = c.number("track-break", 5000);
    if (!(gap >= 0 && gap <= 1e7)) return c.fail("--track-break is a distance in metres", USAGE_ERROR);
    s.trackBreak = (int)gap;
    std::string nearName;
    if (c.has("near")) {
        const std::string v = c.get("near");
        const size_t k = v.rfind(',');
        const double d = k == std::string::npos ? -1 : atof(v.c_str() + k + 1);
        if (!(d > 0 && d <= 1e7)) return c.fail("--near is WAYPOINT,METRES", USAGE_ERROR);
        nearName = Gpx::field(v.substr(0, k), 15, "#:;,/\\\"<>*");
        s.nearName = nearName.c_str();
        s.nearDistance = (int)d;
    }

    struct stat st;
    Gpx g;
    if (!stat(in.c_str(), &st) && S_ISCHR(st.st_mode)) s.port = in.c_str();
    else {
        FILE *f = fopen(in.c_str(), "rb");
        if (!f) return c.fail("cannot read " + in, FAILURE);
        XML_Parser x = XML_ParserCreate(nullptr);
        XML_SetUserData(x, &g);
        XML_SetElementHandler(x, [](void *u, const char *n, const char **a) { ((Gpx *)u)->start(local(n), a); }, [](void *u, const char *n) { ((Gpx *)u)->end(local(n)); });
        XML_SetCharacterDataHandler(x, [](void *u, const char *t, int n) { ((Gpx *)u)->text.append(t, n); });
        char buf[65536];
        std::string error;
        for (bool last = false; !last && error.empty();) {
            size_t n = fread(buf, 1, sizeof(buf), f);
            last = n < sizeof(buf);
            if (!XML_Parse(x, buf, (int)n, last)) error = in + ":" + str((long)XML_GetCurrentLineNumber(x)) + ": " + XML_ErrorString(XML_GetErrorCode(x));
        }
        fclose(f);
        XML_ParserFree(x);
        if (!error.empty()) return c.fail(error, FAILURE);
        s.points = g.points.data();
        s.count = (int)g.points.size();
        if (g.bad) c.out.diags.push_back({"warning", "", "Points with impossible coordinates were skipped", 0, 0});
        if (g.routes) c.out.diags.push_back({"info", "", "Routes are not imported, only waypoints and tracks", 0, 0});
        if (g.lost) c.out.diags.push_back({"info", "", str(g.lost) + " waypoint names were shortened or changed to fit Walls", 0, 0});
    }
    const char *error = gps_project(wpj.c_str(), &s);
    if (error) return c.fail(error, FAILURE);
    if (!s.port) {
        if (Gpx::switched) c.out.diags.push_back({"info", "", "The names have Turkish letters: use --encoding cp1254 with this project", 0, 0});
        long w = 0, t = 0, flat = 0;
        for (auto &p : g.points) { (p.type == 'W' ? w : t)++; flat += p.up > 1e24f; }
        if (flat && flat < w + t) c.out.diags.push_back({"warning", "", str(flat) + " points have no elevation and may be at height 0", 0, 0});
        c.out.summary.push_back({"waypoints_read", str(w)});
        c.out.summary.push_back({"track_points_read", str(t)});
    }
    return OK;
}
