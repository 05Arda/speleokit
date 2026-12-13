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
    dir += "/wallsc-edit.XXXXXX";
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
        std::string tmp = path + ".wallsc-tmp";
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
