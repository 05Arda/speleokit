// Commands that change files: survey data, and the project tree as the Walls project window edits it.
// Every change is shown first and only made with --write; a timestamped copy of the old file is kept.
#include <algorithm>
#include <errno.h>
#include <regex>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "output.h"

bool makeReference(double lat, double lon, int elev, const std::string &datum, PRJREF &r, std::string &error);   // geo.cpp
std::string projectText(const Project &prj);                                                                    // project.cpp

static bool exists(const std::string &p) { struct stat st; return !stat(p.c_str(), &st); }

static bool readFile(const std::string &path, std::string &data)
{
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    char buf[65536];
    size_t n;
    data.clear();
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) data.append(buf, n);
    bool ok = !ferror(f);
    fclose(f);
    return ok;
}

static bool writeNew(const std::string &path, const std::string &data, mode_t mode)   // fails if the file exists
{
    FILE *f = fopen(path.c_str(), "wbx");
    if (!f) return false;
    bool ok = fwrite(data.data(), 1, data.size(), f) == data.size() && !fflush(f) && !fsync(fileno(f));
    fchmod(fileno(f), mode);
    if (fclose(f)) ok = false;
    if (!ok) unlink(path.c_str());
    return ok;
}

static std::vector<std::string> splitLines(const std::string &s)   // each with its line end
{
    std::vector<std::string> v;
    for (size_t i = 0; i < s.size();) {
        size_t j = s.find('\n', i);
        j = j == std::string::npos ? s.size() : j + 1;
        v.push_back(s.substr(i, j - i));
        i = j;
    }
    return v;
}
static std::string joined(const std::vector<std::string> &v) { std::string s; for (auto &l : v) s += l; return s; }
static std::string bare(std::string s) { while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back(); return s; }
static std::string lineEnd(const std::vector<std::string> &v)
{
    return !v.empty() && v[0].size() && v[0].back() == '\n' && (v[0].size() < 2 || v[0][v[0].size() - 2] != '\r') ? "\n" : "\r\n";
}

static bool isUtf8(const std::string &s)   // has non-ASCII text, all of it UTF-8
{
    for (unsigned char c : s) if (c >= 0x80) return text(s) == s;
    return false;
}
// Command line text in the encoding of the file.
static bool encode(const std::string &arg, bool utf, std::string &out)
{
    bool ok = true;
    out = utf ? arg : ansi(arg, ok);
    return ok;
}

struct Edit { std::string path, before, after; };   // before is empty for a new file

static void diffRows(const Edit &e, Table &t)
{
    auto a = splitLines(e.before), b = splitLines(e.after);
    size_t head = 0, ta = a.size(), tb = b.size();
    while (head < ta && head < tb && a[head] == b[head]) head++;
    while (ta > head && tb > head && a[ta - 1] == b[tb - 1]) { ta--; tb--; }
    size_t n = ta - head, m = tb - head;
    auto row = [&](const char *op, size_t line, const std::string &s) { t.rows.push_back({e.path, op, str((long)line + 1), bare(s)}); };
    if (n * m > 4000000) {   // too different for a minimal diff
        for (size_t i = head; i < ta; i++) row("-", i, a[i]);
        for (size_t i = head; i < tb; i++) row("+", i, b[i]);
        return;
    }
    std::vector<std::vector<int>> l(n + 1, std::vector<int>(m + 1));
    for (size_t i = n; i--;)
        for (size_t j = m; j--;) l[i][j] = a[head + i] == b[head + j] ? l[i + 1][j + 1] + 1 : std::max(l[i + 1][j], l[i][j + 1]);
    for (size_t i = 0, j = 0; i < n || j < m;) {
        if (i < n && j < m && a[head + i] == b[head + j]) { i++; j++; }
        else if (j == m || (i < n && l[i + 1][j] >= l[i][j + 1])) { row("-", head + i, a[head + i]); i++; }
        else { row("+", head + j, b[head + j]); j++; }
    }
}

// Compiles prj with the new text of the edited files standing in for what is on disk.
static Result trial(const Project &prj, const std::vector<Edit> &edits, bool changed)
{
    Project p;
    Result r;
    std::string error, dir = getenv("TMPDIR") && *getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp";
    dir += "/speleokit-edit.XXXXXX";
    std::vector<char> buf(dir.begin(), dir.end());
    buf.push_back(0);
    if (!mkdtemp(buf.data())) { r.diags.push_back({"error", "", "cannot create a temporary directory", 0, 0}); return r; }
    dir = buf.data();
    std::vector<std::string> temp;
    std::string wpj = prj.file;
    if (changed) for (auto &e : edits) {
        temp.push_back(dir + "/" + std::to_string(temp.size()));
        writeNew(temp.back(), e.after, 0600);
        if (e.path == prj.file) wpj = temp.back();
        else p.replaced[e.path] = temp.back();
    }
    if (!loadProject(wpj, p, error)) r.diags.push_back({"error", prj.file, error, 0, 0});
    else {
        p.file = prj.file;
        p.dir = prj.dir;
        bool any = false;   // a project without survey data has nothing to compile
        std::function<void(const Node &)> look = [&](const Node &n) {
            if (n.leaf && !n.isOther() && !n.name.empty()) any = true;
            for (auto &k : n.kids) if (!k->floating) look(*k);
        };
        look(*p.root);
        if (any) r = compileBranch(p, *p.root, CompileOptions());
        else r.ok = true;
    }
    for (auto &d : r.diags)
        for (auto &kv : p.replaced) if (d.file == kv.second) d.file = kv.first;
    for (auto &t : temp) unlink(t.c_str());
    rmdir(dir.c_str());
    return r;
}

static size_t errorCount(const Result &r) { size_t n = 0; for (auto &d : r.diags) n += d.severity == "error"; return n; }

static int apply(Command &c, std::vector<Edit> edits)
{
    edits.erase(std::remove_if(edits.begin(), edits.end(), [](const Edit &e) { return e.before == e.after && exists(e.path); }), edits.end());
    Table t{"changes", {"file", "op", "#line", "text"}, {}};
    for (auto &e : edits) diffRows(e, t);
    c.out.summary.push_back({"changed_files", str((long)edits.size())});
    bool bad = false;
    if (!edits.empty() && !c.has("no-check")) {
        Result was = trial(c.prj, edits, false), now = trial(c.prj, edits, true);
        bad = errorCount(now) > errorCount(was) || (was.ok && !now.ok);
        c.out.summary.push_back({"errors_before", str((long)errorCount(was))});
        c.out.summary.push_back({"errors_after", str((long)errorCount(now))});
        auto pair = [&](const char *k, const std::string &a, const std::string &b) {
            c.out.summary.push_back({std::string(k) + "_before", was.ok ? a : "null"});
            c.out.summary.push_back({std::string(k) + "_after", now.ok ? b : "null"});
        };
        pair("vectors", str(was.vectors), str(now.vectors));
        pair("length_m", num(was.length), num(now.length));
        pair("stations", str((long)was.stations.size()), str((long)now.stations.size()));
        c.out.diags.insert(c.out.diags.end(), now.diags.begin(), now.diags.end());
    }
    c.out.tables.push_back(std::move(t));
    if (!c.has("write") || edits.empty()) {
        c.out.summary.push_back({"written", "false"});
        if (!edits.empty()) c.out.diags.push_back({"info", "", "Nothing was changed. Add --write to make this change.", 0, 0});
        return bad ? SURVEY_ERRORS : OK;
    }
    if (bad) {
        c.out.summary.push_back({"written", "false"});
        c.out.diags.push_back({"error", "", "Not written: the change adds survey errors. Fix it, or add --no-check to write it anyway.", 0, 0});
        return SURVEY_ERRORS;
    }
    char stamp[32];
    time_t now = time(nullptr);
    strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", localtime(&now));
    Table backups{"backups", {"file", "backup"}, {}};
    for (auto &e : edits) {
        char real[4096];
        std::string path = realpath(e.path.c_str(), real) ? real : e.path, disk, bak;
        struct stat st;
        if (stat(path.c_str(), &st)) {
            if (!writeNew(path, e.after, 0644)) return c.fail("cannot create " + path + ": " + strerror(errno), FAILURE);
            continue;
        }
        if (!readFile(path, disk) || disk != e.before) return c.fail(path + " was changed by another program; nothing more was written", FAILURE);
        for (int i = 0; i < 100; i++) {
            bak = path + "." + stamp + (i ? "-" + std::to_string(i) : "") + ".bak";
            if (!exists(bak)) break;
        }
        if (!writeNew(bak, disk, st.st_mode & 07777)) return c.fail("cannot create the backup " + bak + ": " + strerror(errno), FAILURE);
        std::string tmp = path + ".speleokit-tmp";
        if (!writeNew(tmp, e.after, st.st_mode & 07777) || rename(tmp.c_str(), path.c_str())) {
            int err = errno;
            unlink(tmp.c_str());
            return c.fail("cannot write " + path + ": " + strerror(err), FAILURE);
        }
        backups.rows.push_back({path, bak});
    }
    c.out.summary.push_back({"written", "true"});
    if (!backups.rows.empty()) c.out.tables.push_back(std::move(backups));
    return OK;
}

// ---- survey files ----

static void textNodes(const Project &prj, const Node &n, std::vector<const Node *> &v)
{
    if (n.leaf && !n.name.empty() && !n.isOther()) {
        std::string p = prj.surveyPath(n);
        bool dup = p.empty();
        for (auto *o : v) dup |= prj.surveyPath(*o) == p;
        if (!dup) v.push_back(&n);
    }
    for (auto &k : n.kids) textNodes(prj, *k, v);
}

static int resolve(Command &c, const std::string &key, Node *&out);

static int openSurvey(Command &c, const std::string &key, std::string &path, std::string &data)
{
    Node *n = nullptr;
    int code = resolve(c, key, n);
    if (code) return code;
    if (!n->leaf) return c.fail(key + " is a book, not a file", USAGE_ERROR);
    path = c.prj.surveyPath(*n);
    if (path.empty()) return c.fail("the file of " + key + " does not exist: " + c.prj.wantedPath(*n), NOT_FOUND);
    if (!readFile(path, data)) return c.fail("cannot read " + path, FAILURE);
    if (data.find('\0') != std::string::npos) return c.fail(path + " is not a text file", USAGE_ERROR);
    return OK;
}

static bool lineRange(const std::string &s, size_t count, size_t &a, size_t &b)   // 1-based, "5", "5-9", "5-end", "end"
{
    size_t dash = s.find('-', 1);
    auto one = [&](const std::string &p, size_t &v) {
        if (p == "end") { v = count; return true; }
        char *e;
        v = strtoul(p.c_str(), &e, 10);
        return !p.empty() && isdigit((unsigned char)p[0]) && !*e;
    };
    if (!one(s.substr(0, dash), a)) return false;
    b = a;
    if (dash != std::string::npos && !one(s.substr(dash + 1), b)) return false;
    return a >= 1 && b >= a && b <= count;
}

static int newLines(Command &c, size_t from, bool utf, const std::string &eol, std::vector<std::string> &out)
{
    for (size_t i = from; i < c.args.size(); i++) {
        std::string s = c.args[i];
        if (s == "-") {   // standard input
            s.clear();
            char buf[4096];
            size_t n;
            while ((n = fread(buf, 1, sizeof(buf), stdin)) > 0) s.append(buf, n);
        }
        std::vector<std::string> parts = splitLines(s);
        if (parts.empty()) parts.push_back("");
        for (auto &p : parts) {
            std::string t;
            if (!encode(bare(p), utf, t)) return c.fail("the text has characters that the code page of the file cannot hold (see --encoding)", USAGE_ERROR);
            out.push_back(t + eol);
        }
    }
    return OK;
}

static std::string lower(std::string s) { for (char &ch : s) ch = (char)tolower((unsigned char)ch); return s; }
static bool nameChar(char ch) { return !strchr(" \t,;()<>*=:/\"\r\n", ch); }

int cmdEdit(Command &c)
{
    int code = c.loadProjectArg();
    if (code) return code;

    if (c.name == "search" || c.name == "replace") {
        bool replacing = c.name == "replace";
        size_t fileArg = replacing ? 3 : 2;
        std::vector<const Node *> nodes;
        if (c.args.size() > fileArg) {
            Node *n = nullptr;
            if ((code = resolve(c, c.arg(fileArg), n))) return code;
            textNodes(c.prj, *n, nodes);
        }
        else textNodes(c.prj, *c.branch, nodes);
        const std::string pattern = c.arg(1), with = c.arg(2);
        if (pattern.empty()) return c.fail("the pattern is empty", USAGE_ERROR);
        std::regex re;
        if (c.has("regex")) {
            try { re = std::regex(pattern, c.has("match-case") ? std::regex::ECMAScript : std::regex::ECMAScript | std::regex::icase); }
            catch (const std::regex_error &e) { return c.fail(std::string("invalid regular expression: ") + e.what(), USAGE_ERROR); }
        }
        auto find = [&](const std::string &s, size_t from, size_t &len, std::string &subst) {
            const std::string hay = c.has("regex") || c.has("match-case") ? s : lower(s), needle = c.has("match-case") ? pattern : lower(pattern);
            while (from <= s.size()) {
                size_t i;
                if (c.has("regex")) {
                    std::smatch m;
                    if (!std::regex_search(s.begin() + from, s.end(), m, re, from ? std::regex_constants::match_prev_avail : std::regex_constants::match_default) || !m.length()) return std::string::npos;
                    i = from + m.position();
                    len = m.length();
                    subst = m.format(with);
                }
                else {
                    i = hay.find(needle, from);
                    if (i == std::string::npos) return i;
                    len = needle.size();
                    subst = with;
                }
                if (!c.has("word") || ((!i || !nameChar(s[i - 1])) && (i + len >= s.size() || !nameChar(s[i + len])))) return i;
                from = i + 1;
            }
            return std::string::npos;
        };
        Table t{"matches", {"survey", "#line", "text", "file"}, {}};
        std::vector<Edit> edits;
        long count = 0;
        for (const Node *n : nodes) {
            Edit e;
            e.path = c.prj.surveyPath(*n);
            if (!readFile(e.path, e.before)) return c.fail("cannot read " + e.path, FAILURE);
            bool utf = isUtf8(e.before);
            auto lines = splitLines(e.before);
            for (size_t i = 0; i < lines.size(); i++) {
                std::string raw = bare(lines[i]), end = lines[i].substr(raw.size()), s = utf ? raw : text(raw), out, subst;
                size_t pos = 0, at, len;
                while ((at = find(s, pos, len, subst)) != std::string::npos) {
                    out += s.substr(pos, at - pos) + subst;
                    pos = at + len;
                    count++;
                    if (!replacing) break;
                }
                if (!pos && out.empty()) continue;
                if (!replacing) { t.rows.push_back({n->baseName(), str((long)i + 1), raw, e.path}); continue; }
                std::string coded;
                if (!encode(out + s.substr(pos), utf, coded)) return c.fail("the replacement has characters that the code page of " + e.path + " cannot hold", USAGE_ERROR);
                lines[i] = coded + end;
            }
            e.after = joined(lines);
            edits.push_back(e);
        }
        c.out.summary.push_back({replacing ? "replacements" : "matching_lines", str(count)});
        if (!replacing) { c.out.tables.push_back(std::move(t)); return OK; }
        return apply(c, edits);
    }

    std::string path, data;
    if ((code = openSurvey(c, c.arg(1), path, data))) return code;
    auto lines = splitLines(data);
    bool utf = isUtf8(data);
    size_t a = 1, b = lines.size();
    if (c.name == "show") {
        if (c.has("lines") && !lineRange(c.get("lines"), lines.size(), a, b)) return c.fail("the file has lines 1 to " + str((long)lines.size()), USAGE_ERROR);
        Table t{"lines", {"#line", "text"}, {}};
        for (size_t i = a; i <= b; i++) t.rows.push_back({str((long)i), bare(lines[i - 1])});
        c.out.summary.push_back({"file", quoted(path)});
        c.out.summary.push_back({"line_count", str((long)lines.size())});
        c.out.tables.push_back(std::move(t));
        return OK;
    }
    const std::string where = c.arg(2), eol = lineEnd(lines);
    std::vector<std::string> fresh;
    bool insert = c.name == "insert-lines";
    if (insert && where == "end") a = lines.size() + 1;
    else if (insert && where == "1") a = 1;
    else if (!lineRange(where, lines.size(), a, b) || (insert && where.find('-') != std::string::npos))
        return c.fail(insert ? "give the line to insert before, 1 to " + str((long)lines.size()) + ", or end"
                             : "give a line or range within 1 to " + str((long)lines.size()), USAGE_ERROR);
    if (c.has("expect") && (insert || true)) {
        std::string block;
        for (size_t i = a; i <= (insert ? std::min(a, lines.size()) : b); i++) block += text(lines[i - 1]);
        if (block.find(c.get("expect")) == std::string::npos) return c.fail("line " + where + " does not contain \"" + c.get("expect") + "\"; nothing was changed", FAILURE);
    }
    if (c.name != "delete-lines" && (code = newLines(c, 3, utf, eol, fresh))) return code;
    if (insert) {
        if (a > lines.size() && !lines.empty() && lines.back().back() != '\n') lines.back() += eol;
        lines.insert(lines.begin() + (a - 1), fresh.begin(), fresh.end());
    }
    else {
        bool unfinished = b == lines.size() && lines.back().back() != '\n';
        lines.erase(lines.begin() + (a - 1), lines.begin() + b);
        if (unfinished && !fresh.empty()) fresh.back() = bare(fresh.back());
        lines.insert(lines.begin() + (a - 1), fresh.begin(), fresh.end());
    }
    return apply(c, {{path, data, joined(lines)}});
}

// ---- project tree ----

static void matching(Node &n, const std::string &key, bool byTitle, std::vector<Node *> &v)
{
    if (!strcasecmp(byTitle ? n.title.c_str() : n.name.c_str(), key.c_str()) || (!byTitle && n.leaf && !n.isOther() && !strcasecmp(n.baseName().c_str(), key.c_str()))) v.push_back(&n);
    for (auto &k : n.kids) matching(*k, key, byTitle, v);
}

// By file name, else by title; BOOK/ITEM where a name alone is ambiguous.
static int resolve(Command &c, const std::string &arg, Node *&out)
{
    bool ok;
    std::string key = ansi(arg, ok);
    std::vector<Node *> v;
    if (!key.empty()) for (bool byTitle : {false, true}) if (v.empty()) matching(*c.prj.root, key, byTitle, v);
    size_t slash = key.rfind('/');
    if (v.empty() && slash != std::string::npos) {
        Node *parent = nullptr;
        int code = resolve(c, text(key.substr(0, slash)), parent);
        if (code) return code;
        for (bool byTitle : {false, true}) if (v.empty()) for (auto &k : parent->kids) {
            std::vector<Node *> w;
            matching(*k, key.substr(slash + 1), byTitle, w);
            if (!w.empty() && w[0] == k.get()) v.push_back(w[0]);
        }
    }
    if (v.empty()) return c.fail("nothing named " + arg + " in the project (see: tree)", NOT_FOUND);
    if (v.size() > 1) {
        std::string list;
        for (Node *n : v) list += "\n  " + (n->parent ? n->parent->name.empty() ? n->parent->title : n->parent->name : std::string()) + "/" + n->name + "  (" + n->title + ")";
        return c.fail(arg + " is ambiguous; use BOOK/ITEM:" + text(list), USAGE_ERROR);
    }
    out = v[0];
    return OK;
}

enum {   // prjhier.h
    F_SEGMENT = 1, F_FEET = 2, F_NOREF = 1 << 3, F_REF = 1 << 4, F_DATES_OFF = 1 << 5, F_DATES = 1 << 6, F_GRID_OFF = 1 << 7, F_GRID = 1 << 8,
    F_VTVERT_OFF = 1 << 9, F_VTVERT = 1 << 10, F_VTLEN_OFF = 1 << 11, F_VTLEN = 1 << 12, F_OTHER = 1 << 13, F_LAUNCHEDIT = 1 << 14,
    F_LAUNCHOPEN = 1 << 15, F_VIEWSHIFT = 16, F_VIEWMASK = 7 << 16, F_SVG = 1 << 19
};

static int setProperty(Command &c, Node &n, const std::string &key, const std::string &utf)
{
    bool ok;
    std::string v = ansi(utf, ok);
    if (!ok) return c.fail("the code page of the project cannot hold \"" + utf + "\" (see --encoding)", USAGE_ERROR);
    if (v.size() > 230 || v.find_first_of("\r\n\t") != std::string::npos) return c.fail(key + " must be one line of at most 230 characters", USAGE_ERROR);
    auto toggle = [&](unsigned off, unsigned on) {
        if (v != "on" && v != "off" && v != "inherit") return c.fail(key + " is on, off or inherit", USAGE_ERROR);
        n.flags = (n.flags & ~(off | on)) | (v == "on" ? on : v == "off" ? off : 0);
        return (int)OK;
    };
    auto flag = [&](unsigned bit, const char *yes, const char *no) {
        if (v != yes && v != no) return c.fail(key + " is " + yes + " or " + no, USAGE_ERROR);
        n.flags = v == yes ? n.flags | bit : n.flags & ~bit;
        return (int)OK;
    };
    if (key == "title") { if (v.empty()) return c.fail("the title cannot be empty", USAGE_ERROR); n.title = v; return OK; }
    if (key == "path") { for (char &ch : v) if (ch == '/') ch = '\\'; n.path = v; return OK; }
    if (key == "options") { n.options = v; return OK; }
    if (key == "name") {
        size_t dot = v.find('.');
        std::string base = v.substr(0, dot);
        if (v.find_first_of("/\\:*?\"<>|") != std::string::npos) return c.fail("name is a file name without a directory; use path for that", USAGE_ERROR);
        if (!n.isOther() && (base.empty() ? n.leaf : base.size() > 8 || (!n.leaf && dot != std::string::npos)))
            return c.fail(std::string("the name of a ") + (n.leaf ? "survey" : "book") + " has 1 to 8 characters" + (n.leaf ? ", plus an extension if it is not .SRV" : ""), USAGE_ERROR);
        std::vector<Node *> same;
        if (!n.isOther() && !base.empty()) matching(*c.prj.root, base, false, same);
        for (Node *o : same) if (o != &n && !o->isOther()) return c.fail("the project already has an item named " + o->name + "; work files would collide", USAGE_ERROR);
        n.name = v;
        return OK;
    }
    if (key == "state") {
        if (v != "attached" && v != "detached") return c.fail("state is attached or detached", USAGE_ERROR);
        if (!n.parent) return c.fail("the project root is always attached", USAGE_ERROR);
        n.floating = v == "detached";
        return OK;
    }
    if (key == "units") return flag(F_FEET, "feet", "meters");
    if (key == "segment") return flag(F_SEGMENT, "on", "off");
    if (key == "svg") return flag(F_SVG, "on", "off");
    if (key == "dates") return toggle(F_DATES_OFF, F_DATES);
    if (key == "grid") return toggle(F_GRID_OFF, F_GRID);
    if (key == "fix-vertical-shots") return toggle(F_VTVERT_OFF, F_VTVERT);
    if (key == "fix-vertical-lengths") return toggle(F_VTLEN_OFF, F_VTLEN);
    if (key == "view") {
        static const char *const views[] = {"north-or-east", "north-or-west", "north", "east", "west"};
        unsigned bits = 0;
        bool known = v == "inherit" && n.parent;
        for (unsigned i = 0; i < 5; i++) if (v == views[i]) { known = true; bits = n.parent ? i + 1 : i; }
        if (!known) return c.fail("view is north-or-east, north-or-west, north, east, west or (below the root) inherit", USAGE_ERROR);
        n.flags = (n.flags & ~F_VIEWMASK) | (bits << F_VIEWSHIFT);
        return OK;
    }
    if (key == "reference") {
        n.flags &= ~(F_REF | F_NOREF);
        n.ref.reset();
        if (v == "inherit" && n.parent) return OK;
        if (v == "none") { n.flags |= F_NOREF; return OK; }
        double lat, lon;
        int elev = 0, used = 0;
        std::string error;
        int got = sscanf(v.c_str(), "%lf,%lf%n,%d%n", &lat, &lon, &used, &elev, &used);
        if (got < 2 || used != (int)v.size() || fabs(lat) > 90 || fabs(lon) > 180)
            return c.fail("reference is LAT,LON[,ELEVATION] in decimal degrees and metres, none or inherit", USAGE_ERROR);
        n.ref.reset(new PRJREF);
        if (!makeReference(lat, lon, elev, c.get("datum"), *n.ref, error)) return c.fail(error, USAGE_ERROR);
        n.flags |= F_REF;
        return OK;
    }
    return c.fail("unknown property " + key + "; choose from: title name path options state units segment reference grid dates "
                  "fix-vertical-shots fix-vertical-lengths view svg", USAGE_ERROR);
}

static int destination(Command &c, Node *&book, size_t &at, const Node *moving)
{
    book = c.prj.root.get();
    int code;
    if (c.has("to") && (code = resolve(c, c.get("to"), book))) return code;
    if (book->leaf) return c.fail(c.get("to") + " is not a book", USAGE_ERROR);
    at = book->kids.size();
    if (c.has("after")) {
        Node *prev = nullptr;
        if ((code = resolve(c, c.get("after"), prev))) return code;
        if (!prev->parent) return c.fail("--after needs an item inside a book", USAGE_ERROR);
        if (c.has("to") && prev->parent != book) return c.fail(c.get("after") + " is not in " + c.get("to"), USAGE_ERROR);
        book = prev->parent;
        for (size_t i = 0; i < book->kids.size(); i++) if (book->kids[i].get() == prev) at = i + 1;
    }
    for (const Node *p = book; p; p = p->parent) if (p == moving) return c.fail("a book cannot be moved into itself", USAGE_ERROR);
    return OK;
}

int cmdProject(Command &c)
{
    if (c.name == "new") {
        std::string path = c.arg(0), name;
        size_t slash = path.rfind('/');
        name = slash == std::string::npos ? path : path.substr(slash + 1);
        if (name.size() < 5 || strcasecmp(name.c_str() + name.size() - 4, ".wpj")) return c.fail("the project name must end in .wpj", USAGE_ERROR);
        if (exists(path)) return c.fail(path + " already exists", FAILURE);
        c.prj.file = path;
        c.prj.root.reset(new Node);
        c.prj.root->open = true;
        c.prj.root->floating = true;   // as Walls saves it
        c.prj.root->flags = 0;
        int code = setProperty(c, *c.prj.root, "title", c.arg(1));
        if (!code) code = setProperty(c, *c.prj.root, "name", c.get("file", "PROJECT"));
        if (code) return code;
        if (!writeNew(path, projectText(c.prj), 0644)) return c.fail("cannot create " + path + ": " + strerror(errno), FAILURE);
        c.out.summary.push_back({"file", quoted(path)});
        return OK;
    }

    int code = c.loadProjectArg();
    if (code) return code;
    std::vector<Edit> edits(1);
    edits[0].path = c.prj.file;
    if (!readFile(c.prj.file, edits[0].before)) return c.fail("cannot read " + c.prj.file, FAILURE);

    if (c.name == "add") {
        const std::string type = c.arg(1), title = c.arg(3);
        if (type != "book" && type != "survey" && type != "file") return c.fail("add one of book, survey, file", USAGE_ERROR);
        Node *book;
        size_t at;
        if ((code = destination(c, book, at, nullptr))) return code;
        std::unique_ptr<Node> n(new Node);
        n->leaf = type != "book";
        n->parent = book;
        n->flags = F_SEGMENT | (type == "file" ? F_OTHER | F_LAUNCHOPEN : 0);
        if (type == "file") n->flags &= ~F_SEGMENT;
        if ((code = setProperty(c, *n, "name", c.arg(2))) || (code = setProperty(c, *n, "title", title.empty() ? c.arg(2) : title))) return code;
        if (c.has("path") && (code = setProperty(c, *n, "path", c.get("path")))) return code;
        if (c.has("options") && (code = setProperty(c, *n, "options", c.get("options")))) return code;
        if (n->leaf && c.prj.surveyPath(*n).empty()) {
            std::string want = c.prj.wantedPath(*n);
            if (type == "file" || !c.has("create")) return c.fail(want + " does not exist" + (type == "file" ? "" : "; add --create to start it"), NOT_FOUND);
            size_t slash = want.rfind('/');
            if (!exists(want.substr(0, slash + 1))) return c.fail("no such directory: " + want.substr(0, slash + 1), USAGE_ERROR);
            edits.push_back({want, "", ";" + n->title + "\r\n"});
            c.opts["no-check"] = "";   // an empty survey changes nothing
        }
        book->kids.insert(book->kids.begin() + at, std::move(n));
    }
    else {
        Node *n = nullptr;
        if ((code = resolve(c, c.arg(1), n))) return code;
        if (c.name == "set") {
            for (size_t i = 2; i < c.args.size(); i++) {
                size_t eq = c.args[i].find('=');
                if (eq == std::string::npos) return c.fail("set takes PROPERTY=VALUE, not " + c.args[i], USAGE_ERROR);
                if ((code = setProperty(c, *n, c.args[i].substr(0, eq), c.args[i].substr(eq + 1)))) return code;
            }
        }
        else {   // move, remove
            if (!n->parent) return c.fail("the project root cannot be moved or removed", USAGE_ERROR);
            Node *book = nullptr;
            size_t at = 0;
            if (c.name == "move") {
                if (!c.has("to") && !c.has("after")) return c.fail("move needs --to or --after", USAGE_ERROR);
                if ((code = destination(c, book, at, n))) return code;
            }
            auto &kids = n->parent->kids;
            size_t from = 0;
            while (kids[from].get() != n) from++;
            std::unique_ptr<Node> held = std::move(kids[from]);
            kids.erase(kids.begin() + from);
            if (book) {
                if (book == n->parent && from < at) at--;
                held->parent = book;
                book->kids.insert(book->kids.begin() + at, std::move(held));
            }
        }
    }
    edits[0].after = projectText(c.prj);
    if (c.branch != c.prj.root.get()) c.branch = c.prj.root.get();
    std::reverse(edits.begin(), edits.end());   // a new survey file first, then the project that names it
    return apply(c, edits);
}

// ---- a table copied from a survey notebook ----

struct Reading { bool given = false, infinite = false, doubtful = false, bad = false; double v = 0; std::string text; };
struct Row { long line; std::string from, to, note; Reading r[7]; bool wall, doubtfulName = false; };   // r: distance clino compass left right up down

static std::string trim(const std::string &s)
{
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
static void swapAll(std::string &s, const std::string &a, const std::string &b) { for (size_t i = 0; (i = s.find(a, i)) != std::string::npos; i += b.size()) s.replace(i, a.size(), b); }

static std::vector<std::string> cells(const std::string &line, char sep)
{
    std::vector<std::string> v(1);
    bool quote = false;
    for (size_t i = 0; i < line.size(); i++) {
        if (line[i] == '"') { if (quote && i + 1 < line.size() && line[i + 1] == '"') v.back() += line[++i]; else quote = !quote; }
        else if (line[i] == sep && !quote) v.push_back("");
        else v.back() += line[i];
    }
    for (auto &s : v) s = trim(s);
    return v;
}

static Reading reading(std::string s, bool commaDecimal)
{
    Reading r;
    r.text = s;
    swapAll(s, "\xE2\x88\x92", "-");   // minus sign
    swapAll(s, "\xE2\x80\x93", "-");
    swapAll(s, "\xC2\xB0", "");        // degree sign
    while (!s.empty() && s.back() == '?') { r.doubtful = true; s.pop_back(); }
    s = lower(trim(s));
    if (s.empty() || s == "-" || s == "--" || s == "x") return r;
    if (s == "inf" || s == "\xE2\x88\x9E" || s == "sonsuz") { r.infinite = true; return r; }
    if (commaDecimal) swapAll(s, ",", ".");
    char *e;
    r.v = strtod(s.c_str(), &e);
    r.given = true;
    r.bad = *e || !isfinite(r.v) || s.find_first_of("xn") != std::string::npos;
    return r;
}

// Columns: 0 from, 1 to, 2-8 readings, 9 note, -1 other.
static int column(std::string h, std::string &unit)
{
    h = lower(h);
    for (auto &p : std::vector<std::pair<const char *, const char *>>{{"\xC4\xB0", "i"}, {"\xC4\xB1", "i"}, {"i\xCC\x87", "i"}, {"\xC4\x9F", "g"}, {"\xC5\x9F", "s"}}) swapAll(h, p.first, p.second);
    size_t cut = h.find_first_of("_ ([.");
    std::string tail = cut == std::string::npos ? "" : h.substr(cut), w = h.substr(0, cut);
    static const char *const names[10][8] = {{"from", "f", "istasyondan", "nereden"}, {"to", "t", "istasyona", "nereye"}, {"dist", "distance", "tape", "uzak", "uzaklik", "mesafe", "metre", "length"},
        {"clino", "klino", "kli", "inc", "inclination", "egim", "v"}, {"compass", "pusula", "pus", "azimuth", "az", "azimut"}, {"l", "left", "sol"}, {"r", "right", "sag"},
        {"u", "up", "yukari", "tavan"}, {"d", "down", "asagi", "taban"}, {"note", "notes", "not", "notlar", "comment"}};
    for (int i = 0; i < 10; i++) for (const char *n : names[i]) if (n && w == n) {
        if (i == 2 || (i >= 5 && i <= 8)) {
            if (tail.find("cm") != std::string::npos) unit = "cm";
            else if (tail.find('m') != std::string::npos) unit = "m";
        }
        return i;
    }
    return -1;
}

int cmdEnter(Command &c)
{
    int code = c.loadProjectArg();
    if (code) return code;
    const std::string survey = c.arg(1), file = c.arg(2);
    const bool atTo = c.get("lrud-at", "to") == "to";
    if (c.get("lrud-at", "to") != "to" && c.get("lrud-at") != "from") return c.fail("--lrud-at is to or from: the station whose passage each line describes", USAGE_ERROR);
    const std::string axis = c.get("lrud-axis", "bisector");
    const bool bisector = axis == "bisector";
    if (!bisector && axis != "shot") return c.fail("--lrud-axis is bisector, or shot: left and right square to the shot", USAGE_ERROR);
    int y, mo, d, used = 0;
    const std::string date = c.get("date");
    if (c.has("date") && (sscanf(date.c_str(), "%4d-%2d-%2d%n", &y, &mo, &d, &used) != 3 || used != 10 || date.size() != 10 || mo < 1 || mo > 12 || d < 1 || d > 31))
        return c.fail("--date is YYYY-MM-DD", USAGE_ERROR);

    std::string data;
    if (file == "-") { char buf[4096]; size_t n; while ((n = fread(buf, 1, sizeof(buf), stdin)) > 0) data.append(buf, n); }
    else if (!readFile(file, data)) return c.fail("cannot read " + file, FAILURE);
    if (!data.compare(0, 3, "\xEF\xBB\xBF")) data.erase(0, 3);
    data = text(data);

    auto error = [&](long line, const std::string &m) { c.out.diags.push_back({"error", file, m, line, 0}); };
    auto warn = [&](long line, const std::string &m) { c.out.diags.push_back({"warning", file, m, line, 0}); };

    std::vector<Row> rows;
    std::vector<int> cols;
    std::string unit = c.get("units"), headUnit;
    if (c.has("units") && unit != "cm" && unit != "m") return c.fail("--units is m or cm: the unit of the distances and LRUDs in the table", USAGE_ERROR);
    char sep = ',';
    long line = 0;
    static const char *const names[] = {"distance", "clino", "compass", "left", "right", "up", "down"};
    for (auto &raw : splitLines(data)) {
        line++;
        std::string l = bare(raw);
        if (trim(l).empty() || trim(l)[0] == '#' || trim(l)[0] == ';') continue;
        if (cols.empty()) {
            sep = l.find('\t') != std::string::npos ? '\t' : l.find(';') != std::string::npos ? ';' : ',';
            for (auto &h : cells(l, sep)) {
                int k = column(h, headUnit);
                if (k >= 0 && std::find(cols.begin(), cols.end(), k) != cols.end()) return c.fail("two columns mean the same as \"" + h + "\"", USAGE_ERROR);
                cols.push_back(k);
                if (k < 0) c.out.diags.push_back({"info", file, "Column \"" + h + "\" is not used", line, 0});
            }
            for (int k = 0; k < 5; k++) if (std::find(cols.begin(), cols.end(), k) == cols.end())
                return c.fail("the first line must name the columns: From,To,Distance,Clino,Compass,L,R,U,D,Note (Turkish names work too)", USAGE_ERROR);
            continue;
        }
        auto v = cells(l, sep);
        if (v.size() > cols.size()) { error(line, "The line has " + str((long)v.size()) + " cells but the header names " + str((long)cols.size()) + "; quote cells that contain the separator"); continue; }
        Row r;
        r.line = line;
        for (size_t i = 0; i < v.size(); i++) {
            int k = cols[i];
            if (k == 0) r.from = v[i];
            else if (k == 1) r.to = v[i];
            else if (k == 9) r.note = v[i];
            else if (k > 1) {
                r.r[k - 2] = reading(v[i], sep != ',');
                if (r.r[k - 2].bad) error(line, std::string("Not a number: ") + names[k - 2] + " \"" + v[i] + "\"");
                if (r.r[k - 2].doubtful) warn(line, std::string("Doubtful reading: ") + names[k - 2] + " " + v[i]);
            }
        }
        for (std::string *s : {&r.from, &r.to}) if (!s->empty() && s->back() == '?') { s->pop_back(); warn(line, "Doubtful station name: " + *s); }
        if (r.from == "-" || r.from == "--") r.from.clear();
        std::string t = lower(r.to);
        r.wall = !r.from.empty() && (t == "ws" || t == "wall" || t == "duvar" || ((t == "-" || t.empty()) && r.r[0].given));
        if (r.wall || t == "-" || t == "--") r.to.clear();
        rows.push_back(r);
    }
    if (rows.empty()) return c.fail("the table has no lines of data", USAGE_ERROR);

    // Units: a notebook in centimetres must not become a cave a hundred times too large.
    double longest = 0, widest = 0;
    bool whole = true;
    for (auto &r : rows) for (int i : {0, 3, 4, 5, 6}) if (r.r[i].given) {
        (i ? widest : longest) = std::max(i ? widest : longest, r.r[i].v);
        whole &= r.r[i].v == floor(r.r[i].v);
    }
    if (unit.empty()) unit = headUnit;
    if (unit.empty()) {
        if (whole && (longest > 50 || widest > 30)) return c.fail("distances up to " + num(longest, 0) + " without decimals look like centimetres; say --units cm or --units m", USAGE_ERROR);
        unit = "m";
        c.out.diags.push_back({"info", file, "The unit of length is taken to be metres (see --units)", 0, 0});
    }
    const double scale = unit == "cm" ? 0.01 : 1;
    for (auto &r : rows) for (int i : {0, 3, 4, 5, 6}) r.r[i].v *= scale;

    std::map<std::string, int> seen;
    const Row *before = nullptr;
    for (auto &r : rows) {
        for (const std::string *whole : {&r.from, &r.to}) if (!whole->empty()) {
            size_t colon = whole->rfind(':');   // PREFIX:NAME is a station of another survey
            const std::string *s = whole, part = colon == std::string::npos ? *whole : whole->substr(colon + 1);
            bool ok = part.size() <= 8 && !part.empty();
            for (char ch : part) ok &= nameChar(ch) && (unsigned char)ch < 128 && ch != '#';
            if (!ok) error(r.line, "Station name " + *s + ": Walls names have up to 8 characters without spaces, accents or any of ,;()<>*=:/#");
        }
        const bool shot = r.wall || (!r.from.empty() && !r.to.empty());
        if (!shot) {
            if (r.from.empty() && r.to.empty()) error(r.line, "The line names no station");
            else if (r.r[0].given || r.r[1].given || r.r[2].given) error(r.line, "The line has measurements but only one station");
            continue;
        }
        if (!r.wall && r.from == r.to) error(r.line, "The shot starts and ends at " + r.from);
        const bool vertical = r.r[1].given && fabs(fabs(r.r[1].v) - 90) < 0.01;
        for (int i = 0; i < 3; i++) if (!r.r[i].given && !(i == 2 && vertical)) error(r.line, std::string("Missing ") + names[i] + " of the shot from " + r.from);
        if (r.r[0].given && r.r[0].v <= 0) error(r.line, "The distance must be positive");
        if (r.r[1].given && fabs(r.r[1].v) > 90) error(r.line, "The clino reading " + r.r[1].text + " is beyond 90 degrees");
        if (r.r[2].given && (r.r[2].v < 0 || r.r[2].v > 360)) error(r.line, "The compass reading " + r.r[2].text + " is not within 0 to 360");
        if (r.r[0].v > 50) warn(r.line, "The shot is " + num(r.r[0].v, 2) + " m long; check it against the notebook");
        for (int i = 3; i < 7; i++) {
            if (r.r[i].given && r.r[i].v < 0) error(r.line, std::string("Negative ") + names[i]);
            if (r.r[i].v > 30) warn(r.line, std::string("The passage measures ") + num(r.r[i].v, 2) + " m " + names[i] + "; check it against the notebook");
        }
        if (before && r.r[0].given && before->r[0].v == r.r[0].v && before->r[1].v == r.r[1].v && before->r[2].v == r.r[2].v)
            warn(r.line, "The same distance, clino and compass as in the line before: copied by mistake?");
        before = &r;
        if (r.wall) continue;
        for (auto &o : rows) {
            if (&o == &r) break;
            if (o.wall || o.from.empty() || o.to.empty()) continue;
            if (o.from == r.from && o.to == r.to) warn(r.line, "The shot " + r.from + " to " + r.to + " is also on line " + str(o.line));
            if (o.from != r.to || o.to != r.from) continue;
            double turn = fabs(remainder(o.r[2].v + 180 - r.r[2].v, 360));
            if (fabs(o.r[0].v - r.r[0].v) > 0.05 + 0.02 * r.r[0].v || fabs(o.r[1].v + r.r[1].v) > 3 || (turn > 3 && fabs(r.r[1].v) < 80))
                warn(r.line, "The readings back from " + r.from + " to " + r.to + " do not agree with line " + str(o.line) + (fabs(turn - 180) < 10 ? ": one compass reading is turned by 180 degrees" : ""));
        }
        seen[r.from]; seen[r.to];
    }
    // Islands: usually a station name read wrongly.
    if (!seen.empty()) {
        std::map<std::string, std::string> group;
        for (auto &kv : seen) group[kv.first] = kv.first;
        for (size_t pass = 0; pass < seen.size(); pass++) {
            bool changed = false;
            for (auto &r : rows) if (!r.wall && group.count(r.from) && group.count(r.to) && group[r.from] != group[r.to]) { std::string m = std::min(group[r.from], group[r.to]); group[r.from] = group[r.to] = m; changed = true; }
            if (!changed) break;
        }
        std::map<std::string, std::string> list;
        for (auto &kv : group) list[kv.second] += " " + kv.first;
        if (list.size() > 1) {
            std::string m = "The shots do not hang together. Separate groups of stations:";
            for (auto &kv : list) m += "\n " + kv.second;
            warn(0, m + "\nThat is right only if other surveys or #FIX points connect them");
        }
        for (auto &r : rows) if (r.wall && !seen.count(r.from)) error(r.line, "The wall shot starts at " + r.from + ", which no other shot reaches");
    }
    for (auto &x : c.out.diags) if (x.severity == "error") return SURVEY_ERRORS;

    // The survey file. LRUDs face along the bisector of the shots before and after, unless the parser would not find it.
    std::vector<std::string> out;
    const std::string title = c.get("title", survey);
    out.push_back(";" + title);
    if (c.has("team")) out.push_back(";Team: " + c.get("team"));
    out.push_back(std::string("#UNITS Meters Order=DVA LRUD=") + (atTo ? "T" : "F") + (bisector ? "B" : "") + ":LRUD" + (c.has("decl") ? " Decl=" + num(c.number("decl", 0), 2) : ""));
    if (c.has("prefix")) out.push_back("#PREFIX " + c.get("prefix"));
    if (c.has("date")) out.push_back("#DATE " + date);
    out.push_back(";FROM\tTO\tDIST\tINCL\tAZ\t<L,R,U,D>");
    long shots = 0, walls = 0;
    // 13A1 belongs to branch 13A and 13 to the main passage. A name without a number at its end is a branch of its own.
    auto branchOf = [](std::string s) { while (!s.empty() && isdigit((unsigned char)s.back())) s.pop_back(); return s; };
    auto usable = [](const Row &o) { return !o.wall && !o.from.empty() && !o.to.empty() && o.r[2].given && fabs(o.r[1].v) < 89.9; };
    for (size_t i = 0; i < rows.size(); i++) {
        const Row &r = rows[i];
        const bool single = !r.wall && (r.from.empty() || r.to.empty());
        const std::string who = single ? r.from + r.to : atTo && !r.wall ? r.to : r.from;
        std::string lrud;
        bool any = false;
        for (int k = 3; k < 7; k++) { any |= r.r[k].given; lrud += (k > 3 ? "," : "") + (r.r[k].given ? num(r.r[k].v, 2) : std::string("--")); }
        if (any && r.wall) { warn(r.line, "Passage dimensions on a wall shot line are ignored"); any = false; }
        if (any) {
            const bool vertical = !single && fabs(fabs(r.r[1].v) - 90) < 0.01;
            bool found;
            if (atTo) found = i + 1 < rows.size() && !rows[i + 1].wall && rows[i + 1].from == who && !rows[i + 1].to.empty() && rows[i + 1].r[2].given && !vertical;
            else {
                size_t p = i;
                while (p && rows[p - 1].wall) p--;
                found = !single && !vertical;
                if (single) found = p && rows[p - 1].to == who && !rows[p - 1].from.empty() && rows[p - 1].r[2].given && p == i;
            }
            // At a junction Walls takes the bisector with whatever line comes next (or before). Use the shot that stays in the passage.
            const Row *other = nullptr, *adjacent = nullptr;
            if (bisector && !single && !vertical) {
                for (auto &o : rows) if (&o != &r && usable(o) && (atTo ? o.from : o.to) == who && (!other || (branchOf(atTo ? o.to : o.from) == branchOf(who) && branchOf(atTo ? other->to : other->from) != branchOf(who)))) other = &o;
                if (atTo && found) adjacent = &rows[i + 1];
                if (!atTo) { size_t p = i; while (p && rows[p - 1].wall) p--; if (p && rows[p - 1].to == who) adjacent = &rows[p - 1]; }
            }
            if (!bisector) found = !single && !vertical;
            if (other && other != adjacent) {
                const double a = r.r[2].v * M_PI / 180, b = other->r[2].v * M_PI / 180, e = sin(a) + sin(b), n = cos(a) + cos(b);
                double az = hypot(e, n) > 0.01 ? atan2(e, n) * 180 / M_PI : r.r[2].v;
                if (az < 0) az += 360;
                lrud += "," + num(az, 1);
            }
            else if (!found) {   // the direction of this shot, or of one that touches the station
                const Row *s = !single && !vertical ? &r : nullptr;
                for (auto &o : rows) if (!s && !o.wall && !o.from.empty() && !o.to.empty() && o.r[2].given && fabs(o.r[1].v) < 89.9 && (o.to == who || o.from == who)) s = &o;
                if (s) lrud += "," + num(s->r[2].v, 1);
                else if (r.r[3].given || r.r[4].given) { lrud += ",0"; warn(r.line, "No shot gives a direction for left and right at " + who + "; north is used"); }
            }
        }
        std::string s;
        if (single) { if (any) s = who + "\t<" + lrud + ">"; }
        else {
            s = r.from + "\t" + (r.wall ? "-" : r.to) + "\t" + num(r.r[0].v, 2) + "\t" + num(r.r[1].v, 1) + "\t" + (r.r[2].given ? num(r.r[2].v, 1) : "--") + (any ? "\t<" + lrud + ">" : "");
            r.wall ? walls++ : shots++;
        }
        std::string remark = r.wall ? r.note.empty() || lower(r.note) == "ws" ? "wall shot" : r.note : "";
        for (int k = 0; k < 7; k++) {
            if (r.r[k].infinite) remark += std::string(remark.empty() ? "" : "; ") + names[k] + ": open";
            if (r.r[k].doubtful) remark += std::string(remark.empty() ? "" : "; ") + "doubtful " + names[k];
        }
        if (!s.empty() || !remark.empty()) out.push_back(s + (remark.empty() ? "" : "\t;" + remark));
        if (!r.note.empty() && !r.wall) out.push_back("#NOTE " + (r.to.empty() ? r.from : r.to) + " " + r.note);
    }
    std::string body;
    for (auto &l : out) {
        std::string coded;
        if (!encode(l, false, coded)) return c.fail("\"" + l + "\" has characters that the code page cannot hold; for Turkish text use --encoding cp1254, here and in every later command on this project", USAGE_ERROR);
        body += coded + "\r\n";
    }

    // Into the project: a new item, or the file of an item that has no data yet.
    std::vector<Edit> edits;
    bool ok;
    std::vector<Node *> v;
    matching(*c.prj.root, ansi(survey, ok), false, v);
    std::string path;
    if (v.empty()) {
        Node *book;
        size_t at;
        if ((code = destination(c, book, at, nullptr))) return code;
        std::unique_ptr<Node> n(new Node);
        n->leaf = true;
        n->parent = book;
        n->flags = F_SEGMENT;
        if ((code = setProperty(c, *n, "name", survey)) || (code = setProperty(c, *n, "title", title))) return code;
        path = c.prj.surveyPath(*n);
        if (path.empty()) path = c.prj.wantedPath(*n);
        size_t slash = path.rfind('/');
        if (slash != std::string::npos && !exists(path.substr(0, slash + 1))) return c.fail("no such directory: " + path.substr(0, slash + 1), USAGE_ERROR);
        Edit p;
        p.path = c.prj.file;
        if (!readFile(p.path, p.before)) return c.fail("cannot read " + p.path, FAILURE);
        book->kids.insert(book->kids.begin() + at, std::move(n));
        p.after = projectText(c.prj);
        edits.push_back(p);
    }
    else {
        if (v.size() > 1 || !v[0]->leaf || v[0]->isOther()) return c.fail(survey + " is not one survey", USAGE_ERROR);
        path = c.prj.surveyPath(*v[0]);
        if (path.empty()) path = c.prj.wantedPath(*v[0]);
    }
    Edit e;
    e.path = path;
    if (exists(path)) {
        if (!readFile(path, e.before)) return c.fail("cannot read " + path, FAILURE);
        if (!c.has("force")) for (auto &l : splitLines(e.before)) {
            std::string t = trim(l);
            if (!t.empty() && t[0] != ';') return c.fail(path + " already has data; use another survey name, or --force to replace it (a .bak copy is kept)", FAILURE);
        }
    }
    e.after = body;
    edits.insert(edits.begin(), e);
    c.branch = c.prj.root.get();
    c.out.summary.push_back({"shots", str(shots)});
    c.out.summary.push_back({"wall_shots", str(walls)});
    c.out.summary.push_back({"units", quoted(unit)});
    return apply(c, edits);
}
