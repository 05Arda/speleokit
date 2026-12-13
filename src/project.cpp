// .wpj reader. Tokenizing is done by the original trx_str/cfg.c with the original keyword
// table (prjtypes.h); node handling mirrors ReadBookNode()/OnOpenDocument() in Prjdoc.cpp.
#include <dirent.h>
#include <sys/stat.h>
#include <trx_str.h>
#include "prjtypes.h"
#include "app.h"

enum {   // CPrjListNode flags, from prjhier.h
    FLG_REFUSEUNCHK = 1 << 3, FLG_REFUSECHK = 1 << 4,
    FLG_DATEUNCHK = 1 << 5, FLG_GRIDUNCHK = 1 << 7,
    FLG_VTVERTUNCHK = 1 << 9, FLG_VTLENUNCHK = 1 << 11, FLG_SURVEYNOT = 1 << 13
};

bool Node::inherited(unsigned mask) const
{
    unsigned bits = flags & mask;
    if (bits || !parent) return bits > (bits ^ mask);
    return parent->inherited(mask);
}

const PRJREF *Node::assignedRef() const
{
    const Node *p = this;
    while (p && !(p->flags & (FLG_REFUSEUNCHK | FLG_REFUSECHK))) p = p->parent;
    return p ? p->ref.get() : nullptr;
}

std::string Node::baseName() const
{
    std::string s = name.substr(0, 8);   // LEN_BASENAME
    size_t dot = s.rfind('.');
    if (dot != std::string::npos) s.resize(dot);
    return s;
}

bool Node::isOther() const { return (flags & FLG_SURVEYNOT) != 0; }

// Resolve a path written on a case-insensitive filesystem.
static std::string resolveCase(const std::string &path)
{
    struct stat st;
    if (!stat(path.c_str(), &st)) return path;
    std::string done = path[0] == '/' ? "/" : "";
    size_t i = 0;
    while (i < path.size()) {
        size_t j = path.find('/', i);
        if (j == std::string::npos) j = path.size();
        std::string part = path.substr(i, j - i);
        i = j + 1;
        if (part.empty()) continue;
        std::string next = done + part;
        if (stat(next.c_str(), &st)) {
            DIR *d = opendir(done.empty() ? "." : done.c_str());
            if (!d) return "";
            next.clear();
            while (dirent *e = readdir(d))
                if (!strcasecmp(e->d_name, part.c_str())) { next = done + e->d_name; break; }
            closedir(d);
            if (next.empty()) return "";
        }
        done = next;
        if (j < path.size()) done += '/';
    }
    return done;
}

static bool isAbsolute(const std::string &p)
{
    return !p.empty() && (p[0] == '\\' || p[0] == '/' || (p.size() > 1 && p[1] == ':'));
}

static std::string slashed(std::string s)
{
    for (char &c : s) if (c == '\\') c = '/';
    return s;
}

static std::string prefixOf(const std::string &dir, const Node &n)
{
    std::string p;
    if (isAbsolute(n.path)) p = slashed(n.path);
    else {
        p = n.parent ? prefixOf(dir, *n.parent) : dir;
        p += slashed(n.path);
    }
    if (p.empty() || p.back() != '/') p += '/';
    return p;
}

std::string Project::wantedPath(const Node &n) const
{
    std::string p = prefixOf(dir, n);
    if (n.leaf && !n.name.empty()) {
        p += n.name;
        if (!n.isOther() && n.name.find('.') == std::string::npos) p += ".SRV";
    }
    return p;
}

std::string Project::surveyPath(const Node &n) const
{
    std::string want = wantedPath(n), p = resolveCase(want);
    struct stat st;
    auto it = replaced.find(p.empty() ? want : p);
    if (it != replaced.end()) return it->second;
    return (!p.empty() && !stat(p.c_str(), &st) && S_ISREG(st.st_mode)) ? p : "";
}

static const Node *findNode(const Node &n, const char *key)
{
    if (!strcasecmp(n.name.c_str(), key) || !strcasecmp(n.title.c_str(), key)) return &n;
    for (auto &k : n.kids) if (const Node *r = findNode(*k, key)) return r;
    return nullptr;
}

const Node *Project::find(const std::string &key) const { return findNode(*root, key.c_str()); }

// ---- loader ----

static FILE *wpjFile;

static int PASCAL wpjLine(NPSTR buf, int sizbuf)
{
    if (!fgets(buf, sizbuf, wpjFile) || *buf == 0x1A) return CFG_ERR_EOF;
    int n = (int)strlen(buf);
    while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = 0;
    return n;
}

static void loadReference(Node &n)
{
    cfg_quotes = 1;
    cfg_GetArgv(cfg_argv[1], CFG_PARSE_ALL);
    cfg_quotes = 0;
    if (cfg_argc < 14) return;
    std::unique_ptr<PRJREF> pr(new PRJREF);
    pr->north = atof(cfg_argv[0]);
    pr->east = atof(cfg_argv[1]);
    pr->zone = (short)atoi(cfg_argv[2]);
    pr->conv = (float)atof(cfg_argv[3]);
    pr->elev = atoi(cfg_argv[4]);
    pr->flags = (BYTE)atoi(cfg_argv[5]);
    pr->latdeg = (BYTE)atoi(cfg_argv[6]);
    pr->latmin = (BYTE)atoi(cfg_argv[7]);
    pr->latsec = (float)atof(cfg_argv[8]);
    pr->londeg = (BYTE)atoi(cfg_argv[9]);
    pr->lonmin = (BYTE)atoi(cfg_argv[10]);
    pr->lonsec = (float)atof(cfg_argv[11]);
    pr->datum = (BYTE)atoi(cfg_argv[12]);
    snprintf(pr->datumname, REF_SIZDATUMNAME, "%s", cfg_argv[13]);
    n.ref = std::move(pr);
    n.flags |= FLG_REFUSECHK;
    n.flags &= ~FLG_REFUSEUNCHK;
}

static std::string prepareName(const char *arg, bool leaf)
{
    std::string s = trx_Stpnam(arg);
    if (!leaf) {
        size_t dot = s.rfind('.');
        if (dot != std::string::npos) s.resize(dot);
    }
    return s;
}

// Returns false on a syntax error. "current" is the node the following directives describe.
static bool readBook(Node &book, int depth, std::string &error)
{
    Node *current = &book;
    for (;;) {
        int typ;
        while (!(typ = cfg_GetLine())) {}
        if (typ < 0) {
            error = typ == CFG_ERR_EOF ? "unexpected end of project file" :
                    typ == CFG_ERR_KEYWORD ? "unknown keyword" : "line too long";
            return false;
        }
        const char *arg = cfg_argc < 2 ? nullptr : cfg_argv[1];
        if (!arg && typ != PRJ_CFG_NAME && typ != PRJ_CFG_ENDBOOK && typ != PRJ_CFG_PATH) {
            error = "missing argument";
            return false;
        }
        switch (typ) {
        case PRJ_CFG_STATUS: {
            unsigned v = (unsigned)atoi(arg);
            current->floating = (v & 2) != 0;
            current->open = (v & 1) != 0;
            current->flags = v >> 3;
            break;
        }
        case PRJ_CFG_OPTIONS: current->options = arg; break;
        case PRJ_CFG_REF: if (!current->ref) loadReference(*current); break;
        case PRJ_CFG_NAME: if (arg) current->name = prepareName(arg, current->leaf); break;
        case PRJ_CFG_PATH:
            if (arg) {
                current->path = arg;
                if (current->path.size() > 1 && current->path.back() == '\\') current->path.pop_back();
            }
            break;
        case PRJ_CFG_SURVEY:
        case PRJ_CFG_BOOK: {
            std::unique_ptr<Node> n(new Node);
            n->leaf = typ == PRJ_CFG_SURVEY;
            n->title = arg;
            n->parent = &book;
            current = n.get();
            book.kids.push_back(std::move(n));
            if (typ == PRJ_CFG_BOOK) {
                if (depth > 100) { error = "project nested too deeply"; return false; }
                if (!readBook(*current, depth + 1, error)) return false;
            }
            break;
        }
        case PRJ_CFG_ENDBOOK: return true;
        default: break;
        }
    }
}

bool loadProject(const std::string &wpj, Project &prj, std::string &error)
{
    wpjFile = fopen(wpj.c_str(), "rb");
    if (!wpjFile) { error = "cannot open " + wpj; return false; }

    static unsigned char line[384];
    cfg_LineInit(wpjLine, line, sizeof(line), '.');
    cfg_KeyInit(prjtypes, PRJ_CFG_NUMTYPES);
    cfg_quotes = 0;

    prj.file = wpj;
    size_t slash = wpj.rfind('/');
    prj.dir = slash == std::string::npos ? "./" : wpj.substr(0, slash + 1);

    int typ;
    while (!(typ = cfg_GetLine())) {}
    bool ok = false;
    if (typ != PRJ_CFG_BOOK || cfg_argc < 2) error = "not a Walls project file";
    else {
        prj.root.reset(new Node);
        prj.root->title = cfg_argv[1];
        prj.root->flags |= FLG_REFUSEUNCHK | FLG_DATEUNCHK | FLG_GRIDUNCHK | FLG_VTVERTUNCHK | FLG_VTLENUNCHK;
        ok = readBook(*prj.root, 0, error);
        if (!ok) error += " at line " + std::to_string(cfg_linecnt);
    }
    fclose(wpjFile);
    if (ok) {   // SetRootFlag(): unchecked unless checked
        const unsigned unchk[] = {FLG_REFUSEUNCHK, FLG_DATEUNCHK, FLG_GRIDUNCHK, FLG_VTVERTUNCHK, FLG_VTLENUNCHK};
        for (unsigned f : unchk)
            if (!(prj.root->flags & (f << 1))) prj.root->flags |= f;
    }
    return ok;
}

// ---- writer: PrjWrite(), SaveReference() and WriteNode() in Prjdoc.cpp ----

static void writeLine(std::string &out, int type, const std::string &value)
{
    std::string s = std::string(".") + prjtypes[type - 1];
    if (type != PRJ_CFG_ENDBOOK) s += "\t" + value;
    out += s.substr(0, 254) + "\r\n";
}

static void writeNode(std::string &out, const Node &n)
{
    enum { MASK_UNCHK = FLG_REFUSEUNCHK + FLG_DATEUNCHK + FLG_GRIDUNCHK + FLG_VTVERTUNCHK + FLG_VTLENUNCHK };
    writeLine(out, n.leaf ? PRJ_CFG_SURVEY : PRJ_CFG_BOOK, n.title);
    if (!n.name.empty()) writeLine(out, PRJ_CFG_NAME, n.name);
    if (!n.path.empty()) writeLine(out, PRJ_CFG_PATH, n.path);
    if (!n.options.empty()) writeLine(out, PRJ_CFG_OPTIONS, n.options);
    unsigned status = n.flags;
    if (!n.parent) status &= ~MASK_UNCHK;
    status &= ~FLG_REFUSECHK;
    status = 2 * n.floating + n.open + (status << 3);
    if (status) writeLine(out, PRJ_CFG_STATUS, std::to_string(status));
    if (const PRJREF *r = n.ref.get()) {
        char buf[256];
        snprintf(buf, sizeof(buf), "%.3f %.3f %d %.3f %u %u %u %u %.3f %u %u %.3f %u \"%s\"", r->north, r->east, r->zone, r->conv, r->elev,
                 r->flags, r->latdeg, r->latmin, r->latsec, r->londeg, r->lonmin, r->lonsec, r->datum, r->datumname);
        writeLine(out, PRJ_CFG_REF, buf);
    }
    if (n.leaf) return;
    for (auto &k : n.kids) writeNode(out, *k);
    writeLine(out, PRJ_CFG_ENDBOOK, "");
}

std::string projectText(const Project &prj)
{
    std::string out = ";WALLS Project File\r\n";
    writeNode(out, *prj.root);
    return out;
}
