// Formations from the notes of the survey: "dikit, guano" at c2 is a stalagmite and guano at c2.
#include <algorithm>
#include <math.h>
#include <set>
#include <sstream>
#include <stdlib.h>
#include <string.h>
#include "formations.h"
#include "output.h"

// Lower case without Turkish or other accents, words separated by one blank.
static std::vector<std::string> words(const std::string &s)
{
    static const char *const from[] = {"ç", "Ç", "ğ", "Ğ", "ı", "İ", "ö", "Ö", "ş", "Ş", "ü", "Ü", "â", "Â", "î", "û", "þ", "Þ", "ð", "Ð", "ý", "Ý"};   // the last six: Turkish read with the western code page
    static const char to[] = "ccggiioossuuaaiussggii";
    std::vector<std::string> out(1);
    for (size_t i = 0; i < s.size();) {
        char ch = s[i];
        size_t step = 1;
        if ((unsigned char)ch >= 0x80) {
            ch = '\0';
            for (size_t k = 0; k < sizeof(from) / sizeof(*from); k++) if (!s.compare(i, strlen(from[k]), from[k])) { ch = to[k]; step = strlen(from[k]); }
        }
        i += step;
        if (ch >= 'A' && ch <= 'Z') ch += 32;
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) out.back() += ch;
        else if (!out.back().empty() && ch) out.push_back("");
    }
    if (out.back().empty()) out.pop_back();
    return out;
}

struct Meaning { std::vector<std::string> phrase; std::string sign; const Setting *from = nullptr; };
static const char *const known[][2] = {   // an empty sign: a word that looks like one but is not
    {"dikit", "stalagmite"}, {"stalagmit", "stalagmite"}, {"stalagmite", "stalagmite"},
    {"sarkit", "stalactite"}, {"stalaktit", "stalactite"}, {"stalactite", "stalactite"},
    {"sutun", "column"}, {"column", "column"}, {"makarna", "straws"}, {"makarna sarkit", "straws"}, {"straw", "straws"}, {"soda straw", "straws"},
    {"perde", "curtain"}, {"curtain", "curtain"}, {"drapery", "curtain"}, {"akmatas", "flowstone"}, {"akma tas", "flowstone"}, {"ortu damlatas", "flowstone"}, {"flowstone", "flowstone"},
    {"kristal", "crystal"}, {"crystal", "crystal"}, {"damlatas havuzu", "gours"}, {"traverten", "gours"}, {"gour", "gours"}, {"rimstone", "gours"},
    {"blok", "boulders"}, {"moloz", "boulders"}, {"kaya", "boulders"}, {"tas", "boulders"}, {"boulder", "boulders"}, {"breakdown", "boulders"},
    {"cikinti kaya", ""}, {"kaya cikinti", ""}, {"kaya cikintisi", ""}, {"ana kaya", ""}, {"yerli kaya", ""}, {"kaya duvar", ""}, {"bedrock", ""},
    {"cakil", "gravel"}, {"gravel", "gravel"}, {"kil", "clay"}, {"camur", "clay"}, {"clay", "clay"}, {"mud", "clay"}, {"kum", "soil"}, {"toprak", "soil"}, {"sand", "soil"}, {"soil", "soil"},
    {"guano", "guano"}, {"su", "water"}, {"gol", "water"}, {"dere", "water"}, {"golet", "water"}, {"water", "water"}, {"lake", "water"}, {"stream", "water"},
    {"su baslangic", "spring"}, {"su basi", "spring"}, {"su cikis", "spring"}, {"kaynak", "spring"}, {"spring", "spring"}, {"water start", "spring"}, {"start of water", "spring"},
    {"kuyu", "pit"}, {"inis", "pit"}, {"pit", "pit"}, {"bolt", "bolt"}};
static const char *const giant[] = {"dev", "buyuk", "koca", "iri", "giant", "big", "large", "huge"};
static const char *const allowed[] = {"stalagmite", "stalactite", "column", "straws", "curtain", "flowstone", "gours", "crystal", "boulders", "gravel", "clay", "soil", "guano", "water", "spring", "pit", "bolt", "big", "nothing"};   // big: no sign of its own, it makes the one next to it bigger

static bool same(const std::string &word, const std::string &stem)
{
    static const char *const ends[] = {"", "ler", "lar", "leri", "lari", "i", "u", "li", "lu", "s", "es"};
    if (word.compare(0, stem.size(), stem)) return false;
    const std::string rest = word.substr(stem.size());
    for (const char *e : ends) if (rest == e) return true;
    return false;
}

std::string wordKey(const std::string &s) { std::string k; for (auto &w : words(s)) k += (k.empty() ? "" : " ") + w; return k; }

std::string checkWord(const std::string &name, const std::string &value)
{
    std::string list;
    for (const char *s : allowed) { if (value == s && !words(name).empty()) return ""; list += std::string(" ") + s; }
    return "expected WORDS = one of" + list;
}

// Of files read with the western code page: the letters of a Turkish station name.
std::string stationKey(const std::string &name)
{
    static const char *const from[] = {"þ", "Þ", "ð", "Ð", "ý", "Ý"}, *const to[] = {"ş", "Ş", "ğ", "Ğ", "ı", "İ"};
    std::string s = name;
    for (int k = 0; k < 6; k++) for (size_t i = 0; (i = s.find(from[k], i)) != std::string::npos;) s.replace(i, strlen(from[k]), to[k]);
    return s;
}

std::string formationKey(const std::string &name)   // STATION SIGN, the sign in small letters
{
    std::string s = name;
    for (size_t i = s.rfind(' '); i != std::string::npos && i < s.size(); i++) if (s[i] >= 'A' && s[i] <= 'Z') s[i] += 32;
    return s;
}

// "" or what is wrong. The name is in its usual form.
static std::string readFormation(const std::string &name, const std::string &value, NoteSign &s, bool &hide)
{
    const size_t gap = name.rfind(' ');
    const std::string sign = gap == std::string::npos ? "" : name.substr(gap + 1);
    auto real = [](const std::string &w) { for (const char *a : allowed) if (w == a && w != "big" && w != "nothing") return true; return false; };
    std::string list;
    for (const char *a : allowed) if (real(a)) list += std::string(" ") + a;
    if (gap == std::string::npos || !gap) return "expected formation STATION SIGN = yes | hide | big | height M | radius M | at EAST,NORTH; SIGN is one of" + list;
    if (!real(sign)) {
        std::string hint;
        for (auto &k : known) if (hint.empty() && *k[1] && same(wordKey(sign), k[0])) hint = std::string(" (") + k[1] + "?)";
        if (hint.empty() && real(wordKey(name.substr(0, name.find(' '))))) hint = " (the station comes first, then the sign)";
        return "unknown sign " + sign + hint + "; choose from" + list;
    }
    if (name.find(' ') != gap) return "a station name has no blanks: expected formation STATION SIGN";
    s.sign = sign;
    s.big = false;
    s.fact = true;
    hide = false;
    std::vector<std::string> w;
    std::istringstream in(value);
    for (std::string x; in >> x;) { for (char &ch : x) if (ch >= 'A' && ch <= 'Z') ch += 32; w.push_back(x); }
    auto number = [](const std::string &t, double &d) { char *e; d = strtod(t.c_str(), &e); return e != t.c_str() && !*e && std::isfinite(d); };
    std::set<std::string> seen;
    for (size_t i = 0; i < w.size(); i++) {
        const std::string &k = w[i];
        if (!seen.insert(k == "width" ? "radius" : k).second) return (k == "width" || k == "radius" ? "radius or width" : k) + " is there twice";
        if (k == "yes") continue;
        if (k == "hide") { hide = true; continue; }
        if (k == "big") { s.big = true; continue; }
        if (k == "height" || k == "radius" || k == "width") {
            double d = 0;
            if (i + 1 >= w.size() || !number(w[i + 1], d) || !(d > 0)) return k + " needs a number of metres, for example: " + k + " 1.5";
            if (d > 100) return k + " " + w[i + 1] + " is too much; it is in metres, at most 100";
            (k == "height" ? s.height : s.radius) = k == "width" ? d / 2 : d;
            i++;
            continue;
        }
        if (k == "at") {
            const std::string t = i + 1 < w.size() ? w[i + 1] : "";
            const size_t comma = t.find(',');
            if (comma == std::string::npos || !number(t.substr(0, comma), s.by.x) || !number(t.substr(comma + 1), s.by.y)) return "at needs metres east and north of the station without a blank, for example: at 0.5,-1";
            if (norm(s.by) > 100) return "at " + t + " is more than 100 m from the station; use a station that is closer";
            s.placed = true;
            i++;
            continue;
        }
        return "unknown word " + k + "; a formation is yes, hide, big, height M, radius M, width M, at EAST,NORTH";
    }
    if (w.empty()) return "expected yes, hide, big, height M, radius M, width M or at EAST,NORTH";
    if (hide && w.size() > 1) return "hide stands alone";
    if (sign == "bolt" && (s.big || s.height || s.radius)) return "a bolt has no size: yes, hide or at EAST,NORTH";
    return "";
}

std::string checkFormation(std::string &name, const std::string &value)
{
    NoteSign s;
    bool hide;
    name = formationKey(name);
    return readFormation(name, value, s, hide);
}

bool factsShow(const Command &c)
{
    for (auto *s : settingsFor(c, "formation")) { NoteSign n; bool hide; if (readFormation(s->name, s->value, n, hide).empty() && !hide) return true; }
    return false;
}

int noteSigns(Command &c, const Result &r, const Scene &sc, std::vector<NoteSign> &out, std::vector<NoteSign> *hidden, bool notes)
{
    std::vector<Meaning> all;
    if (c.has("note-words")) {   // what a group calls things; of two phrases of one length the first counts, so these go before the built-in words
        const std::string path = c.get("note-words");
        std::string data, line;
        if (!slurp(path, data)) return c.fail("cannot read " + path, FAILURE);
        std::istringstream in(data);
        for (long n = 1; std::getline(in, line); n++) {
            line = line.substr(0, line.find('#'));
            const size_t eq = line.find('=');
            const std::vector<std::string> left = words(line.substr(0, eq)), right = eq == std::string::npos ? std::vector<std::string>() : words(line.substr(eq + 1));
            if (left.empty() && eq == std::string::npos) continue;
            const std::string wrong = checkWord(line.substr(0, eq), right.size() == 1 ? right[0] : "");
            if (!wrong.empty()) return c.fail(path + " line " + str(n) + ": " + wrong, USAGE_ERROR);
            all.push_back({left, right[0] == "nothing" ? "" : right[0]});
        }
    }
    const std::vector<const Setting *> own = settingsFor(c, "word");
    for (size_t i = own.size(); i--;) all.push_back({words(own[i]->name), own[i]->value == "nothing" ? "" : own[i]->value, own[i]});   // of the branch first
    for (auto &k : known) all.push_back({words(k[0]), k[1]});
    for (const char *b : giant) all.push_back({{b}, "big"});
    // What people said about single formations. Of two facts about the same one the last counts, that of the branch.
    std::map<std::string, long> ids;
    for (auto &kv : sc.at) ids[stationKey(text(stationName(r, kv.first)))] = kv.first;
    std::map<std::pair<long, std::string>, const Setting *> told;
    std::set<long> settled;
    for (auto *s : settingsFor(c, "formation")) {
        const size_t gap = s->name.rfind(' ');
        const auto it = ids.find(stationKey(s->name.substr(0, gap)));
        if (it != ids.end()) told[{it->second, s->name.substr(gap + 1)}] = s;
    }
    for (auto &t : told) if (strcasecmp(t.second->value.c_str(), "hide")) settled.insert(t.first.first);
    static const char *const small[] = {"ve", "ile", "veya", "bir", "da", "de", "var", "cok", "az", "icin", "icinde", "ici", "yaninda", "yani", "ustunde", "ustu", "altinda", "alti", "onunde", "onu", "arkasinda", "arkasi", "arasinda", "arasi",
        "sag", "sol", "sagda", "solda", "burada", "orada", "buradan", "tavanda", "yerde", "tabanda", "duvarda", "and", "with", "or", "the", "an", "is", "are", "of", "at", "in", "on", "to", "from", "by", "near", "next", "under", "over", "above", "below",
        "behind", "between", "here", "there", "left", "right", "some", "many", "few", "floor", "roof", "wall"};   // they say nothing about what is there
    std::vector<std::pair<std::string, std::string>> strange;   // word, stations
    std::string unread;
    long skipped = 0;
    if (notes) for (auto &n : r.notes) {
        if (!sc.at.count(n.station)) continue;
        const std::string note = text(n.text);
        const std::vector<std::string> w = words(note);
        std::set<std::string> other;
        bool big = false, none = false, any = false;
        for (auto &x : w) {
            for (const char *b : {"yok", "degil", "no", "without"}) none |= x == b;
        }
        const size_t first = out.size();
        for (size_t i = 0; i < w.size() && !none;) {
            const Meaning *best = nullptr;
            for (size_t k = 0; k < all.size(); k++) {
                const Meaning &m = all[k];
                if (i + m.phrase.size() > w.size() || (best && best->phrase.size() >= m.phrase.size())) continue;
                bool fits = true;
                for (size_t j = 0; j < m.phrase.size(); j++) fits &= same(w[i + j], m.phrase[j]);
                if (fits) best = &m;
            }
            if (!best) {
                bool say = w[i].size() > 1 && w[i].find_first_of("0123456789") == std::string::npos;
                for (const char *t : small) say &= w[i] != t;
                if (say) other.insert(w[i]);
                i++;
                continue;
            }
            i += best->phrase.size();
            if (best->from) usedSetting(c, *best->from);
            if (best->sign == "big") { big = true; continue; }
            // "tas ucu" is the far end of a stone that is noted somewhere else
            if (best->sign.empty()) continue;
            if (i < w.size() && (w[i] == "uc" || w[i] == "ucu")) { i++; continue; }
            bool twice = false;
            for (auto &o : out) twice |= o.station == n.station && o.sign == best->sign;
            if (!twice) out.push_back({n.station, best->sign, false});
            any = true;
        }
        for (size_t i = first; i < out.size(); i++) out[i].big = big && out[i].sign != "bolt";
        if (any) for (auto &o : other) {
            const std::string where = text(stationName(r, n.station));
            size_t k = 0;
            while (k < strange.size() && strange[k].first != o) k++;
            if (k == strange.size()) strange.push_back({o, where});
            else if (strange[k].second.size() < 24) strange[k].second += ", " + where;
            else if (strange[k].second.compare(strange[k].second.size() - 3, 3, "...")) strange[k].second += ", ...";
        }
        if (any || settled.count(n.station)) continue;
        if (skipped++ < 15) unread += (unread.empty() ? "" : "; ") + text(stationName(r, n.station)) + " \"" + note + "\"";
    }
    if (skipped) c.out.diags.push_back({"info", "", "Notes without a sign: " + unread + (skipped > 15 ? " and " + str(skipped - 15) + " more" : "") + ". Draw what they mean with --sketch, or explain words with --note-words or fact \"word WORDS\"", 0, 0});
    std::string list;
    for (size_t i = 0; i < strange.size() && i < 12; i++) list += (i ? "; " : "") + strange[i].first + " (" + strange[i].second + ")";
    if (strange.size() > 12) list += " and " + str((long)strange.size() - 12) + " more";
    if (!list.empty()) c.out.diags.push_back({"info", "", "Words not understood in notes with a sign: " + list + ". If one matters: fact \"word WORDS\" SIGN, big or nothing", 0, 0});
    std::string gone;
    for (auto &t : told) {
        NoteSign s;
        bool hide;
        if (!readFormation(t.second->name, t.second->value, s, hide).empty()) continue;
        usedSetting(c, *t.second);
        s.station = t.first.first;
        const auto it = std::find_if(out.begin(), out.end(), [&](const NoteSign &o) { return o.station == s.station && o.sign == s.sign; });
        if (it != out.end() && !s.height && !s.radius) s.big |= it->big;   // a dev in the note still counts
        if (hide) {
            gone += (gone.empty() ? "" : ", ") + text(stationName(r, s.station)) + "=" + s.sign + (notes && it == out.end() ? " (hidden by a fact, in no note)" : " (hidden by a fact)");
            if (it != out.end()) out.erase(it);
            if (hidden) hidden->push_back(s);
        }
        else if (it != out.end()) *it = s;
        else out.push_back(s);
    }
    std::string got;
    for (auto &s : out) {
        got += (got.empty() ? "" : ", ") + text(stationName(r, s.station)) + "=" + s.sign;
        if (s.fact) { const std::string &v = told[{s.station, s.sign}]->value; const std::string big = s.big && !strcasestr(v.c_str(), "big") && !s.height ? "big; " : ""; got += " (" + big + (!strcasecmp(v.c_str(), "yes") ? "fact)" : "fact: " + v + ")"); }
        else if (s.big) got += " (big)";
    }
    if (!gone.empty()) got += (got.empty() ? "" : ", ") + gone;
    c.out.summary.push_back({"formations_from_notes", quoted(got)});
    return OK;
}

static std::string ground(const std::string &sign) { return sign == "boulders" ? "blocks" : sign == "water" ? "lake" : sign; }

bool sketched(const std::vector<Item> &items, const std::string &sign, const Vec &p)
{
    for (auto &i : items) {
        const bool stone = i.kind == "boulder" && sign == "boulders", wet = (i.kind == "water" || i.kind == "stream") && sign == "water";
        const bool area = i.kind == "area" && i.name == ground(sign);
        if (i.kind == "floor" && i.name == ground(sign)) return true;
        if (!(i.kind == "symbol" && i.name == sign) && !stone && !wet && !area) continue;
        for (auto &q : i.p.size() > 1 && i.kind != "symbol" ? flattened(i.p, i.closed) : i.p) if (norm(q - p) < (wet ? 4 : 3)) return true;
        if ((stone || area || i.kind == "water") && insideLines(p, {flattened(i.p, true)})) return true;
    }
    return false;
}

// The metres on the page for metres east and north of a station.
static double across(const View &v, const NoteSign &s, const Result &r, double azimuth)
{
    if (!v.unrolled) return s.by.x * sin(azimuth * M_PI / 180) + s.by.y * cos(azimuth * M_PI / 180);
    std::map<long, Vec> plan;
    for (auto &t : r.stations) plan[t.id] = Vec(t.e, t.n);
    double most = 0, x = 0;   // along the shot that goes most nearly there
    for (auto &l : v.sc.legs) {
        if (l.from != s.station && l.to != s.station) continue;
        const long other = l.from == s.station ? l.to : l.from;
        const Vec d = plan[other] - plan[s.station];
        const double run = norm(d), part = run > 0.05 ? dot(d, s.by) / run : 0, way = (l.from == s.station ? l.b.x - l.a.x : l.a.x - l.b.x);
        if (fabs(part) > fabs(most) + 1e-9) { most = part; x = way < 0 ? -part : part; }
    }
    return x;
}

static double farFrom(const Item &i, size_t k, const Vec &p) { const Vec d = i.p[k] - p; return hypot(d.x, d.y); }

void addNoteSigns(Command &c, View &v, const std::vector<NoteSign> &signs, const Result &r, double azimuth)
{
    const size_t drawn = v.sk.items.size();
    std::set<std::pair<size_t, size_t>> taken;
    for (bool facts : {true, false}) for (auto &s : signs) {
        if (s.fact != facts) continue;
        const Vec here = v.sc.at.at(s.station);
        const Vec by = !s.placed ? Vec() : v.section ? Vec(across(v, s, r, azimuth), 0) : s.by;
        Vec p = v.flat(here) + by;
        if (v.section) for (auto &k : v.sc.cuts) if (k.station == s.station) {   // on the roof or on the floor
            const bool roof = s.sign == "stalactite" || s.sign == "straws" || s.sign == "curtain";
            if (roof ? k.has[2] : k.has[3] && s.sign != "bolt" && s.sign != "column") p = v.flat(roof ? k.up : k.down) + by + Vec(0, roof ? -0.4 : 0.4);
        }
        if (v.section && s.placed && v.hi.x > v.lo.x && (p.x < v.lo.x || p.x > v.hi.x)) {
            p.x = std::min(v.hi.x, std::max(v.lo.x, p.x));
            c.out.diags.push_back({"warning", "", "The place given for " + s.sign + " at station " + text(stationName(r, s.station)) + " lies beyond the end of the section; it is drawn at its end", 0, 0});
        }
        const bool big = s.height > 0 ? s.big || s.height >= 2 : s.big, more = s.fact && (s.placed || big || s.height || s.radius);
        if (more) {   // what the sketch shows gets the size, and the place if it is known
            size_t bi = 0, bk = 0;
            double best = 3;
            for (size_t i = 0; i < drawn; i++) if (v.sk.items[i].kind == "symbol" && v.sk.items[i].name == s.sign)
                for (size_t k = 0; k < v.sk.items[i].p.size(); k++) if (!taken.count({i, k}) && farFrom(v.sk.items[i], k, p) < best) { best = farFrom(v.sk.items[i], k, p); bi = i; bk = k; }
            if (best < 3) {
                Item one = v.sk.items[bi];
                taken.insert({bi, bk});
                one.p = {s.placed && !v.section ? p : one.p[bk]};
                one.of = {s.station};
                one.big = big;
                if (v.sk.items[bi].p.size() == 1) { v.sk.items[bi] = one; continue; }
                v.sk.items[bi].p[bk] = Vec(NAN, NAN);   // drawn as an item of its own
                v.sk.items.push_back(one);
                continue;
            }
            best = 1e9;
            for (size_t i = 0; i < drawn; i++) if (v.sk.items[i].kind == "boulder" && s.sign == "boulders" && !taken.count({i, 0}) && sketched({v.sk.items[i]}, s.sign, p)) {
                Vec m;
                for (auto &q : v.sk.items[i].p) m = m + q * (1.0 / v.sk.items[i].p.size());
                if (norm(m - p) < best) { best = norm(m - p); bi = i; }
            }
            if (best < 1e9) {   // an outline is moved and drawn larger or smaller
                Line &l = v.sk.items[bi].p;
                const Line o = flattened(l, true);
                Vec m;
                double area = 0;
                for (size_t n = 0; n < o.size(); n++) { const Vec a = o[n] - o[0], b = o[(n + 1) % o.size()] - o[0]; area += (a.x * b.y - b.x * a.y) / 2; m = m + o[n] * (1.0 / o.size()); }
                const double grow = s.radius > 0 && fabs(area) > 1e-4 ? s.radius / sqrt(fabs(area) / M_PI) : 1;
                const Vec to = s.placed && !v.section ? p : m;
                for (Vec &q : l) q = to + (q - m) * grow;
                for (Vec &q : l) { v.lo = Vec(std::min(v.lo.x, q.x), std::min(v.lo.y, q.y)); v.hi = Vec(std::max(v.hi.x, q.x), std::max(v.hi.y, q.y)); }
                taken.insert({bi, 0});
                continue;
            }
        }
        std::vector<Item> before;   // a stone of known size stands out of an area of blocks
        if (s.fact) for (size_t i = 0; i < drawn; i++) if (!more || (v.sk.items[i].kind != "area" && v.sk.items[i].kind != "floor" && v.sk.items[i].kind != "symbol")) before.push_back(v.sk.items[i]);
        if (sketched(s.fact ? before : v.sk.items, s.sign, p)) continue;
        if (s.placed && !v.section) {
            std::vector<Line> drawnWalls;
            for (auto &i : v.sk.items) if (i.kind == "wall") drawnWalls.push_back(flattened(i.p, i.closed));
            if (!v.walls.empty() && !insideLines(p, v.walls) && !insideLines(p, drawnWalls)) c.out.diags.push_back({"warning", "", "The place given for " + s.sign + " at station " + text(stationName(r, s.station)) + " is outside the passage; is it metres east,north?", 0, 0});
            v.lo = Vec(std::min(v.lo.x, p.x), std::min(v.lo.y, p.y)); v.hi = Vec(std::max(v.hi.x, p.x), std::max(v.hi.y, p.y));
        }
        Item i;
        i.line = 0;
        i.kind = "symbol";
        i.name = s.sign;
        i.loose = !s.placed || v.section;
        i.p = {p};
        i.of = {s.station};
        i.big = big;
        v.sk.items.push_back(i);
    }
    for (auto &i : v.sk.items) if (i.kind == "symbol") for (size_t k = i.p.size(); k--;) if (std::isnan(i.p[k].x)) { i.p.erase(i.p.begin() + k); if (k < i.of.size()) i.of.erase(i.of.begin() + k); }
}

void hiddenButSketched(Command &c, const Result &r, const Scene &sc, bool section, const std::vector<Item> &items, const std::vector<NoteSign> &hidden)
{
    for (auto &s : hidden) for (auto &i : items) {
        const Vec q = sc.at.at(s.station), p = section ? Vec(q.x, q.z) : Vec(q.x, q.y);
        if (!i.line || (i.kind != "symbol" && i.kind != "boulder" && i.kind != "water" && i.kind != "area" && i.kind != "floor") || !sketched({i}, s.sign, p)) continue;
        c.out.diags.push_back({"warning", c.get("sketch"), "A fact says there is no " + s.sign + " at station " + text(stationName(r, s.station)) + ", but this line draws one there; take it out", i.line, 0});
    }
}
