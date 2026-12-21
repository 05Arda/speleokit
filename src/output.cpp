// Text, CSV and JSON output.
#include <algorithm>
#include <stdlib.h>
#include <trx_str.h>
#include "output.h"

bool turkish = false, looksTurkish = false;

static void utf8(std::string &out, unsigned cp)
{
    if (cp < 0x80) out += (char)cp;
    else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 63)); }
    else { out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 63)); out += (char)(0x80 | (cp & 63)); }
}

// Survey files are in a Windows ANSI code page unless they already are UTF-8.
std::string text(const std::string &s)
{
    bool valid = true;
    for (size_t i = 0; i < s.size() && valid;) {
        unsigned char c = s[i];
        int n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        if (!n || i + n > s.size()) valid = false;
        for (int k = 1; valid && k < n; k++) if (((unsigned char)s[i + k] & 0xC0) != 0x80) valid = false;
        i += n ? n : 1;
    }
    if (valid) return s;
    static const unsigned short high[32] = {
        0x20AC, 0x81, 0x201A, 0x192, 0x201E, 0x2026, 0x2020, 0x2021, 0x2C6, 0x2030, 0x160, 0x2039, 0x152, 0x8D, 0x17D, 0x8F,
        0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x2DC, 0x2122, 0x161, 0x203A, 0x153, 0x9D, 0x17E, 0x178};
    std::string out;
    for (unsigned char c : s) {
        unsigned cp = c;
        if (c >= 0x80 && c < 0xA0) cp = high[c - 0x80];
        else if (turkish)
            cp = c == 0xD0 ? 0x11E : c == 0xDD ? 0x130 : c == 0xDE ? 0x15E : c == 0xF0 ? 0x11F : c == 0xFD ? 0x131 : c == 0xFE ? 0x15F : c;
        else if (c == 0xD0 || c == 0xDD || c == 0xDE || c == 0xF0 || c == 0xFD || c == 0xFE) looksTurkish = true;   // Icelandic otherwise
        utf8(out, cp);
    }
    return out;
}

std::string quoted(const std::string &s)
{
    std::string out = "\"";
    for (unsigned char c : text(s)) {
        if (c == '"' || c == '\\') { out += '\\'; out += (char)c; }
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); out += b; }
        else out += (char)c;
    }
    return out + "\"";
}

std::string num(double v, int decimals)
{
    char b[64];
    snprintf(b, sizeof(b), "%.*f", decimals, v);
    if (!strcmp(b, "-0.000") || !strcmp(b, "-0.00") || !strcmp(b, "-0.0")) return b + 1;
    return b;
}
std::string opt(double v, int decimals) { return v < 0 ? "" : num(v, decimals); }
std::string str(long v) { return std::to_string(v); }

static std::string colName(const std::string &c) { return c[0] == '#' ? c.substr(1) : c; }

static void printJson(const Output &o)
{
    std::string s = "{\"schema_version\":1,\"command\":" + quoted(o.command) + ",\"ok\":" + (o.code ? "false" : "true") +
                    ",\"exit_code\":" + str(o.code) + ",\"project\":" + quoted(o.project) + ",\"summary\":{";
    for (size_t i = 0; i < o.summary.size(); i++)
        s += (i ? "," : "") + quoted(o.summary[i].first) + ":" + o.summary[i].second;
    s += "},\"diagnostics\":[";
    for (size_t i = 0; i < o.diags.size(); i++) {
        const Diag &d = o.diags[i];
        s += std::string(i ? "," : "") + "{\"severity\":" + quoted(d.severity) + ",\"file\":" + quoted(d.file) +
             ",\"line\":" + str(d.line) + ",\"column\":" + str(d.column) + ",\"message\":" + quoted(d.message) + "}";
    }
    s += "],\"data\":{";
    fputs(s.c_str(), stdout);
    for (size_t t = 0; t < o.tables.size(); t++) {
        const Table &tb = o.tables[t];
        printf("%s%s:[", t ? "," : "", quoted(tb.key).c_str());
        for (size_t r = 0; r < tb.rows.size(); r++) {
            s = r ? ",{" : "{";
            for (size_t c = 0; c < tb.cols.size(); c++) {
                const std::string &v = tb.rows[r][c];
                s += (c ? "," : "") + quoted(colName(tb.cols[c])) + ":";
                if (tb.cols[c][0] == '#') s += v.empty() ? "null" : v;
                else s += quoted(v);
            }
            s += "}";
            fputs(s.c_str(), stdout);
        }
        fputs("]", stdout);
    }
    puts("}}");
}

static std::string csvCell(const std::string &v)
{
    std::string s = text(v);
    if (s.find_first_of(",\"\n\r") == std::string::npos) return s;
    std::string q = "\"";
    for (char c : s) { if (c == '"') q += '"'; q += c; }
    return q + "\"";
}

static size_t width(const std::string &s)   // characters, not bytes
{
    size_t n = 0;
    for (unsigned char c : s) n += (c & 0xC0) != 0x80;
    return n;
}

void printDiags(const std::vector<Diag> &diags, FILE *f)
{
    for (const Diag &d : diags) {
        std::string where = d.file;
        if (d.line) where += ":" + str(d.line);
        if (d.column) where += ":" + str(d.column);
        fprintf(f, "%s: %s%s%s\n", d.severity.c_str(), text(where).c_str(), where.empty() ? "" : ": ", text(d.message).c_str());
    }
}

static void printText(const Output &o, bool csv)
{
    if (!csv) for (auto &kv : o.summary) {
        std::string v = kv.second;
        if (v.size() > 1 && v[0] == '"') v = v.substr(1, v.size() - 2);
        printf("%s: %s\n", kv.first.c_str(), v.c_str());
    }
    bool first = true;
    for (const Table &tb : o.tables) {
        if (csv) {
            if (!first) puts("");
            for (size_t c = 0; c < tb.cols.size(); c++) printf("%s%s", c ? "," : "", colName(tb.cols[c]).c_str());
            puts("");
            for (auto &r : tb.rows) {
                for (size_t c = 0; c < r.size(); c++) printf("%s%s", c ? "," : "", csvCell(r[c]).c_str());
                puts("");
            }
        }
        else if (!tb.rows.empty()) {
            std::vector<size_t> w;
            for (auto &c : tb.cols) w.push_back(width(colName(c)));
            std::vector<std::vector<std::string>> cells;
            for (auto &r : tb.rows) {
                cells.emplace_back();
                for (size_t c = 0; c < r.size(); c++) {
                    cells.back().push_back(text(r[c]));
                    w[c] = std::max(w[c], width(cells.back().back()));
                }
            }
            if (!first || !o.summary.empty()) puts("");
            if (o.tables.size() > 1) printf("[%s]\n", tb.key);
            auto line = [&](const std::vector<std::string> &r) {
                std::string s;
                for (size_t c = 0; c < r.size(); c++) {
                    std::string pad(w[c] - width(r[c]), ' ');
                    s += tb.cols[c][0] == '#' ? pad + r[c] : r[c] + pad;
                    if (c + 1 < r.size()) s += "  ";
                }
                while (!s.empty() && s.back() == ' ') s.pop_back();
                puts(s.c_str());
            };
            std::vector<std::string> head;
            for (auto &c : tb.cols) head.push_back(colName(c));
            line(head);
            for (auto &r : cells) line(r);
        }
        first = false;
    }
    printDiags(o.diags, stderr);
}

void print(const Output &o, bool json, bool csv)
{
    if (json) printJson(o);
    else printText(o, csv);
}

int Command::fail(const std::string &msg, int code)
{
    if (json) {
        out.code = code;
        out.summary.clear();
        out.tables.clear();
        out.diags.push_back({"error", "", msg, 0, 0});
        printJson(out);
        printed = true;
    }
    else fprintf(stderr, "speleokit: %s\n", text(msg).c_str());
    return code;
}

// Command line text is UTF-8; survey files are in the ANSI code page.
std::string ansi(const std::string &utf, bool &ok)
{
    static std::map<std::string, char> back;
    static int built = -1;
    if (built != (int)turkish) {
        const bool before = looksTurkish;   // this decodes every code
        back.clear();
        for (int c = 0x80; c < 0x100; c++) back[text(std::string(1, (char)c))] = (char)c;
        looksTurkish = before;
        built = turkish;
    }
    std::string out;
    ok = true;
    for (size_t i = 0; i < utf.size();) {
        unsigned char c = utf[i];
        size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1;
        std::string ch = utf.substr(i, n);
        i += n;
        if (n == 1 && c < 0x80) { out += ch; continue; }
        auto it = back.find(ch);
        if (it == back.end()) { ok = false; out += '?'; }
        else out += it->second;
    }
    return out;
}
