// A template file: how one of the two template sheets should look. KEY = VALUE lines, so that a person or an agent can change one thing.
#include <algorithm>
#include <ctype.h>
#include <stdlib.h>
#include "sheet.h"

std::string say(const std::vector<std::pair<std::string, std::string>> &rename, const std::string &t)
{
    for (auto &r : rename) {
        const size_t n = r.first.size();
        if (!t.compare(0, n, r.first) && (t.size() == n || t[n] == ':' || t[n] == ' ')) return r.second + t.substr(n);
    }
    return t;
}

static std::string trim(const std::string &s)
{
    const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

int readStyle(Command &c, const std::string &path, Style &style)
{
    std::string all;
    if (!slurp(path, all)) return c.fail("--format is speleokit, framed, plain or a template file; cannot read " + path, USAGE_ERROR);
    if (!all.compare(0, 3, "\xEF\xBB\xBF")) all.erase(0, 3);
    style.file = path;
    const size_t slash = path.rfind('/');
    const std::string dir = slash == std::string::npos ? "" : path.substr(0, slash + 1);
    long n = 0;
    for (size_t i = 0; i < all.size();) {
        const size_t e = std::min(all.size(), all.find('\n', i));
        std::string line = all.substr(i, e - i);
        i = e + 1;
        n++;
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        for (size_t h = 1; (h = line.find('#', h)) != std::string::npos; h++)   // a comment; #1a1a1a is a color
            if (isspace((unsigned char)line[h - 1]) && (h + 1 == line.size() || isspace((unsigned char)line[h + 1]))) { line.resize(h); break; }
        const size_t eq = line.find('=');
        const std::string where = path + " line " + str(n) + ": ";
        if (eq == std::string::npos) return c.fail(where + "expected KEY = VALUE", USAGE_ERROR);
        const std::string key = trim(line.substr(0, eq)), value = trim(line.substr(eq + 1));
        auto bad = [&](const std::string &m) { return c.fail(where + key + " " + m, USAGE_ERROR); };
        auto factor = [&](double &to) { char *end; to = strtod(value.c_str(), &end); return !*end && to >= 0.5 && to <= 2; };
        auto color = [&](std::string &to) { to = value; return value.size() == 7 && value[0] == '#' && value.find_first_not_of("0123456789abcdefABCDEF", 1) == std::string::npos; };
        auto words = [&] { std::vector<std::string> w; for (size_t a = 0; (a = value.find_first_not_of(" ,", a)) != std::string::npos;) { const size_t b = std::min(value.size(), value.find_first_of(" ,", a)); w.push_back(value.substr(a, b - a)); a = b; } return w; };
        if (key == "base") { if (value != "framed" && value != "plain") return bad("is framed or plain"); style.base = value; }
        else if (key == "column") { if (value != "left" && value != "right") return bad("is left or right"); style.left = value == "left"; }
        else if (key == "column-width") { if (!factor(style.column)) return bad("is a factor from 0.5 to 2"); }
        else if (key == "text-size") { if (!factor(style.text)) return bad("is a factor from 0.5 to 2"); }
        else if (key == "wall-width") { if (!factor(style.wall)) return bad("is a factor from 0.5 to 2"); }
        else if (key == "ink") { if (!color(style.ink)) return bad("is a color such as #203040"); }
        else if (key == "watermark-color") { if (!color(style.watermark)) return bad("is a color such as #f1f1f1"); }
        else if (key == "font") { if (value.find_first_of("\"<>&") != std::string::npos) return bad("is a list of font names, single quotes around those with spaces"); style.font = value; }
        else if (key == "hide") {
            for (auto &w : words()) {
                if (w != "logo" && w != "info" && w != "scale" && w != "north" && w != "legend" && w != "watermark" && w != "title") return bad("takes logo info scale north legend watermark title");
                style.hide.insert(w);
            }
        }
        else if (key == "order") {
            for (auto &w : words()) { if ((w != "logo" && w != "info" && w != "scale") || std::count(style.order.begin(), style.order.end(), w)) return bad("takes logo info scale, each once; the legend is always last"); style.order.push_back(w); }
        }
        else if (key == "note") style.notes.push_back(text(value));
        else if (!key.compare(0, 7, "rename ")) style.rename.push_back({text(trim(key.substr(7))), text(value)});
        else if (key == "page" || key == "scale" || key == "views" || key == "section" || key == "cuts" || key == "cut-content" || key == "legend" || key == "slope" || key == "overview") style.options[key] = value;
        else if (!antetKey(key).empty()) style.antet[antetKey(key)] = antetKey(key) == "logo" && !value.empty() && value[0] != '/' ? dir + value : text(value);
        else return bad("is not known; choose from base column column-width text-size wall-width ink watermark-color font hide order note \"rename WORDS\" page scale views section cuts cut-content legend slope overview, or a title block key:" + antetKeys());
    }
    if (style.base.empty()) return c.fail(path + ": say which sheet it changes: base = framed or base = plain", USAGE_ERROR);
    return OK;
}
