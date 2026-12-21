// Headless port of the compile pipeline in Walls32/compile.cpp (which is tied to MFC).
// Parsing (wall-srv.cpp), geomagnetism and datums (wallmag.cpp, gpslib), least-squares
// adjustment (wallnet) and the database files (dbf_file) are the original Walls sources.
// This file only does what compile.cpp does around them: numbering names, writing NTV
// records, answering parser callbacks and reading the adjustment results.
#include <float.h>
#include <initializer_list>
#include <trx_str.h>
#include <dbf_file.h>
#include "netlib.h"
#include "wall-srv.h"   // for the units in use
#include "wall_emsg.h"
#include "wallmag.h"
#include "app.h"
#include "review.h"

MAGDATA app_MagData;

extern int walls_lrud_bisect;   // set by the corrected parser for the LRUD it passes on (wall-srv.sed)

namespace {

enum {   // from prjhier.h, Mainfrm.h, ntfile.h, seghier.h
    FLG_DATECHK = 1 << 6, FLG_DATEUNCHK = 1 << 5, FLG_GRIDUNCHK = 1 << 7, FLG_GRIDCHK = 1 << 8,
    FLG_VTVERTUNCHK = 1 << 9, FLG_VTVERTCHK = 1 << 10, FLG_VTLENUNCHK = 1 << 11, FLG_VTLENCHK = 1 << 12,
    REF_LONDIR = 4, REF_LATDIR = 8, REF_NAD27 = 254, REF_MAXDATUM = 250,
    NTV_NUMFLDS = 21, NTV_VERSION = 0x0201, NTV_BUFRECS = 20, NTV_NUMBUFS = 10,
    M_SIZEMASK = 0x00FF
};

DBF_FLDDEF ntvFields[NTV_NUMFLDS] = {   // CNTVFile::m_FldDef, ntfile.cpp
    {"_T_DATE", 'C', 3, 0, 0}, {"_W_FR_PFX", 'C', 2, 0, 0}, {"_W_TO_PFX", 'C', 2, 0, 0},
    {"FR_NAM", 'C', 8, 0, 0}, {"TO_NAM", 'C', 8, 0, 0}, {"_D_EAST", 'C', 8, 0, 0},
    {"_D_NORTH", 'C', 8, 0, 0}, {"_D_UP", 'C', 8, 0, 0}, {"_D_VARH", 'C', 8, 0, 0},
    {"_D_VARV", 'C', 8, 0, 0}, {"_L_FR_ID", 'C', 4, 0, 0}, {"_L_TO_ID", 'C', 4, 0, 0},
    {"_L_STR_ID", 'C', 4, 0, 0}, {"_L_STR_NXT", 'C', 4, 0, 0}, {"_D_A_EAST", 'C', 8, 0, 0},
    {"_D_A_NORTH", 'C', 8, 0, 0}, {"_D_A_UP", 'C', 8, 0, 0}, {"_U_LINENO", 'C', 4, 0, 0},
    {"_W_SEG_ID", 'C', 2, 0, 0}, {"_W_FILEID", 'C', 2, 0, 0}, {"FILE_NAM", 'C', 8, 0, 0}};

double app_PI = 3.141592653589793;

struct Compiler {
    const Project &prj;
    const CompileOptions &opt;
    Result &res;
    NTVRec ntv;
    DBF_NO dbNTV = 0;
    const PRJREF *pref = nullptr;
    short rootZone = 0;
    unsigned long numfiles = 0, numvectors = 0, numnames = 0, numvectors0 = 0;
    double totalLength = 0, totalLength0 = 0;
    const Node *node = nullptr;          // survey being parsed
    std::string nodeFile;
    bool failed = false;

    std::unordered_map<std::string, DWORD> nameIds;   // the .N$N name index
    std::map<std::string, short> prefixIds;           // NTA prefix tree
    std::vector<std::string> prefixes;
    std::map<std::string, int> segIds;                // NTA segment tree
    std::map<std::string, WORD> flagIds;              // NTA flag names
    std::vector<std::string> flagNames;
    std::map<std::string, unsigned long> shotPairs;   // duplicate shot detection
    std::string segBase;
    WORD lastFlag = 0;
    // Of the survey being parsed: LRUDs whose direction is the bisector of two shots, and what is needed to find it.
    struct Bisector { size_t lrud; int end; };   // end: 1 at the To station, 2 at the From station
    struct Passage { long id[2]; std::string name[2]; double azimuth; bool vertical; unsigned long line; };
    std::vector<Bisector> bisectors;
    std::vector<Passage> passages;
    std::vector<SRV_LRUD> waiting;
    bool haveFlag = false;
    bool ownDates = true;                             // the project itself derives declination from dates
    double given = 0;                                 // the last declination from opt.declination
    std::vector<std::pair<bool, double>> north;       // of every vector: compass reading, its declination

    Compiler(const Project &p, const CompileOptions &o, Result &r) : prj(p), opt(o), res(r) {}

    void diag(const char *sev, const std::string &msg, long line = 0, int column = 0)
    {
        res.diags.push_back({sev, nodeFile, msg, line, column});
        if (!strcmp(sev, "error")) failed = true;
    }

    static void putRef(const PRJREF *pr)   // CMainFrame::PutRef()
    {
        if (pr->datum > REF_MAXDATUM) MD.datum = (pr->datum == REF_NAD27) ? MF_NAD27() : MF_WGS84();
        else MD.datum = pr->datum;
        MD.east = pr->east;
        MD.north = pr->north;
        MD.zone = pr->zone;
        MD.format = 2;
        MD.lat.isgn = (pr->flags & REF_LATDIR) ? -1 : 1;
        MD.lat.ideg = pr->latdeg;
        MD.lat.imin = pr->latmin;
        MD.lat.fsec = (double)pr->latsec;
        MD.lon.isgn = (pr->flags & REF_LONDIR) ? -1 : 1;
        MD.lon.ideg = pr->londeg;
        MD.lon.imin = pr->lonmin;
        MD.lon.fsec = (double)pr->lonsec;
        MD.elev = pr->elev;
    }

    static std::string fieldString(const char *p, int len)
    {
        while (len && (p[len - 1] == ' ' || !p[len - 1])) len--;
        return std::string(p, len);
    }

    // get_name_key(): <len><prefix id><name up to the first blank>
    static std::string nameKey(const char *nam, DWORD pfx)
    {
        std::string key;
        if (pfx) {
            key += (char)(0x80 | (pfx >> 8));
            key += (char)(pfx & 0xFF);
        }
        for (int i = 0; i < SRV_SIZNAME && nam[i] != ' '; i++) key += nam[i];
        return key;
    }

    std::string displayName(const char *nam, unsigned pfx) const
    {
        std::string s = fieldString(nam, SRV_SIZNAME);
        if (pfx && pfx <= prefixes.size()) s = prefixes[pfx - 1] + ":" + s;
        return s;
    }

    int addName(long *id, DWORD pfx, const char *nam, DWORD fixed)   // AddName()
    {
        std::string key = nameKey(nam, pfx);
        auto it = nameIds.find(key);
        DWORD w;
        if (it == nameIds.end()) {
            w = ++numnames;
            nameIds.emplace(std::move(key), w | fixed);
            res.names.emplace(w, displayName(nam, pfx));
        }
        else {
            w = it->second;
            if (fixed) {
                if (fixed & w) {
                    char msg[200];
                    snprintf(msg, sizeof(msg), "Definition of fixed station %s conflicts with a previous definition. Line ignored.",
                             fieldString(nam, SRV_SIZNAME).c_str());
                    srv_ErrMsg(msg, SRV_ERR_LOGMSG);
                    return SRV_ERR_LOGMSG;
                }
                it->second = w | fixed;
            }
            w &= 0x3FFFFFFF;
        }
        *id = w;
        return 0;
    }

    int addNames(vectyp *v)   // AddNames()
    {
        int e;
        DWORD fixed = 0;
        if (v->flag & NET_VEC_FIXED) {
            v->id[0] = v->pfx[0] = 0;
            memcpy(v->nam[0], "<REF>   ", 8);
            fixed = ((v->hv[0] == 0.0) + 2 * (v->hv[1] == 0.0)) << 30;
        }
        else if ((e = addName(&v->id[0], v->pfx[0], v->nam[0], 0))) return e;
        return addName(&v->id[1], v->pfx[1], v->nam[1], fixed);
    }

    void checkDuplicate(const vectyp *v)   // CheckNames(), logging variant
    {
        std::string a = nameKey(v->nam[0], v->pfx[0]), b = nameKey(v->nam[1], v->pfx[1]);
        std::string key = a < b ? a + '\0' + b : b + '\0' + a;
        auto it = shotPairs.find(key);
        if (it == shotPairs.end()) { shotPairs.emplace(std::move(key), numvectors + 1); return; }
        vectyp first;
        if (dbf_Go(dbNTV, it->second)) return;
        memcpy(&first, dbf_RecPtr(dbNTV), sizeof(first));
        diag("warning", "Duplication of shot " + displayName(v->nam[0], v->pfx[0]) + " to " +
             displayName(v->nam[1], v->pfx[1]) + ". See " + fieldString((char *)first.filename, 8) + ":" +
             std::to_string(first.lineno), v->lineno);
    }

    int appendNTV(vectyp *v)   // AppendNTV()
    {
        int e = addNames(v);
        if (e) return e;
        if (opt.checkDuplicates) checkDuplicate(v);
        if ((e = dbf_AppendRec(dbNTV, v))) {
            diag("error", std::string("cannot write vector table: ") + dbf_Errstr(e));
            return SRV_ERR_DISPLAYED;
        }
        ++numvectors;
        north.push_back({!(v->flag & NET_VEC_FIXED) && u->vectype == U_POLAR && (v->xyz[0] || v->xyz[1]), u->declination});
        return 0;
    }

    void convError()   // Mag_ErrMsg()
    {
        diag("error", "Failure converting #FIX coordinates to the datum/zone of the branch being compiled. "
                      "Coordinates are either invalid or out of range for such a conversion.", ntv.lineno);
    }

    int segment(const std::string &path)
    {
        auto it = segIds.emplace(path, (int)segIds.size());
        if (it.second && opt.index) nta::segment(path, it.first->second);
        return it.first->second;
    }

    static bool validSymbol(const char *s)   // ParseFlagSymbol()
    {
        if (!strchr("-CSOT", *s) || !*s) return false;
        s++;
        if (!*s) return true;
        if (!strchr("-SCTP", *s)) return false;
        s++;
        if (*s && *s != '-') return strlen(s) <= 3 && atoi(s) <= M_SIZEMASK;
        return true;
    }

    int callback(int fcn, LPSTR str)   // srv_CB()
    {
        int e;
        switch (fcn) {
        case FCN_DATEDECL: {
            DWORD dw = ntv.date[0] | ((DWORD)ntv.date[1] << 8) | ((DWORD)ntv.date[2] << 16);
            MD.y = ((dw >> 9) & 0x7FFF);
            MD.m = ((dw >> 5) & 0xF);
            MD.d = (dw & 0x1F);
            if (!ownDates) {   // a DECL= of the survey stays
                if (*(double *)str == given) *(double *)str = given = opt.declination(MD.y, MD.m, MD.d);
                return 0;
            }
            if ((e = MF(MAG_CVTDATE))) {
                diag("error", e == MAG_ERR_ELEVRANGE ? "Reference elevation is out of range for the geomagnetic model"
                                                     : "Cannot compute declination for this date", ntv.lineno);
                return SRV_ERR_MAGDLL;
            }
            *(double *)str = (double)MD.decl;
            return 0;
        }
        case FCN_CVTDATUM:
            MD.east = ntv.xyz[0];
            MD.north = ntv.xyz[1];
            if (MF(MAG_CVTDATUM2 + ntv.root_datum)) { convError(); return SRV_ERR_MAGDLL; }
            ntv.xyz[0] = MD.east;
            ntv.xyz[1] = MD.north;
            putRef(pref);
            return 0;
        case FCN_CVT2OUTOFZONE:
            MD.format = 0;
            MD.east = ntv.xyz[0];
            MD.north = ntv.xyz[1];
            MD.zone = ntv.ref_zone;
            e = MF(MAG_CVTUTM2LL3);
            if (!e) {
                MD.zone = ntv.root_zone;
                e = MF(MAG_CVTLL2UTM3);
                if (e == MAG_ERR_OUTOFZONE) e = 0;
            }
            if (e) { convError(); return SRV_ERR_MAGDLL; }
            ntv.xyz[0] = MD.east;
            ntv.xyz[1] = MD.north;
            putRef(pref);
            return 0;
        case FCN_CVTLATLON:
            if (!pref) { convError(); return SRV_ERR_MAGDLL; }
            MD.format = 0;
            MD.lat.isgn = MD.lon.isgn = 1;
            MD.lon.fdeg = ntv.xyz[0];
            MD.lat.fdeg = ntv.xyz[1];
            MD.lon.fmin = MD.lon.fsec = MD.lat.fmin = MD.lat.fsec = 0.0;
            MD.zone = ntv.root_zone;
            if ((e = MF(MAG_CVTLL2UTM3)) && e != MAG_ERR_OUTOFZONE) { convError(); return SRV_ERR_MAGDLL; }
            ntv.xyz[0] = MD.east;
            ntv.xyz[1] = MD.north;
            putRef(pref);
            return 0;
        case FCN_SEGMENT: {
            std::string path = segBase;
            int len = (BYTE)*str;
            if (len + path.size() + 2 > SRV_SIZ_SEGBUF) {
                diag("error", "Segment path too long", ntv.lineno);
                return SRV_ERR_DISPLAYED;
            }
            if (len) {
                if (!path.empty()) path += (char)SRV_SEG_DELIM;
                path.append(str + 1, len);
            }
            ntv.seg_id = (WORD)segment(path);
            return 0;
        }
        case FCN_PREFIX: {
            e = (int)strlen(str);
            if (e > SRV_LEN_PREFIX) return 0;
            auto it = prefixIds.find(str);
            if (it != prefixIds.end()) return it->second;
            prefixes.push_back(str);
            if (opt.index) nta::prefix(str, (int)prefixes.size());
            return prefixIds[str] = (short)prefixes.size();
        }
        case FCN_FLAGNAME: {
            std::string name = str ? str : "";
            auto it = flagIds.find(name);
            if (it == flagIds.end()) {
                it = flagIds.emplace(name, (WORD)flagNames.size()).first;
                if (opt.index) nta::flagName(name, (int)flagNames.size());
                flagNames.push_back(name);
            }
            lastFlag = it->second;
            haveFlag = true;
            ntv.charno = lastFlag;
            return 0;
        }
        case FCN_SYMBOL:
            if (!haveFlag) return SRV_ERR_NOFLAGNAME;
            if (!validSymbol(str)) return SRV_ERR_BADFLAGNAME;
            if (opt.index) nta::symbol(lastFlag, str, (unsigned)ntv.lineno);
            return 0;
        case FCN_FLAG:
        case FCN_NOTE: {
            vectyp *v = (vectyp *)&ntv;
            long id;
            if ((e = addName(&id, v->pfx[0], v->nam[0], 0))) return e;
            if (fcn == FCN_NOTE) {
                res.notes.push_back({id, str});
                if (opt.index) nta::note(id, v->seg_id, str);
            }
            else {
                WORD f = str ? *(WORD *)str : lastFlag;
                if (opt.index) nta::flag(id, v->seg_id, f);
                res.flags.push_back({id, f < flagNames.size() ? flagNames[f] : std::string()});
            }
            return 0;
        }
        case FCN_LRUD: {
            SRV_LRUD *p = (SRV_LRUD *)str;
            long id;
            if ((e = addName(&id, p->pfx, p->nam, 0))) return e;
            Lrud l = {id, {p->dim[0], p->dim[1], p->dim[2], p->dim[3]}, p->az, p->flags, p->lineno,
                      node ? node->baseName() : "", p->dim[0] == LRUD_BLANK_NEG};
            if (walls_lrud_bisect) bisectors.push_back({res.lruds.size(), walls_lrud_bisect});
            walls_lrud_bisect = 0;
            res.lruds.push_back(l);
            waiting.push_back(*p);
            return 0;
        }
        case FCN_ERROR: {   // "file:line<TAB>message\n"
            const char *tab = strchr(str, '\t');
            const char *colon = strchr(str, ':');
            long line = colon ? atol(colon + 1) : 0;
            std::string msg = tab ? tab + 1 : str;
            while (!msg.empty() && msg.back() == '\n') msg.pop_back();
            diag("warning", msg, line);
            return 0;
        }
        }
        return 0;
    }

    static Compiler *active;
    static int PASCAL trampoline(int fcn, LPSTR str) { return active->callback(fcn, str); }

    int setOptions(const Node &n)   // SetOptions(): parents first
    {
        int e = 0;
        if (n.parent && (e = setOptions(*n.parent))) return e;
        if (!n.options.empty()) {
            std::vector<char> buf(n.options.begin(), n.options.end());
            buf.push_back(0);
            buf.resize(buf.size() + 512);
            if ((e = srv_SetOptions(buf.data()))) {
                char err[256];
                diag("error", "Invalid compile options of \"" + n.title + "\": " + srv_ErrMsg(err, e));
                e = SRV_ERR_DISPLAYED;
            }
        }
        return e;
    }

    // The shot that carries the passage on at the other side of a station. Names tell branches apart: 1a and 13A2 leave the
    // main passage 0, 1, 2 ... at 1 and 13. Walls takes the next line of the file, whatever it measures.
    void faceLruds(size_t first)
    {
        auto branch = [](std::string s) { while (!s.empty() && isdigit((unsigned char)s.back())) s.pop_back(); return s; };
        auto turn = [](double a, double b) { return fabs(remainder(a - b, 360)); };
        std::string list;
        int differing = 0;
        for (const Bisector &b : bisectors) {
            Lrud &l = res.lruds[b.lrud];
            const int at = b.end == 1 ? 1 : 0;   // which end of its own shot the LRUD belongs to
            size_t own = passages.size();
            for (size_t i = 0; i < passages.size(); i++) if (passages[i].line == l.line && passages[i].id[at] == l.station) own = i;
            if (own == passages.size()) continue;
            const Passage &o = passages[own];
            const Passage *best = nullptr;
            double bestAz = 0;
            int score = -1;
            for (size_t k = 1; k < passages.size(); k++) {   // beginning with the next one (or the one before)
                const Passage &p = passages[at ? (own + k) % passages.size() : (own + passages.size() - k) % passages.size()];
                const int here = p.id[1 - at] == l.station ? 1 - at : p.id[at] == l.station ? at : -1;
                if (here < 0 || p.vertical || p.id[1 - here] == o.id[1 - at]) continue;
                const int s = 2 * (branch(p.name[1 - here]) == branch(o.name[at])) + (here != at);
                if (s <= score) continue;
                score = s;
                best = &p;
                bestAz = here == at ? p.azimuth + 180 : p.azimuth;
            }
            const double mine = l.azimuth;
            if (best) {
                double d = remainder(bestAz - mine, 360);
                l.azimuth = (float)fmod(mine + d / 2 + 720, 360);
            }
            // What Walls makes of it, to point out where a map drawn there looks different.
            const Passage *w = at ? (own + 1 < passages.size() ? &passages[own + 1] : nullptr) : own && passages[own - 1].id[1] == l.station ? &passages[own - 1] : nullptr;
            bool lost = at && w && w->vertical;
            if (at) for (auto &s : res.lruds) lost |= &s >= &res.lruds[first] && s.line > l.line && (!w || s.line < w->line) && s.line != l.line;
            const double walls = w && !w->vertical ? mine + remainder(w->azimuth - mine, 360) / 2 : mine;
            auto measured = [&](int i) { return l.dim[i] > 0; };
            if (lost ? !measured(0) && !measured(1) && !measured(2) && !measured(3) : turn(walls, l.azimuth) < 1 || (!measured(0) && !measured(1))) continue;
            if (++differing <= 10) list += (list.empty() ? "" : ", ") + std::string("line ") + std::to_string(l.line) + (lost ? " (lost)" : " (turned by " + std::to_string((int)lround(turn(walls, l.azimuth))) + " degrees)");
        }
        if (differing) diag("info", "The Walls program gets LRUDs at bisectors wrong here, speleokit corrects them: " + list + (differing > 10 ? " and " + std::to_string(differing - 10) + " more" : "") +
                                    ". For the same result in Walls give these LRUDs the facing azimuth as fifth value");
        for (size_t i = 0; i < waiting.size(); i++) {
            waiting[i].az = res.lruds[first + i].azimuth;
            if (opt.index) nta::lrud(res.lruds[first + i].station, waiting[i].dim);
        }
    }

    void compileSurvey(const Node &n)   // leaf part of CompileBranch()
    {
        std::string path = prj.surveyPath(n);
        nodeFile = path.empty() ? prj.wantedPath(n) : path;
        if (path.empty()) {
            diag("warning", "Survey file of \"" + n.title + "\" not found; skipped");
            return;
        }
        node = &n;
        vectyp *v = (vectyp *)&ntv;

        ntv.charno = SRV_FIXVTLEN * n.inherited(FLG_VTLENCHK | FLG_VTLENUNCHK) +
                     SRV_FIXVTVERT * n.inherited(FLG_VTVERTCHK | FLG_VTVERTUNCHK);

        if ((pref = n.assignedRef())) {
            ntv.charno |= SRV_USEDATES * n.inherited(FLG_DATECHK | FLG_DATEUNCHK);
            ntv.grid = pref->conv;
            if ((ntv.charno & SRV_USEDATES) || ntv.root_datum != 255) {
                putRef(pref);
                if (ntv.root_datum > REF_MAXDATUM && ntv.root_datum != 255)
                    ntv.root_datum = (ntv.root_datum == REF_NAD27) ? MF_NAD27() : MF_WGS84();
                ntv.ref_datum = MD.datum;
                ntv.ref_zone = pref->zone;
                if (ntv.root_datum != 255 && rootZone != pref->zone) {
                    MD.zone = rootZone;
                    if (MF(MAG_CVTLL2UTM3) != MAG_ERR_OUTOFZONE) {
                        diag("error", "Invalid UTM zone in the reference of \"" + n.title + "\"");
                        return;
                    }
                    ntv.grid = MD.conv;
                    putRef(pref);
                }
            }
        }
        else {
            if (ntv.root_datum != 255) {
                diag("error", "\"" + n.title + "\" has no geographic reference but the branch is grid-relative");
                return;
            }
            ntv.ref_datum = 255;
            ntv.grid = 0.0;
        }

        ownDates = !opt.declination || (ntv.charno & SRV_USEDATES);
        if (opt.declination) ntv.charno |= SRV_USEDATES;
        std::vector<char> pathBuf(path.begin(), path.end());
        pathBuf.push_back(0);
        char errbuf[256];
        const size_t firstLrud = res.lruds.size();
        bisectors.clear();
        passages.clear();
        waiting.clear();
        int e = srv_Open(pathBuf.data(), &ntv, trampoline);
        if (e) {
            diag("error", std::string("Cannot open survey: ") + srv_ErrMsg(errbuf, e));
            return;
        }
        if (opt.declination) u->declination = given = opt.declination(0, 0, 0);
        if (!(e = setOptions(n))) {
            std::string base = n.baseName();
            memset(v->filename, ' ', 8);
            memcpy(v->filename, base.data(), base.size() < 8 ? base.size() : 8);
            v->seg_id = (WORD)segment(segBase);

            while ((e = srv_Next()) == 0) {
                v->fileno = (WORD)numfiles;
                if ((e = appendNTV(v))) {
                    if (e == SRV_ERR_LOGMSG) continue;
                    break;
                }
                if (!(v->flag & NET_VEC_FIXED)) totalLength += ntv.len_ttl;
                if (v->id[0] == v->id[1]) { e = SRV_ERR_DUPNAMES; break; }
                if (v->flag & NET_VEC_FIXED) continue;
                const double *d = ntv.xyz;
                passages.push_back({{(long)v->id[0], (long)v->id[1]}, {fieldString(v->nam[0], SRV_SIZNAME), fieldString(v->nam[1], SRV_SIZNAME)},
                                    atan2(d[0], d[1]) * 180 / M_PI, fabs(d[0]) < 0.1 && fabs(d[1]) < 0.1, (unsigned long)ntv.lineno});
            }
        }
        srv_Close();
        faceLruds(firstLrud);

        if (e != SRV_ERR_EOF) {
            if (e != SRV_ERR_DISPLAYED && e != SRV_ERR_MAGDLL) {
                if (e == SRV_ERR_DUPNAMES) diag("error", "The From and To names are identical", ntv.lineno);
                else diag("error", srv_ErrMsg(errbuf, e), ntv.lineno, ntv.charno + 1);
            }
            failed = true;
            return;
        }
        res.surveys.push_back({n.baseName(), n.title, path, numvectors - numvectors0, totalLength - totalLength0});
        numfiles++;
        numvectors0 = numvectors;
        totalLength0 = totalLength;
    }

    void compileNode(const Node &n, const std::string &seg, bool root)   // CompileBranch()
    {
        if (n.leaf && (n.isOther() || n.name.empty())) return;
        std::string path = seg;
        if (!root && (n.flags & 1 /* FLG_DEFINESEG */)) {   // InitSegmentPath()
            std::string base = n.baseName();
            if (!base.empty() && path.size() + base.size() + 2 < SRV_SIZ_SEGBUF) {
                if (!path.empty()) path += (char)SRV_SEG_DELIM;
                path += base;
            }
        }
        segBase = path;
        segment(path);
        if (n.leaf) compileSurvey(n);
        else for (auto &k : n.kids)
            if (!k->floating) compileNode(*k, path, false);
    }
};

Compiler *Compiler::active;

// ---- results ----

struct Table {
    DBF_NO no = 0;
    bool open(const std::string &path)
    {
        std::vector<char> p(path.begin(), path.end());
        p.push_back(0);
        return !dbf_Open(&no, p.data(), DBF_ReadWrite);   // as Walls does
    }
    template <class T> bool read(unsigned long rec, T &out)
    {
        if (dbf_Go(no, rec)) return false;
        memcpy(&out, dbf_RecPtr(no), sizeof(T));
        return true;
    }
    unsigned long count() { return dbf_NumRecs(no); }
    ~Table() { if (no) dbf_Close(no); }
};

struct StrStats {   // strstats + the flags GetStats() derives
    double sys_ss[2], inc_ss[2], cxyz[3];
    DWORD sys_nc[2];
    bool floating[2], bridge[2], fixed[2];
};

void getStats(const strtyp &s, int nISOL, const WORD *nISOL_ni, const double *ssISOL, StrStats &st)   // GetStats()
{
    const WORD flag = *(const WORD *)&s.flag;
    double vdif;
    int i;
    st.floating[0] = (flag & NET_STR_FLTMSKH) != 0;
    st.floating[1] = (flag & NET_STR_FLTMSKV) != 0;
    st.bridge[0] = !st.floating[0] && (flag & NET_STR_BRIDGEH) != 0;
    st.bridge[1] = !st.floating[1] && (flag & NET_STR_BRIDGEV) != 0;
    st.fixed[0] = st.fixed[1] = false;

    if (s.sys_nc == 1) for (i = 0; i < 3; i++) st.cxyz[i] = -s.xyz[i];
    else for (i = 0; i < 3; i++) st.cxyz[i] = s.e_xyz[i] - s.xyz[i];

    for (i = 0; i < 2; i++) {
        st.sys_nc[i] = s.sys_nc - s.sys_ni[i];
        if (s.sys_nc == 1) {
            st.sys_nc[i] = nISOL - nISOL_ni[i];
            st.sys_ss[i] = ssISOL[i];
            st.inc_ss[i] = st.floating[i] ? 0.0 : s.sys_ss[i];
        }
        else {
            st.sys_ss[i] = s.sys_ss[i];
            if (!st.floating[i]) {
                if (s.hv[i] <= 0.0) { st.fixed[i] = true; vdif = 0.0; }
                else if (st.bridge[i]) vdif = 0.0;
                else vdif = s.hv[i] - s.e_hv[i];

                if (vdif > DBL_EPSILON) {
                    if (i) st.inc_ss[1] = (st.cxyz[2] * st.cxyz[2]) / vdif;
                    else st.inc_ss[0] = (st.cxyz[0] * st.cxyz[0] + st.cxyz[1] * st.cxyz[1]) / vdif;
                    vdif = (vdif + s.e_hv[i]) / vdif;
                }
                else {
                    if (!st.bridge[i]) vdif = 1.0;
                    st.inc_ss[i] = 0.0;
                }
                if (i) st.cxyz[2] *= vdif;
                else { st.cxyz[0] *= vdif; st.cxyz[1] *= vdif; }
            }
            else st.inc_ss[i] = 0.0;
        }
    }
}

void fValues(const StrStats &st, int i, std::string &status, double &f, double &uve)   // get_fuvestr()
{
    if (st.floating[i]) { status = "float"; return; }
    if (st.bridge[i]) { status = "bridge"; return; }
    if (st.fixed[i]) { status = "fixed"; return; }
    double sys_ss = st.sys_ss[i], inc_ss = st.inc_ss[i];
    if (st.sys_nc[i] > 1 && sys_ss > inc_ss) {
        sys_ss = (sys_ss - inc_ss) / (st.sys_nc[i] - 1);
        f = inc_ss / sys_ss;
        uve = i ? sys_ss : sys_ss / 2.0;
    }
    else uve = i ? inc_ss : inc_ss / 2.0;   // single isolated loop: its own UVE
}

void spherical(const double *d, double &dist, double &az, double &va)   // get_sphtyp()
{
    auto atn2 = [](double a, double b) { return (a == 0.0 && b == 0.0) ? 0.0 : atan2(a, b) * (180.0 / app_PI); };
    az = atn2(d[0], d[1]);
    if (az < 0.0) az += 360.0;
    double d2 = d[0] * d[0] + d[1] * d[1];
    va = atn2(d[2], sqrt(d2));
    dist = sqrt(d2 + d[2] * d[2]);
}

double uveOf(double ss, int n, long df) { return df > 0 ? ss / ((2 - n) * df) : -1; }   // get_uveline()

void readLoops(const Compiler &c, const nettyp &net, int comp, Table &nts, Table &ntvt, Result &res)   // SetNetwork()
{
    Component &out = res.components.back();
    int nISOL = 0;
    WORD nISOL_ni[2] = {0, 0};
    double ssISOL[2] = {0, 0};
    std::map<int, long> counts;          // system id -> traverses
    std::map<int, strtyp> firstOf;       // system id -> a string carrying the system totals
    for (long r = net.str_id1; r <= net.str_id2; r++) {
        strtyp s;
        if (!nts.read(r, s) || !s.vec_cnt) continue;
        if (s.sys_id == -1) {
            ssISOL[0] += s.sys_ss[0];
            ssISOL[1] += s.sys_ss[1];
            if (s.flag & NET_STR_FLOATH) nISOL_ni[0]++;
            if (s.flag & NET_STR_FLOATV) nISOL_ni[1]++;
            nISOL++;
        }
        else {
            counts[s.sys_id]++;
            firstOf.emplace(s.sys_id, s);
        }
    }

    long nc = nISOL;
    long ni[2] = {nISOL_ni[0], nISOL_ni[1]};
    double ss[2] = {ssISOL[0], ssISOL[1]};
    std::map<int, int> sysNumber;
    for (auto &kv : firstOf) {
        const strtyp &s = kv.second;
        nc += s.sys_nc;
        for (int i = 0; i < 2; i++) { ni[i] += s.sys_ni[i]; ss[i] += s.sys_ss[i]; }
        int number = (int)sysNumber.size() + 1;
        sysNumber[kv.first] = number;
        res.systems.push_back({comp, number, counts[kv.first], s.sys_nc,
                               uveOf(s.sys_ss[0], 0, s.sys_nc - s.sys_ni[0]),
                               uveOf(s.sys_ss[1], 1, s.sys_nc - s.sys_ni[1])});
    }
    if (nISOL)
        res.systems.push_back({comp, 0, nISOL, nISOL, uveOf(ssISOL[0], 0, nISOL - nISOL_ni[0]),
                               uveOf(ssISOL[1], 1, nISOL - nISOL_ni[1])});
    out.systems = (int)firstOf.size();
    out.loops = nc;
    if (nc) { out.uveH = uveOf(ss[0], 0, nc - ni[0]); out.uveV = uveOf(ss[1], 1, nc - ni[1]); }

    for (long r = net.str_id1; r <= net.str_id2; r++) {
        strtyp s;
        if (!nts.read(r, s) || !s.vec_cnt) continue;
        StrStats st;
        getStats(s, nISOL, nISOL_ni, ssISOL, st);
        Traverse t;
        t.component = comp;
        t.system = s.sys_id == -1 ? 0 : sysNumber[s.sys_id];
        t.id = r;
        fValues(st, 0, t.statusH, t.fH, t.uveH);
        fValues(st, 1, t.statusV, t.fV, t.uveV);
        memcpy(t.correction, st.cxyz, sizeof(t.correction));

        long id = s.id[0];
        unsigned long rec = s.vec_id;
        for (long i = s.vec_cnt; i && rec; i--) {   // SetTraverse() and GetVecData()
            vectyp v;
            if (!ntvt.read(rec, v)) break;
            if (!(v.flag & NET_VEC_FIXED)) {
                t.hzLength += sqrt(v.xyz[0] * v.xyz[0] + v.xyz[1] * v.xyz[1]);
                t.vtLength += fabs(v.xyz[2]);
            }
            int forward = id == v.id[0];
            id = v.id[forward];
            double sign = forward ? 1 : -1;
            TravShot sh;
            sh.survey = Compiler::fieldString((char *)v.filename, 8);
            sh.line = v.lineno;
            sh.from = v.id[0];
            sh.to = v.id[1];
            double xyz[3], dist, az, va;
            for (int k = 0; k < 3; k++) xyz[k] = v.xyz[k];
            if (!(v.flag & NET_VEC_FIXED)) {
                spherical(xyz, sh.dist, sh.azimuth, sh.incline);
                for (int k = 0; k < 3; k++) xyz[k] += sign * st.cxyz[k];
                spherical(xyz, dist, az, va);
                sh.dDist = dist - sh.dist;
                sh.dAzimuth = az - sh.azimuth;
                sh.dIncline = va - sh.incline;
                if (sh.dAzimuth > 180.0) sh.dAzimuth -= 360.0;
                else if (sh.dAzimuth < -180.0) sh.dAzimuth += 360.0;
            }
            t.shots.push_back(sh);
            rec = v.str_nxt_vc;
        }
        res.traverses.push_back(std::move(t));
    }
}

bool writeNTN(const std::string &path, const Result &res)   // WriteNTN()
{
    std::vector<char> p(path.begin(), path.end());
    p.push_back(0);
    DBF_NO no;
    if (dbf_Open(&no, p.data(), DBF_ReadWrite)) return false;
    int e = 0;
    for (auto &s : res.surveys) {
        if ((e = dbf_AppendZero(no))) break;
        nettyp *n = (nettyp *)dbf_RecPtr(no);
        n->flag = NET_SURVEY_FLAG;
        memset(n->name, ' ', NET_SIZNAME);
        memcpy(n->name, s.name.data(), s.name.size() < NET_SIZNAME ? s.name.size() : NET_SIZNAME);
        n->vectors = s.vectors;
        n->length = s.length;
        dbf_Mark(no);
    }
    return !dbf_Close(no) && !e;
}

int PASCAL netProgress(int) { return 0; }

void readResults(Compiler &c, const std::string &stem, Result &res)
{
    Table ntn, nts, ntp, ntvt;
    if (!ntn.open(stem + ".NTN") || !ntp.open(stem + ".NTP") || !ntvt.open(stem + ".NTV")) {
        c.diag("error", "Cannot read the adjustment results");
        return;
    }
    bool haveStrings = nts.open(stem + ".NTS");

    std::vector<std::string> segPaths(c.segIds.size());
    for (auto &kv : c.segIds) {
        std::string &p = segPaths[kv.second] = kv.first;
        bool start = true;
        for (char &ch : p) {   // '/' between the parts; the first byte of a #SEG name has its high bit set
            if (ch == SRV_SEG_DELIM) { ch = '/'; start = true; }
            else { if (start) ch &= 0x7F; start = false; }
        }
    }

    unsigned long nrec = ntvt.count();
    res.shots.reserve(nrec);
    for (unsigned long r = 1; r <= nrec; r++) {
        vectyp v;
        if (!ntvt.read(r, v)) break;
        Shot s;
        s.survey = Compiler::fieldString((char *)v.filename, 8);
        s.line = v.lineno;
        s.from = v.id[0];
        s.to = v.id[1];
        s.fixed = (v.flag & NET_VEC_FIXED) != 0;
        s.traverse = v.str_id;
        if (r <= c.north.size()) { s.compass = c.north[r - 1].first; s.declination = c.north[r - 1].second; }
        if (DWORD d = v.date[0] | ((DWORD)v.date[1] << 8) | ((DWORD)v.date[2] << 16)) {
            char b[16];
            snprintf(b, sizeof(b), "%04u-%02u-%02u", (unsigned)((d >> 9) & 0x7FFF), (unsigned)((d >> 5) & 0xF), (unsigned)(d & 0x1F));
            s.date = b;
        }
        if (v.seg_id < segPaths.size()) s.segment = segPaths[v.seg_id];
        // Shots outside every traverse are not adjusted; Walls leaves e_xyz unset for them.
        for (int k = 0; k < 3; k++) { s.raw[k] = v.xyz[k]; s.adj[k] = v.str_id ? v.e_xyz[k] : v.xyz[k]; }
        res.shots.push_back(std::move(s));
    }

    unsigned long nn = ntn.count();
    std::vector<bool> seen(c.numnames + 1, false);
    for (unsigned long r = 1; r <= nn; r++) {
        nettyp net;
        if (!ntn.read(r, net)) break;
        if (net.flag == NET_SURVEY_FLAG) continue;
        int comp = (int)res.components.size() + 1;
        Component cm;
        cm.reference = Compiler::fieldString(net.name, NET_SIZNAME);
        cm.vectors = net.vectors;
        cm.length = net.length;
        res.components.push_back(cm);
        for (unsigned long p = net.plt_id1; p && p <= net.plt_id2; p++) {
            plttyp pt;
            if (!ntp.read(p, pt)) break;
            if (!pt.end_id) { res.components.back().fixed = true; continue; }
            if ((unsigned long)pt.end_id > c.numnames || seen[pt.end_id]) continue;
            seen[pt.end_id] = true;
            res.stations.push_back({pt.end_id, comp, pt.xyz[0], pt.xyz[1], pt.xyz[2]});
        }
        if (haveStrings && net.str_id1) readLoops(c, net, comp, nts, ntvt, res);
    }
}

// FloatStr() in compile.cpp: toggle the floating status of a traverse and readjust its system.
void floatTraverses(Compiler &c, const std::string &stem, const std::vector<CompileOptions::Float> &list)
{
    Table ntn, nts, ntp, ntvt;
    if (!ntn.open(stem + ".NTN") || !ntp.open(stem + ".NTP") || !ntvt.open(stem + ".NTV") || !nts.open(stem + ".NTS")) {
        c.diag("error", "There are no loops, so there is nothing to float");
        return;
    }
    for (auto &f : list) {
        strtyp s;
        if (f.traverse < 1 || !nts.read(f.traverse, s) || !s.vec_cnt) {
            c.diag("error", "There is no traverse " + std::to_string(f.traverse) + " (see the loops command)");
            return;
        }
        NET_DATA nd;
        memset(&nd, 0, sizeof(nd));
        nd.version = NET_VERSION;
        nd.sys_id = (int)f.traverse;
        nd.net_id = f.vertical ? 1 : 0;
        nd.ntv_no = ntvt.no;
        nd.nts_no = nts.no;
        nd.ntp_no = ntp.no;
        nd.ntn_no = ntn.no;
        int e = net_Update(&nd);
        if (e) {
            char msg[256];
            c.diag("error", "Traverse " + std::to_string(f.traverse) + " cannot be floated: " +
                   (e == NET_ErrDisconnect ? "too many traverses of its system are already floating" : net_ErrMsg(msg, e)));
            return;
        }
    }
}

}  // namespace

bool loadMagModel() { static bool loaded = mag_InitModel() > 0; return loaded; }

bool utmToLatLon(double east, double north, int zone, int datum, double &lat, double &lon)
{
    MD.datum = datum;
    MD.zone = zone;
    MD.format = 0;
    MD.east = east;
    MD.north = north;
    if (MF(MAG_CVTUTM2LL3)) return false;
    lat = MD.lat.fdeg * MD.lat.isgn;
    lon = MD.lon.fdeg * MD.lon.isgn;
    return true;
}

Result compileBranch(const Project &prj, const Node &branch, const CompileOptions &opt)
{
    Result res;
    Compiler c(prj, opt, res);
    Compiler::active = &c;
    if (!loadMagModel()) { c.diag("error", "Cannot load the geomagnetic model"); return res; }

    std::string work = opt.keepDir;
    bool temporary = work.empty();
    if (temporary) {
        const char *t = getenv("TMPDIR");
        std::string tmpl = std::string(t && *t ? t : "/tmp") + "/speleokit.XXXXXX";
        std::vector<char> buf(tmpl.begin(), tmpl.end());
        buf.push_back(0);
        if (!mkdtemp(buf.data())) { c.diag("error", "Cannot create a temporary directory"); return res; }
        work = buf.data();
    }
    std::string base = branch.baseName();
    std::string stem = work + "/" + (base.empty() ? "PROJECT" : base);
    std::string ntv = stem + ".NTV";
    std::vector<char> ntvPath(ntv.begin(), ntv.end());
    ntvPath.push_back(0);

    if (!temporary) {   // never clobber work files that Walls (or an earlier run) left there
        for (const char *x : {".NTV", ".NTS", ".NTP", ".NTN", ".NTA"})
            if (!access((stem + x).c_str(), F_OK)) {
                c.diag("error", "--keep would overwrite " + stem + x + "; use an empty directory");
                return res;
            }
    }

    int e = dbf_Create(&c.dbNTV, ntvPath.data(), DBF_ReadWrite, NTV_NUMFLDS, ntvFields);
    if (!e) e = dbf_AllocCache(c.dbNTV, NTV_BUFRECS * dbf_SizRec(c.dbNTV), NTV_NUMBUFS, TRUE);
    if (e) c.diag("error", std::string("Cannot create work file: ") + dbf_Errstr(e));
    else {
        memset(&c.ntv, 0, sizeof(c.ntv));
        c.ntv.root_datum = 255;
        const PRJREF *ref = nullptr;
        if (branch.inherited(FLG_GRIDCHK | FLG_GRIDUNCHK) && (ref = branch.assignedRef())) {
            c.ntv.root_datum = ref->datum;
            c.ntv.root_zone = c.rootZone = ref->zone;
            res.datum = ref->datumname;
            res.zone = ref->zone;
            res.datumIndex = ref->datum <= REF_MAXDATUM ? ref->datum : ref->datum == REF_NAD27 ? MF_NAD27() : MF_WGS84();
        }

        std::string err;
        if (opt.index && !nta::create(stem + ".NTA", opt.styleFile, (branch.flags & 2 /* FLG_FEETUNITS */) != 0, err))
            c.diag("error", err);
        else c.compileNode(branch, "", true);
        if (opt.index) nta::close();
        c.nodeFile.clear();
        res.vectors = c.numvectors;
        res.length = c.totalLength;
        if (!c.failed && !c.numvectors) c.diag("error", "No vectors found");

        struct Hdr { DWORD checksum, maxid; } *hdr = (Hdr *)dbf_HdrRes16(c.dbNTV);
        hdr->maxid = c.numnames;
        hdr->checksum = 0;
        *(WORD *)dbf_HdrRes2(c.dbNTV) = NTV_VERSION;
        dbf_MarkHdr(c.dbNTV);
        if ((e = dbf_Close(c.dbNTV))) c.diag("error", std::string("Cannot write work file: ") + dbf_Errstr(e));

        if (!c.failed && opt.adjust) {
            NET_DATA nd;
            memset(&nd, 0, sizeof(nd));
            nd.version = NET_VERSION;
            if ((e = net_Adjust(ntvPath.data(), &nd, (TRXAPI_CB)netProgress))) {
                char msg[256];
                c.diag("error", std::string("Network adjustment failed: ") + net_ErrMsg(msg, e));
            }
            else {
                if (!writeNTN(stem + ".NTN", res)) c.diag("warning", "Cannot append survey records to the .NTN file");
                if (!opt.floats.empty()) floatTraverses(c, stem, opt.floats);
                if (!c.failed) readResults(c, stem, res);
                res.ok = !c.failed;
                if (res.ok && opt.review) opt.review(stem, res);
            }
        }
    }

    if (temporary) {   // remove exactly the files the engine creates, then the empty directory
        static const char *const ext[] = {".NTV", ".NTS", ".NTP", ".NTN", ".NTA"};
        for (const char *x : ext) remove((stem + x).c_str());
        rmdir(work.c_str());
    }
    res.ok = !c.failed;
    return res;
}
