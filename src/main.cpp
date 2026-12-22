// speleokit: command line front end for the Walls cave survey engine.
#include <algorithm>
#include <functional>
#include <stdlib.h>
#include <trx_str.h>
#include "output.h"
#include "help.h"

std::string stationName(const Result &r, long id)
{
    if (!id) return "<REF>";
    auto it = r.names.find(id);
    return it == r.names.end() ? "#" + str(id) : it->second;
}

namespace {

void treeRows(const Project &prj, const Node &n, int depth, Table &t)
{
    std::string status = n.floating && depth ? "detached" : "";
    if (n.leaf && !n.isOther() && !n.name.empty() && prj.surveyPath(n).empty()) status += status.empty() ? "missing" : " missing";
    t.rows.push_back({str(depth), n.leaf ? (n.isOther() ? "file" : "survey") : "book", n.name, std::string(depth * 2, ' ') + n.title,
                      status, n.options});
    for (auto &k : n.kids) treeRows(prj, *k, depth + 1, t);
}

std::string name(const Result &r, long id) { return stationName(r, id); }
double horizontal(const double *v) { return sqrt(v[0] * v[0] + v[1] * v[1]); }
double length(const double *v) { return sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
double azimuth(const double *v) { double a = v[0] || v[1] ? atan2(v[0], v[1]) * 180 / M_PI : 0; return a < 0 ? a + 360 : a; }
double incline(const double *v) { return v[0] || v[1] || v[2] ? atan2(v[2], horizontal(v)) * 180 / M_PI : 0; }

long findStation(const Result &r, const std::string &arg)
{
    for (const Station &s : r.stations) if (text(name(r, s.id)) == arg) return s.id;
    for (const Station &s : r.stations) if (!strcasecmp(text(name(r, s.id)).c_str(), arg.c_str())) return s.id;
    return 0;
}

Table stationTable(const Result &r, const std::function<bool(const Station &)> &keep, bool latlon)
{
    Table t{"stations", {"name", "#component", "#east", "#north", "#up", "fixed"}, {}};
    if (latlon) { t.cols.push_back("#latitude"); t.cols.push_back("#longitude"); }
    for (const Station &s : r.stations) {
        if (!keep(s)) continue;
        t.rows.push_back({name(r, s.id), str(s.component), num(s.e), num(s.n), num(s.u), r.components[s.component - 1].fixed ? "yes" : "no"});
        if (!latlon) continue;
        double lat, lon;
        bool ok = r.components[s.component - 1].fixed && utmToLatLon(s.e, s.n, r.zone, r.datumIndex, lat, lon);
        t.rows.back().push_back(ok ? num(lat, 7) : "");
        t.rows.back().push_back(ok ? num(lon, 7) : "");
    }
    return t;
}

Table shotTable(const Result &r, const std::function<bool(const Shot &)> &keep)
{
    Table t{"shots", {"survey", "#line", "from", "to", "#east", "#north", "#up", "#adj_east", "#adj_north", "#adj_up", "#traverse",
                      "#distance", "#azimuth", "#inclination", "date", "segment"}, {}};
    for (const Shot &s : r.shots)
        if (keep(s))
            t.rows.push_back({s.survey, str(s.line), name(r, s.from), name(r, s.to), num(s.raw[0]), num(s.raw[1]), num(s.raw[2]),
                              num(s.adj[0]), num(s.adj[1]), num(s.adj[2]), s.traverse ? str(s.traverse) : "",
                              s.fixed ? "" : num(length(s.raw)), s.fixed ? "" : num(azimuth(s.raw), 2),
                              s.fixed ? "" : num(incline(s.raw), 2), s.date, s.segment});
    return t;
}

template <class T, class F> void annotationRows(const std::vector<T> &v, long only, Table &t, F row)
{
    for (const T &x : v)
        if (!only || x.station == only) t.rows.push_back(row(x));
}

Table noteTable(const Result &r, long only)
{
    Table t{"notes", {"station", "note"}, {}};
    annotationRows(r.notes, only, t, [&](const Note &n) { return std::vector<std::string>{name(r, n.station), n.text}; });
    return t;
}
Table flagTable(const Result &r, long only)
{
    Table t{"flags", {"station", "flag"}, {}};
    annotationRows(r.flags, only, t, [&](const Flag &f) { return std::vector<std::string>{name(r, f.station), f.flag}; });
    return t;
}
Table lrudTable(const Result &r, long only)
{
    Table t{"lrud", {"station", "#left", "#right", "#up", "#down", "#azimuth", "kind", "survey", "#line"}, {}};
    auto dim = [](float d) { return (d == -9999.0f || d == 9999.0f) ? std::string() : num(d, 2); };
    annotationRows(r.lruds, only, t, [&](const Lrud &l) {
        const bool w = l.splay;   // the wall shot's own measurements are its end point
        return std::vector<std::string>{name(r, l.station), dim(l.dim[0]), w ? "" : dim(l.dim[1]), w ? "" : dim(l.dim[2]), w ? "" : dim(l.dim[3]),
                                        dim(l.azimuth), w ? "wall shot, " + num(l.dim[1], 2) + " m out, " + num(fabs(l.dim[2] - l.dim[3]), 2) + (l.dim[2] < l.dim[3] ? " m down" : " m up") : "lrud",
                                        l.survey, str(l.line)};
    });
    return t;
}

double worst(const Traverse &t) { return std::max(t.fH, t.fV); }

Table loopTable(const Result &r, const std::vector<const Traverse *> &list)
{
    Table t{"traverses", {"#id", "#component", "#system", "#shots", "from", "to", "surveys", "#f_horiz", "#uve_horiz", "status_horiz",
                          "#f_vert", "#uve_vert", "status_vert", "#corr_east", "#corr_north", "#corr_up", "#hz_length"}, {}};
    for (const Traverse *p : list) {
        const Traverse &v = *p;
        std::vector<std::string> surveys;
        std::map<long, int> ends;
        for (const TravShot &s : v.shots) {
            if (std::find(surveys.begin(), surveys.end(), s.survey) == surveys.end()) surveys.push_back(s.survey);
            ends[s.from]++;
            ends[s.to]++;
        }
        std::vector<long> open;
        for (auto &kv : ends) if (kv.second % 2) open.push_back(kv.first);
        std::string list_;
        for (auto &s : surveys) list_ += (list_.empty() ? "" : " ") + s;
        std::string from = open.size() == 2 ? name(r, open[0]) : v.shots.empty() ? "" : name(r, v.shots[0].from);
        std::string to = open.size() == 2 ? name(r, open[1]) : from;
        t.rows.push_back({str(v.id), str(v.component), str(v.system), str(v.shots.size()), from, to, list_,
                          opt(v.fH), opt(v.uveH), v.statusH, opt(v.fV), opt(v.uveV), v.statusV,
                          num(v.correction[0]), num(v.correction[1]), num(v.correction[2]), num(v.hzLength)});
    }
    return t;
}

void fillSummary(const Result &r, Output &o)
{
    o.summary.push_back({"vectors", str(r.vectors)});
    o.summary.push_back({"length_m", num(r.length)});
    o.summary.push_back({"stations", str(r.stations.size())});
    o.summary.push_back({"units", quoted("metres")});
    o.summary.push_back({"datum", r.datum.empty() ? "null" : quoted(r.datum)});
    o.summary.push_back({"utm_zone", r.datum.empty() ? "null" : str(r.zone)});
}

}  // namespace

int cmdQuery(Command &c)
{
    Output &o = c.out;
    const std::string &cmd = c.name, arg = c.arg(1);
    int code = c.loadProjectArg();
    if (code) return code;
    if (cmd == "tree") {
        Table t{"nodes", {"#depth", "type", "name", "title", "status", "options"}, {}};
        treeRows(c.prj, *c.branch, 0, t);
        o.tables.push_back(std::move(t));
        return OK;
    }
    CompileOptions copt;
    Result r;
    code = c.compile(copt, r);
    if (cmd == "check") {
        if (!code) fillSummary(r, o);   // partial counts would mislead
        return code;
    }
    if (code) return code;
    if (c.has("latlon") && r.datum.empty()) return c.fail("--latlon needs a branch with grid-relative coordinates", USAGE_ERROR);

    if (cmd == "summary") {
        fillSummary(r, o);
        Table c{"components", {"#component", "reference", "fixed", "#vectors", "#length_m", "#loops", "#systems",
                               "#uve_horiz", "#uve_vert"}, {}};
        for (size_t i = 0; i < r.components.size(); i++) {
            const Component &k = r.components[i];
            c.rows.push_back({str(i + 1), k.reference, k.fixed ? "yes" : "no", str(k.vectors), num(k.length),
                              str(k.loops), str(k.systems), opt(k.uveH), opt(k.uveV)});
        }
        Table y{"loop_systems", {"#component", "#system", "#traverses", "#loops", "#uve_horiz", "#uve_vert"}, {}};
        for (const LoopSystem &s : r.systems)
            y.rows.push_back({str(s.component), str(s.system), str(s.traverses), str(s.loops), opt(s.uveH), opt(s.uveV)});
        Table s{"surveys", {"name", "title", "#vectors", "#length_m", "file"}, {}};
        for (const Survey &v : r.surveys) s.rows.push_back({v.name, v.title, str(v.vectors), num(v.length), v.file});
        o.tables = {std::move(c), std::move(y), std::move(s)};
    }
    else if (cmd == "stations") {
        o.tables.push_back(stationTable(r, [&](const Station &s) {
            return arg.empty() || strcasestr(text(name(r, s.id)).c_str(), arg.c_str());
        }, c.has("latlon")));
    }
    else if (cmd == "station") {
        long id = findStation(r, arg);
        if (!id) return c.fail("no station named " + arg, 4);
        o.tables = {stationTable(r, [&](const Station &s) { return s.id == id; }, c.has("latlon")),
                    shotTable(r, [&](const Shot &s) { return s.from == id || s.to == id; }),
                    noteTable(r, id), flagTable(r, id), lrudTable(r, id)};
    }
    else if (cmd == "distance") {
        const Station *end[2] = {};
        for (int i = 0; i < 2; i++) {
            long id = findStation(r, c.arg(1 + i));
            if (!id) return c.fail("no station named " + c.arg(1 + i), 4);
            for (const Station &s : r.stations) if (s.id == id) end[i] = &s;
        }
        if (end[0]->component != end[1]->component)
            return c.fail("the stations are not connected: components " + str(end[0]->component) + " and " + str(end[1]->component), 4);
        double d[3] = {end[1]->e - end[0]->e, end[1]->n - end[0]->n, end[1]->u - end[0]->u};
        for (auto &kv : std::vector<std::pair<const char *, std::string>>{
                 {"from", quoted(name(r, end[0]->id))}, {"to", quoted(name(r, end[1]->id))}, {"east", num(d[0])}, {"north", num(d[1])},
                 {"up", num(d[2])}, {"horizontal_m", num(horizontal(d))}, {"distance_m", num(length(d))},
                 {"azimuth", num(azimuth(d), 2)}, {"inclination", num(incline(d), 2)}})
            o.summary.push_back({kv.first, kv.second});
    }
    else if (cmd == "shots") {
        o.tables.push_back(shotTable(r, [&](const Shot &s) { return arg.empty() || !strcasecmp(s.survey.c_str(), arg.c_str()); }));
        if (!arg.empty() && o.tables[0].rows.empty()) return c.fail("no shots in a survey named " + arg, 4);
    }
    else if (cmd == "loops") {
        std::vector<const Traverse *> list;
        for (const Traverse &t : r.traverses) list.push_back(&t);
        std::stable_sort(list.begin(), list.end(), [](const Traverse *a, const Traverse *b) { return worst(*a) > worst(*b); });
        o.summary.push_back({"traverses", str(list.size())});
        o.tables.push_back(loopTable(r, list));
    }
    else if (cmd == "loop") {
        const Traverse *t = nullptr;
        for (const Traverse &x : r.traverses) if (str(x.id) == arg) t = &x;
        if (!t) return c.fail("no traverse with id " + arg + " (see: loops)", 4);
        Table s{"shots", {"survey", "#line", "from", "to", "#distance", "#azimuth", "#inclination",
                          "#d_distance", "#d_azimuth", "#d_inclination"}, {}};
        for (const TravShot &h : t->shots)
            s.rows.push_back({h.survey, str(h.line), name(r, h.from), name(r, h.to), num(h.dist), num(h.azimuth, 2),
                              num(h.incline, 2), num(h.dDist), fabs(h.incline) > 89.9 ? "" : num(h.dAzimuth, 2), num(h.dIncline, 2)});
        o.tables = {loopTable(r, {t}), std::move(s)};
    }
    else if (cmd == "notes") o.tables.push_back(noteTable(r, 0));
    else if (cmd == "flags") o.tables.push_back(flagTable(r, 0));
    else o.tables.push_back(lrudTable(r, 0));
    if (c.has("latlon"))
        for (const Component &k : r.components)
            if (!k.fixed) o.diags.push_back({"warning", "", "Component with reference station " + k.reference +
                                             " has no #FIX control, so it has no latitude and longitude", 0, 0});
    return OK;
}

int Command::loadProjectArg()
{
    if (branch) return OK;
    std::string error;
    out.project = args[0];
    if (!loadProject(args[0], prj, error)) return fail(error, FAILURE);
    branch = prj.root.get();
    if (has("branch")) {
        bool ok;
        if (!(branch = prj.find(ansi(get("branch"), ok)))) return fail("no book or survey named " + get("branch"), NOT_FOUND);
    }
    return OK;
}

int Command::compile(CompileOptions &o, Result &r)
{
    o.checkDuplicates = has("check-duplicates");
    o.keepDir = get("keep");
    std::string list = get("float");   // 12,15v,20h
    for (size_t i = 0; i < list.size();) {
        char *end;
        long id = strtol(list.c_str() + i, &end, 10);
        if (id < 1 || (*end && !strchr("hv,", *end))) return fail("--float takes traverse ids with an optional h or v, for example 12,15v", USAGE_ERROR);
        if (*end != 'v') o.floats.push_back({id, false});
        if (*end != 'h') o.floats.push_back({id, true});
        if (*end == 'h' || *end == 'v') end++;
        if (*end && *end != ',') return fail("--float takes traverse ids with an optional h or v, for example 12,15v", USAGE_ERROR);
        i = end - list.c_str() + (*end == ',');
    }
    r = compileBranch(prj, *branch, o);
    out.diags.insert(out.diags.begin(), r.diags.begin(), r.diags.end());
    if (r.ok) for (const char *n : {"map", "model", "kml", "cuts"}) if (name == n) return hangingStations(*this, r);
    return r.ok ? OK : SURVEY_ERRORS;
}

int main(int argc, char **argv)
{
    Command c;
    long limit = -1;
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "--json")) c.json = true;   // errors in JSON from the start
    const Spec *spec = nullptr;
    bool help = false, literal = false;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (literal || a.size() < 3 || a.compare(0, 2, "--")) {
            if (a == "-h") help = true;
            else if (!spec && a == "help") help = true;
            else if (!spec) {
                for (const Spec &s : specs) if (a == s.name) spec = &s;
                if (!spec) return c.fail("unknown command " + a + " (see: speleokit help)", USAGE_ERROR);
                c.name = a;
            }
            else c.args.push_back(a);
            continue;
        }
        a.erase(0, 2);
        std::string v;
        size_t eq = a.find('=');
        bool attached = eq != std::string::npos;
        if (attached) { v = a.substr(eq + 1); a.resize(eq); }
        if (a == "help") { help = true; continue; }
        const Option *op = nullptr;
        for (const Option &x : options) if (a == x.name) op = &x;
        if (!op) return c.fail("unknown option --" + a, USAGE_ERROR);
        if (op->value && !attached) {
            if (++i >= argc) return c.fail("--" + a + " needs " + op->value, USAGE_ERROR);
            v = argv[i];
        }
        if (!op->value && attached) return c.fail("--" + a + " takes no value", USAGE_ERROR);
        if (c.has(a.c_str()) && (a == "color" || a == "float")) c.opts[a] += "," + v;
        else c.opts[a] = v;
    }
    c.out.command = c.name;
    if (help || !spec) { printHelp(help ? stdout : stderr, spec); return help ? OK : USAGE_ERROR; }
    for (auto &kv : c.opts)
        if (!accepts(*spec, kv.first)) return c.fail("--" + kv.first + " does not apply to " + c.name + " (see: speleokit help " + c.name + ")", USAGE_ERROR);
    if ((int)c.args.size() < spec->minArgs || (int)c.args.size() > spec->maxArgs)
        return c.fail(std::string("usage: speleokit ") + spec->name + " " + spec->usage, USAGE_ERROR);
    if (c.has("encoding")) {
        if (c.get("encoding") != "cp1252" && c.get("encoding") != "cp1254") return c.fail("--encoding is cp1252 or cp1254", USAGE_ERROR);
        turkish = c.get("encoding") == "cp1254";
    }
    c.csv = c.has("csv");
    if (c.has("limit")) limit = atol(c.get("limit").c_str());

    int code = spec->run(c);
    if (c.printed) return code;
    c.out.code = code;
    if (looksTurkish && !c.has("encoding")) c.out.diags.push_back({"info", "", "The project seems to have Turkish text: add --encoding cp1254 to see it right", 0, 0});
    if (limit >= 0)
        for (Table &t : c.out.tables)
            if (t.rows.size() > (size_t)limit) t.rows.resize(limit);
    if (c.name == "check" && !c.json && !c.csv) {
        printDiags(c.out.diags, stdout);
        c.out.diags.clear();
    }
    print(c.out, c.json, c.csv);
    return code;
}
