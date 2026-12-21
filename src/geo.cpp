// Geographic calculator: what the Walls dialog "Geographical Reference" computes, through the original wallmag.cpp.
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <math.h>
#include <trx_str.h>
#include "wallmag.h"
#include "output.h"

static const char *geoError(int e)
{
    switch (e) {
    case MAG_ERR_DATERANGE: return "the date is outside the range of the geomagnetic model";
    case MAG_ERR_ELEVRANGE: return "the elevation is outside the range of the geomagnetic model";
    case MAG_ERR_OUTOFZONE: return "the position is outside the given zone";
    case MAG_ERR_LLRANGE: return "latitude or longitude out of range";
    case MAG_ERR_ZONERANGE: return "the position cannot be expressed in the given zone";
    default: return "the position cannot be converted";
    }
}

static std::string datumName(int i)
{
    MD.datum = i;
    return MF(MAG_GETDATUMNAME) ? MD.modname : "";
}

static bool findDatum(const std::string &name, int &datum)   // by name, ignoring blanks and case
{
    auto key = [](const std::string &s) { std::string k; for (char c : s) if (isalnum((unsigned char)c)) k += (char)tolower(c); return k; };
    if (name.empty() || key(name) == "wgs84") { datum = MF_WGS84(); return true; }
    if (key(name) == "nad27") { datum = MF_NAD27(); return true; }
    for (int i = 0, n = MF(MAG_GETDATUMCOUNT); i < n; i++) if (key(datumName(i)) == key(name)) { datum = i; return true; }
    return false;
}

static bool number(const std::string &s, double lo, double hi, double &v)
{
    char *end;
    v = strtod(s.c_str(), &end);
    return end != s.c_str() && !*end && v >= lo && v <= hi;
}

static void setDegrees(DEGTYP &d, double v) { memset(&d, 0, sizeof(d)); d.isgn = v < 0 ? -1 : 1; d.fdeg = fabs(v); }

bool makeReference(double lat, double lon, int elev, const std::string &datum, PRJREF &r, std::string &error)
{
    int d;
    if (!loadMagModel() || !findDatum(datum, d)) { error = "unknown datum " + datum + " (see: datums)"; return false; }
    MD.datum = d;
    MD.format = 0;
    MD.elev = elev;
    MD.zone = 0;
    setDegrees(MD.lat, lat);
    setDegrees(MD.lon, lon);
    if (int e = MF(MAG_CVTLL2UTM2)) { error = geoError(e); return false; }
    getDMS(&MD.lat, lat, 2);
    getDMS(&MD.lon, lon, 2);
    MD.format = 2;
    r.east = MD.east;   // CMainFrame::GetRef()
    r.north = MD.north;
    r.zone = (short)MD.zone;
    r.conv = MD.conv;
    r.elev = elev;
    r.datum = (BYTE)d;
    r.latdeg = (BYTE)MD.lat.ideg; r.latmin = (BYTE)MD.lat.imin; r.latsec = (float)MD.lat.fsec;
    r.londeg = (BYTE)MD.lon.ideg; r.lonmin = (BYTE)MD.lon.imin; r.lonsec = (float)MD.lon.fsec;
    r.flags = (BYTE)(2 | (MD.lon.isgn < 0 ? 4 : 0) | (MD.lat.isgn < 0 ? 8 : 0));
    snprintf(r.datumname, sizeof(r.datumname), "%s", datumName(d).c_str());
    return true;
}

bool toWgs84(double &lat, double &lon, int datum)
{
    const int wgs = MF_WGS84();
    if (datum == wgs) return true;
    MD.datum = datum;
    MD.format = 0;
    MD.elev = 0;
    setDegrees(MD.lat, lat);
    setDegrees(MD.lon, lon);
    if (MF(MAG_CVTDATUM + wgs)) return false;
    lat = MD.lat.fdeg * MD.lat.isgn;
    lon = MD.lon.fdeg * MD.lon.isgn;
    return true;
}

bool declinationAt(double lat, double lon, double elev, int y, int m, int d, double &decl)
{
    if (!loadMagModel()) return false;
    const MAGDATA keep = MD;   // the engine may be in the middle of a survey
    MD.format = 0;
    MD.elev = (int)lround(elev);
    MD.y = y; MD.m = m; MD.d = d;
    setDegrees(MD.lat, lat);
    setDegrees(MD.lon, lon);
    const bool ok = !MF(MAG_GETDECL);
    decl = MD.decl;
    MD = keep;
    return ok;
}

int cmdGeo(Command &c)
{
    if (!loadMagModel()) return c.fail("cannot load the geomagnetic model", FAILURE);
    auto add = [&](const char *k, const std::string &v) { c.out.summary.push_back({k, v}); };
    if (c.name == "datums") {
        Table t{"datums", {"datum"}, {}};
        for (int i = 0, n = MF(MAG_GETDATUMCOUNT); i < n; i++) t.rows.push_back({datumName(i)});
        c.out.tables.push_back(std::move(t));
        return OK;
    }
    int from, to;
    if (!findDatum(c.get("from-datum"), from)) return c.fail("unknown datum " + c.get("from-datum") + " (see: datums)", USAGE_ERROR);
    if (!findDatum(c.get("datum", c.get("from-datum")), to)) return c.fail("unknown datum " + c.get("datum") + " (see: datums)", USAGE_ERROR);
    double a, b;
    memset(&MD, 0, sizeof(MD));
    MD.elev = (int)c.number("elev", 0);

    if (c.name == "latlon") {
        double z;
        if (!number(c.arg(0), -1e7, 1e7, a) || !number(c.arg(1), -1e8, 1e8, b) || !number(c.arg(2), -61, 61, z) || !z || z != floor(z))
            return c.fail("usage: speleokit latlon EAST NORTH ZONE (metres; zone negative in the southern hemisphere)", USAGE_ERROR);
        MD.datum = from;
        MD.zone = (int)z;
        MD.east = a;
        MD.north = b;
        if (int e = MF(MAG_CVTUTM2LL3)) return c.fail(geoError(e), USAGE_ERROR);
        a = MD.lat.fdeg * MD.lat.isgn;
        b = MD.lon.fdeg * MD.lon.isgn;
    }
    else if (!number(c.arg(0), -90, 90, a) || !number(c.arg(1), -180, 180, b))
        return c.fail("latitude and longitude are decimal degrees, negative for south and west", USAGE_ERROR);

    MD.datum = from;
    MD.format = 0;
    setDegrees(MD.lat, a);
    setDegrees(MD.lon, b);
    if (from != to) {
        if (int e = MF(MAG_CVTDATUM + to)) return c.fail(geoError(e), USAGE_ERROR);
    }
    if (c.name == "declination") {
        int y, m, d;
        if (sscanf(c.arg(2).c_str(), "%d-%d-%d", &y, &m, &d) != 3 || m < 1 || m > 12 || d < 1 || d > 31)
            return c.fail("the date is YYYY-MM-DD", USAGE_ERROR);
        MD.y = y; MD.m = m; MD.d = d;
        if (int e = MF(MAG_CVTDATE)) return c.fail(geoError(e), USAGE_ERROR);
        float decl = MD.decl;
        MD.zone = 0;
        add("declination", num(decl));
        if (!MF(MAG_CVTLL2UTM2)) add("grid_convergence", num(MD.conv));
        return OK;
    }
    int zone = (int)c.number("zone", 0);
    MD.zone = zone;
    int e = MF(zone ? MAG_CVTLL2UTM3 : MAG_CVTLL2UTM2);
    if (e && e != MAG_ERR_OUTOFZONE) return c.fail(geoError(e), USAGE_ERROR);
    add("datum", quoted(datumName(to)));
    add("latitude", num(MD.lat.fdeg * MD.lat.isgn, 7));
    add("longitude", num(MD.lon.fdeg * MD.lon.isgn, 7));
    add("zone", str(zone ? zone : MD.zone));
    add("east", num(MD.east));
    add("north", num(MD.north));
    add("grid_convergence", num(MD.conv));
    if (e) c.out.diags.push_back({"warning", "", geoError(e), 0, 0});
    return OK;
}
