// PROJECT.kit: see settings.h.
#include <algorithm>
#include <math.h>
#include <set>
#include <sstream>
#include <stdlib.h>
#include <string.h>
#include "output.h"
#include "sheet.h"

static std::string trim(const std::string &s)
{
    const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

static std::vector<std::string> split(const std::string &s)
{
    std::istringstream in(s);
    std::vector<std::string> out;
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}

bool readPlace(const std::string &value, Place &p)
{
    std::string v = value;
    for (char &ch : v) if (ch == ',') ch = ' ';
    const std::vector<std::string> w = split(v);
    auto number = [](const std::string &s, double &d) { char *e; d = strtod(s.c_str(), &e); return e != s.c_str() && !*e && std::isfinite(d); };
    auto rest = [&](size_t i) {   // LAT LON [ELEVATION]
        if (w.size() != i + 2 && w.size() != i + 3) return false;
        p.hasElev = w.size() == i + 3;
        return number(w[i], p.lat) && number(w[i + 1], p.lon) && (!p.hasElev || number(w[i + 2], p.elev)) && fabs(p.lat) <= 84 && fabs(p.lon) <= 180;
    };
    // Station names may be numbers: "37 38.1 31.4" could be read both ways. A latitude and longitude have decimals.
    const bool named = w.size() == 4 || (w.size() == 3 && w[0].find('.') == std::string::npos && w[2].find('.') != std::string::npos);
    double x, y;
    if (w.size() == 3 && (w[0] + w[2]).find('.') == std::string::npos && number(w[1], x) && fabs(x) <= 84 && number(w[2], y) && fabs(y) <= 180) return false;   // "3 37.5 31" too: nothing tells
    p.station = named ? w[0] : "";
    return rest(named ? 1 : 0);
}

// "" if it is right. name is brought into its usual form.
static std::string check(const std::string &group, std::string &name, const std::string &value)
{
    if (group == "entrance") return !name.empty() || split(value).size() != 1 ? "expected entrance = STATION" : "";
    if (group == "coordinates") { Place p; return !name.empty() || !readPlace(value, p) ? "expected coordinates = [STATION] LATITUDE LONGITUDE [ELEVATION], in degrees with decimals (37.0, not 37), WGS 84" : ""; }
    if (group == "word") { const std::string e = checkWord(name, value); if (e.empty()) name = wordKey(name); return e; }
    if (group == "formation") return checkFormation(name, value);   // sets the sign in small letters
    if (group == "station") return split(name).size() != 1 || value != "hanging" ? "expected station STATION = hanging (it was measured from the rope, nobody stood there)" : "";
    if (group == "sheet") { const std::string k = antetKey(name); if (k.empty()) return "unknown key of the sheet; choose from" + antetKeys(); name = k; return ""; }
    if (group == "map") {   // options of map to use every time
        static const char *const names[] = {"format", "cuts", "cut-content", "sketch", "views", "section", "start", "scale", "page", "legend", "slope", "overview"};
        std::string list;
        for (const char *n : names) { if (name == n) return ""; list += std::string(" ") + n; }
        return "expected map OPTION, one of" + list;
    }
    return "unknown fact " + group + "; choose from entrance, coordinates, word WORDS, formation STATION SIGN, station STATION, sheet KEY, map OPTION";
}

static void readKey(const std::string &key, Setting &s)   // [?] [@BRANCH] GROUP [NAME]
{
    std::string k = trim(key);
    if (!k.empty() && k[0] == '?') { s.assumed = true; k = trim(k.substr(1)); }
    if (!k.empty() && k[0] == '@') { const size_t e = std::min(k.size(), k.find_first_of(" \t")); s.branch = k.substr(1, e - 1); k = trim(k.substr(e)); }
    const size_t e = std::min(k.size(), k.find_first_of(" \t"));
    s.group = k.substr(0, e);
    s.name.clear();
    for (auto &w : split(k.substr(e))) s.name += (s.name.empty() ? "" : " ") + w;
}

int loadSettings(Command &c)
{
    Settings &t = c.settings;
    if (t.loaded) return OK;
    t.loaded = true;
    if (c.prj.file.empty()) return OK;   // a Survex file
    t.path = c.prj.file;
    if (t.path.size() > 4 && !strcasecmp(t.path.c_str() + t.path.size() - 4, ".wpj")) t.path.resize(t.path.size() - 4);
    t.path += ".kit";
    FILE *f = fopen(t.path.c_str(), "rb");
    if (!f) return OK;
    fclose(f);
    std::string data, line;
    if (!slurp(t.path, data)) return c.fail("cannot read " + t.path, FAILURE);
    if (!data.compare(0, 3, "\xEF\xBB\xBF")) data.erase(0, 3);
    std::istringstream in(data);
    for (long n = 1; std::getline(in, line); n++) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        size_t eq = line.find('=');
        Setting s;
        s.line = n;
        readKey(line.substr(0, eq), s);
        if (s.group == "formation" || s.group == "station") { eq = line.rfind('='); s = Setting(); s.line = n; readKey(line.substr(0, eq), s); }   // station names may have one
        if (eq != std::string::npos) s.value = trim(line.substr(eq + 1));
        const std::string wrong = eq == std::string::npos ? "expected KEY = VALUE" : check(s.group, s.name, s.value);
        if (!wrong.empty()) return c.fail(t.path + " line " + str(n) + ": " + wrong, USAGE_ERROR);
        t.all.push_back(s);
    }
    return OK;
}

std::vector<const Setting *> settingsFor(const Command &c, const std::string &group)
{
    std::vector<const Setting *> out;
    for (int own = 0; own < 2; own++)
        for (auto &s : c.settings.all) {
            if (s.group != group || own != (int)!s.branch.empty()) continue;
            bool ok;
            if (!own || c.prj.find(ansi(s.branch, ok)) == c.branch) out.push_back(&s);
        }
    return out;
}

const Setting *settingFor(const Command &c, const std::string &group)
{
    const std::vector<const Setting *> v = settingsFor(c, group);
    return v.empty() ? nullptr : v.back();
}

void usedSetting(Command &c, const Setting &s)
{
    if (!s.assumed) return;
    const std::string say = "Assumed, nobody confirmed it: " + s.label() + " = " + s.value + " (" + c.settings.path + ")";
    for (auto &d : c.out.diags) if (d.message == say) return;
    c.out.diags.push_back({"info", "", say, 0, 0});
}

int hangingStations(Command &c, Result &r)
{
    if (int code = loadSettings(c)) return code;
    std::set<std::string> names;
    for (auto *s : settingsFor(c, "station")) { names.insert(stationKey(s->name)); usedSetting(c, *s); }
    if (!names.empty()) for (auto &s : r.stations) if (names.count(stationKey(text(stationName(r, s.id))))) r.hanging.push_back(s.id);
    return OK;
}

int mapFacts(Command &c, const std::vector<std::string> &names)
{
    int code = c.loadProjectArg();
    if (code || (code = loadSettings(c))) return code;
    std::map<std::string, const Setting *> now;   // of the branch last
    for (auto *s : settingsFor(c, "map")) now[s->name] = s;
    std::string used;
    for (auto &n : names) {
        const auto i = now.find(n);
        if (i == now.end() || c.has(n.c_str())) continue;
        if ((n == "legend" || n == "slope" || n == "overview") && c.get("format", "speleokit") == "speleokit") continue;
        if (n == "start" && c.get("section") != "unrolled") continue;
        std::string v = i->second->value;
        if (n == "sketch" && v[0] != '/') v = c.prj.dir + v;   // next to the project
        if (n == "format" && v.find_first_of("./") != std::string::npos && v[0] != '/') v = c.prj.dir + v;   // a template file there too
        c.opts[n] = v;
        usedSetting(c, *i->second);
        used += (used.empty() ? "" : ", ") + n + "=" + i->second->value;
    }
    if (!used.empty()) c.out.summary.push_back({"options_from_facts", quoted(used)});
    return OK;
}

static void listThem(Command &c)
{
    Table t{"settings", {"key", "value", "branch", "status", "#line"}, {}};
    for (auto &s : c.settings.all) t.rows.push_back({s.group + (s.name.empty() ? "" : " " + s.name), s.value, s.branch, s.assumed ? "assumed" : "confirmed", str(s.line)});
    c.out.tables.push_back(t);
}

int cmdSettings(Command &c)
{
    const std::string only = c.get("branch");
    c.opts.erase("branch");   // here it says whom the setting is for; stations are looked up everywhere
    int code = c.loadProjectArg();
    if (code || (code = loadSettings(c))) return code;
    Settings &t = c.settings;
    c.out.summary.push_back({"file", quoted(t.path)});
    if (c.name == "facts") { listThem(c); return OK; }

    Setting s;
    readKey(c.arg(1), s);
    if (c.arg(1).find_first_of(s.group == "formation" || s.group == "station" ? "\n" : "=\n#") != std::string::npos || c.arg(2).find('\n') != std::string::npos) return c.fail("the key has no = or #, and key and value are one line", USAGE_ERROR);
    bool ok = true;
    if (!only.empty()) s.branch = only;
    if (!s.branch.empty() && !c.prj.find(ansi(s.branch, ok))) return c.fail("no book or survey named " + s.branch, NOT_FOUND);
    if (s.branch.find_first_of(" \t") != std::string::npos) return c.fail("give the file name of the survey for --branch, without blanks", USAGE_ERROR);
    s.assumed |= c.has("assumed");
    s.value = trim(c.arg(2));
    const bool remove = c.has("remove");
    if (remove ? c.args.size() > 2 || s.assumed : s.value.empty()) return c.fail(remove ? "--remove takes only the key" : "a value is missing; to delete one use --remove", USAGE_ERROR);
    std::string wrong;
    if (!remove) wrong = check(s.group, s.name, s.value);
    else if (s.group == "word") s.name = wordKey(s.name);
    else if (s.group == "sheet") s.name = antetKey(s.name);
    else if (s.group == "formation") s.name = formationKey(s.name);
    if (!wrong.empty()) return c.fail(wrong, USAGE_ERROR);
    const Setting *old = nullptr;
    std::set<long> twice;                    // somebody wrote it into the file more than once; the last one counts
    for (auto &o : t.all) if (o.group == s.group && o.name == s.name && !strcasecmp(o.branch.c_str(), s.branch.c_str())) { if (old) twice.insert(old->line); old = &o; }
    if (remove && !old) return c.fail("there is no fact " + s.label() + " (see: facts)", NOT_FOUND);

    std::string station;
    Place p;
    if (s.group == "entrance") station = s.value;
    if (s.group == "formation") station = split(s.name)[0];
    if (s.group == "station") station = s.name;
    if (s.group == "coordinates" && readPlace(s.value, p)) station = p.station;
    if (!remove && !station.empty() && !c.has("force")) {
        CompileOptions co;
        Result r;
        const size_t before = c.out.diags.size();
        const bool good = !c.compile(co, r);
        c.out.diags.erase(c.out.diags.begin(), c.out.diags.end() - before);
        bool found = false;
        std::string like;
        for (auto &x : r.stations) {
            const std::string name = text(stationName(r, x.id));
            found |= name == station || (stationKey(name) == stationKey(station));
            if (!strcasecmp(name.c_str(), station.c_str()) || (name.size() > station.size() && !strcasecmp(name.c_str() + name.size() - station.size() - 1, (":" + station).c_str()))) like += (like.empty() ? "" : " or ") + name;
        }
        if (!good) c.out.diags.push_back({"warning", "", "The survey has errors, so station " + station + " was not looked up", 0, 0});
        else if (!found) return c.fail("no station " + station + " in the project" + (like.empty() ? "" : " (" + like + "?)") + "; --force stores it anyway, for example for a detached survey", NOT_FOUND);
    }

    std::string data, out, line;
    if (old && !slurp(t.path, data)) return c.fail("cannot read " + t.path, FAILURE);
    if (!old) { FILE *f = fopen(t.path.c_str(), "rb"); if (f) { fclose(f); if (!slurp(t.path, data)) return c.fail("cannot read " + t.path, FAILURE); } }
    const std::string mine = (s.assumed ? "? " : "") + s.label() + " = " + s.value;
    if (data.empty()) data = "# SpeleoKit: what is known beyond the survey. Change it with: speleokit fact\n# A line that starts with ? is assumed, nobody confirmed it.\n";
    if (data.back() != '\n') data += '\n';
    std::istringstream in(data);
    for (long n = 1; std::getline(in, line); n++) {
        if (twice.count(n)) continue;
        if (!old || n != old->line) out += line + "\n";
        else if (!remove) out += mine + "\n";
    }
    if (!old) out += mine + "\n";
    const std::string part = t.path + ".new";
    FILE *f = fopen(part.c_str(), "wb");
    bool written = f && fwrite(out.data(), 1, out.size(), f) == out.size();
    if (f) written &= !fclose(f);
    if (!written || rename(part.c_str(), t.path.c_str())) { ::remove(part.c_str()); return c.fail("cannot write " + t.path, FAILURE); }
    c.out.summary.push_back({"before", old ? quoted((old->assumed ? "? " : "") + old->label() + " = " + old->value) : "null"});
    if (s.group == "coordinates" && !remove) c.out.summary.push_back({"position", quoted(num(fabs(p.lat), 6) + (p.lat < 0 ? " S, " : " N, ") + num(fabs(p.lon), 6) + (p.lon < 0 ? " W" : " E") + (p.hasElev ? ", " + num(p.elev, 1) + " m" : ", elevation unknown"))});
    c.out.summary.push_back({"now", remove ? "null" : quoted(mine)});
    t = Settings();
    if ((code = loadSettings(c))) return code;
    listThem(c);
    return OK;
}
