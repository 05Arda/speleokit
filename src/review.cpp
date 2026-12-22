// Glue around the original review-side sources (see compat/review/review_shim.h): defines the globals they share,
// rebuilds the segment tree as CSegView::InitSegTree() does, and supplies the values that dialogs would.
#include <stdarg.h>
#include <set>
#include "review_shim.h"
#include "expsef.h"
#include "review.h"

// ---- globals of compile.h, plotview.cpp, segview.cpp ----

double walls_profile = -1;   // the direction of view while a profile is written (wallsvg.cpp)
static CSegView theSegView;
static CPlotView thePlotView;
static CPrjDoc theDoc;
CSegView *pSV = &theSegView;
CPlotView *pPV = &thePlotView;
float fLrudExag = 0;
double zLastPt, fView;
BOOL bProfile;
UINT rayCnt;
std::vector<RAYPOINT> vRayPnt;
std::vector<POINT> vPnt;
CDBFile dbNTN, dbNTS, dbNTP;
CNTVFile dbNTV;
CTRXFile ixSEG;
CTRXFile *pixNAM;
SEGHDR *pixSEGHDR;
strtyp *pSTR;
vectyp *pVEC;
plttyp *pPLT;
nettyp *pNTN;
DWORD numfiles;
double fTotalLength;

NTW_HEADER CCompView::m_NTWhdr;
POINT *CCompView::m_pNTWpnt;
NTW_POLYGON *CCompView::m_pNTWply;
CPrjListNode *CPrjDoc::m_pReviewNode, *CPrjDoc::m_pErrorNode;
CPrjDoc *CPrjDoc::m_pLogDoc = &theDoc;
double CPrjDoc::m_ReviewScale = 1.0;
LINENO CPrjDoc::m_nLineStart;
int CPrjDoc::m_nCharStart;
styletyp *CSegView::m_StyleHdr;
int CSegView::m_PenStyle[SEG_NUM_PENSTYLES];

static PRJFONT mapFont = {60};
// CPlotView::m_mfDflt[1], the printer and export format
MAPFORMAT CPlotView::m_mfPrint = {9.5, 7.5, 4, 3, 1, 5, 1, 1, 4, 3, 0, 6, 2, 1, 1, FALSE, FALSE, 0, 2, FALSE, TRUE,
                                  &mapFont, &mapFont, &mapFont};
MAPFORMAT CPlotView::m_mfFrame = {8.0, 0.0, 0, 3, 1, 5, 1, 1, 2, 3, 0, 6, 1, 1, 1, FALSE, TRUE, 0, 2, FALSE, FALSE,
                                  &mapFont, NULL, &mapFont};
GRIDFORMAT CPlotView::m_GridFormat = {100.0, 1.0, 0.0, 0.0, 0.0, 100.0, 1.0, 0.0, 0.0, 100.0, 0, 0, FALSE};

extern "C" {
int PASCAL sefexp_Export(EXPTYP *);
int PASCAL shp_Export(LPCSTR, LPCSTR, UINT, LPFN_EXPORT_CB);
char *PASCAL shp_ErrMsg(int);
int PASCAL svg_Export(UINT, LPFN_EXPORT_CB);
char *PASCAL svg_ErrMsg(int);
typedef int(PASCAL *IMPORT_CB)(int, LPVOID);
int PASCAL sefimp_Import(LPSTR, LPSTR, IMPORT_CB);
int PASCAL sefimp_ErrMsg(LPCSTR *, int);
int PASCAL css_Import(LPSTR, LPSTR, IMPORT_CB);
int PASCAL css_ErrMsg(LPCSTR *, LPCSTR *, int);
}

// ---- messages ----

static std::vector<review::Message> log_;
static bool overwriteOk;
std::vector<review::Message> &review::messages() { return log_; }

struct ResString { UINT id; const char *text; };
static const ResString resStrings[] = {
#include "strings.inc"
};
const char *walls_string(UINT id)
{
    for (const ResString &r : resStrings) if (r.id == id) return r.text;
    return "";
}

int walls_message(UINT type, const char *text)
{
    log_.push_back({(type & 0x30) == MB_ICONEXCLAMATION, text});
    if (type & MB_YESNO) return IDNO;
    if (type & MB_OKCANCEL) return overwriteOk ? IDOK : IDCANCEL;
    return IDOK;
}
static int vmessage(UINT type, const char *format, va_list va)
{
    char buf[4096];
    vsnprintf(buf, sizeof(buf), format, va);
    return walls_message(type, buf);
}
int CMsgBox(UINT type, const char *format, ...) { va_list va; va_start(va, format); int r = vmessage(type, format, va); va_end(va); return r; }
int CMsgBox(UINT type, UINT id, ...) { va_list va; va_start(va, id); int r = vmessage(type, walls_string(id), va); va_end(va); return r; }
int walls_AfxMessageBox(UINT id) { return walls_message(0, walls_string(id)); }

static CWallsApp theApp;
CWallsApp *AfxGetApp() { return &theApp; }

std::string &CFileBuffer::text() { static std::string s; return s; }
static void vwrite(CFileBuffer &f, const char *format, va_list va)
{
    char buf[256];
    int n = vsnprintf(buf, 255, format, va);
    f.Write(buf, n < 0 || n > 254 ? 254 : n);
}
void CDECL CFileBuffer::WriteArgv(const char *format, ...) { va_list va; va_start(va, format); vwrite(*this, format, va); va_end(va); }
void CDECL CFileBuffer::WriteArgv(UINT id, ...) { va_list va; va_start(va, id); vwrite(*this, walls_string(id), va); va_end(va); }

extern "C" char __start_svgbss[], __stop_svgbss[], __start_svgdata[], __stop_svgdata[];
static void freshSvgDll()   // loading the DLL again starts with unused variables
{
    static std::string bss, data;
    if (data.empty()) {
        bss.assign(__start_svgbss, __stop_svgbss - __start_svgbss);
        data.assign(__start_svgdata, __stop_svgdata - __start_svgdata);
        return;
    }
    memcpy(__start_svgbss, bss.data(), bss.size());
    memcpy(__start_svgdata, data.data(), data.size());
}
HINSTANCE LoadLibrary(const char *name)
{
    if (!strcasecmp(name, EXP_SVGDLL_NAME)) freshSvgDll();
    return (HINSTANCE)name;
}
// Each DLL had its own copy of the database libraries, so its default caches were not the application's.
struct OwnCaches {
    TRX_CSH trx = trx_defCache;
    TRX_CSH dbf = dbf_defCache;
    OwnCaches() { trx_defCache = 0; dbf_defCache = 0; }
    ~OwnCaches() { trx_defCache = trx; dbf_defCache = dbf; }
};
static int PASCAL svgExport(UINT flags, LPFN_EXPORT_CB cb) { OwnCaches c; return svg_Export(flags, cb); }
static int PASCAL shpExport(LPCSTR path, LPCSTR base, UINT flags, LPFN_EXPORT_CB cb) { OwnCaches c; return shp_Export(path, base, flags, cb); }

void *GetProcAddress(HINSTANCE lib, const char *name)
{
    const char *dll = (const char *)lib;
    if (!strcasecmp(dll, EXP_SVGDLL_NAME)) return strcmp(name, EXP_DLL_ERRMSG) ? (void *)svgExport : (void *)svg_ErrMsg;
    if (!strcasecmp(dll, EXP_SHPDLL_NAME)) return strcmp(name, EXP_DLL_ERRMSG) ? (void *)shpExport : (void *)shp_ErrMsg;
    return (void *)sefexp_Export;
}

// ---- utility.cpp ----

void PASCAL GetStrFromFld(char *s, const void *f, int len)
{
    while (len && ((char *)f)[len - 1] == ' ') len--;
    memcpy(s, f, len);
    s[len] = 0;
}
void GetStrFromDateFld(char *s, void *date, LPCSTR delim)
{
    DWORD dw = *(DWORD *)date;
    if (!(dw &= 0xFFFFFF)) *s = 0;
    else sprintf(s, "%04u%s%02u%s%02u", (unsigned)((dw >> 9) & 0x7FFF), delim, (unsigned)((dw >> 5) & 0xF), delim, (unsigned)(dw & 0x1F));
}
void ElimNL(char *p) { while (*p) if (*p++ == '\n') p[-1] = ' '; }
LPCSTR TrimPath(const CString &path, int) { return path; }
int CompareNumericLabels(LPCSTR p, LPCSTR p1)
{
    while (*p && *p1) {
        if (isdigit((BYTE)*p) && isdigit((BYTE)*p1)) {
            int i = atoi(p), j = atoi(p1);
            if (i != j) return (i < j) ? -1 : 1;
            while (isdigit((BYTE)*++p)) {}
            while (isdigit((BYTE)*++p1)) {}
            continue;
        }
        int i = toupper(*p++) - toupper(*p1++);
        if (i) return (i < 0) ? -1 : 1;
    }
    return (*p1) ? -1 : (*p != 0);
}

// ---- project side ----

static std::string workStem;

CPrjListNode *CPrjListNode::FindName(const char *pName)   // prjhier.cpp
{
    if (!*pName || IsOther()) return NULL;
    if (!m_bLeaf) {
        if (!strcasecmp(m_Name, pName)) return this;
        for (CPrjListNode *n = FirstChild(); n; n = n->NextSibling())
            if (CPrjListNode *p = n->FindName(pName)) return p;
        return NULL;
    }
    return strcasecmp(pName, BaseName()) ? NULL : this;
}
CPrjListNode *CPrjListNode::FindFirstSVG(CPrjListNode *pFirst)
{
    if (IsLeaf()) {
        if (this == pFirst || !IsOther() || IsFloating()) return NULL;
        const char *p = trx_Stpext(Name());
        return (!strcasecmp(p, ".svg") || !strcasecmp(p, ".svgz")) ? this : NULL;
    }
    for (CPrjListNode *n = FirstChild(); n; n = n->NextSibling())
        if (!n->IsFloating()) if (CPrjListNode *p = n->FindFirstSVG(pFirst)) return p;
    return NULL;
}

int CPrjDoc::log_write(LPCSTR text)
{
    std::string s = text;
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
    log_.push_back({false, s});
    return 0;
}
char *CPrjDoc::WorkPath(CPrjListNode *, int typ)
{
    static char buf[1024];
    static const char *const ext[TYP_COUNT] = {"NTV", "NTN", "NTP", "NTS", "NTA", "NAM", "$$$", "LST", "wrl", "WMF", "SEF",
                                               "LOG", "svg", "NTW", "NTAC"};
    snprintf(buf, sizeof(buf), "%s.%s", workStem.c_str(), ext[typ]);
    return buf;
}
char *CPrjDoc::GetNetNameOfOrigin(char *name) { GetStrFromFld(name, pNTN->name, NET_SIZNAME); return name; }
LPCSTR CPrjDoc::GetDatumStr(char *buf, CPrjListNode *node)
{
    PRJREF *pr = node->GetAssignedRef();
    char zone[40];
    if (abs(pr->zone) > 60) snprintf(zone, sizeof(zone), "UPS %c", pr->zone > 0 ? 'N' : 'S');
    else snprintf(zone, sizeof(zone), "UTM %u%c", abs(pr->zone), pr->zone > 0 ? 'N' : 'S');
    sprintf(buf, "%s Grid Conv: %.3f  Datum: %s", zone, pr->conv, pr->datumname);
    return buf;
}
UINT getShortPrefix(char *field, UINT pfx)
{
    char full[SRV_LEN_PREFIX_DISP + 16];
    UINT r = CSegView::GetPrefix(full, pfx);
    if (!r) *full = 0;
    if (strlen(full) > SHP_LEN_PREFIX) {
        static bool told;
        if (!told) log_.push_back({false, std::string("Prefixes longer than 8 characters are shortened in this format, for example ") + full});
        told = true;
        std::string s = full;   // the part next to the name distinguishes stations best
        size_t colon = s.rfind(':');
        if (colon != std::string::npos) s.erase(0, colon + 1);
        strcpy(full, s.substr(0, SHP_LEN_PREFIX).c_str());
    }
    strcpy(field, full);
    return r;
}
static VIEWFORMAT listFrame;
void CPrjDoc::InitViewFormat(VIEWFORMAT *pVF) { *pVF = listFrame; }
CPlotView *CSegView::InitPlotView() { return pPV; }

void CMainFrame::PutRef(PRJREF *pr)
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
void CMainFrame::ConvertUTM2LL(double *xy)
{
    MD.east = xy[0];
    MD.north = xy[1];
    MF(MAG_CVTUTM2LL3);
    xy[0] = MD.lon.fdeg * MD.lon.isgn;
    xy[1] = MD.lat.fdeg * MD.lat.isgn;
}

void CSvgAdv::LoadAdvParams(SVG_ADV_PARAMS *a, BOOL merging)   // the registry defaults
{
    a->decimals = SVG_DECIMALS_DFLT;
    a->uFlags = SVG_ADV_FLAGS_DFLT;
    if (!merging) return;
    a->vecs_used = SVG_VECTOR_CNT_DFLT;
    a->dist_exp = (float)atof(SVG_DISTANCE_EXP_DFLT);
    a->dist_off = (float)atof(SVG_DISTANCE_OFF_DFLT);
    a->maxCoordChg = (float)atof(SVG_MAXCOORDCHG_DFLT);
    a->len_exp = (float)atof(SVG_LENGTH_EXP_DFLT);
    a->len_min = (float)atof(SVG_LENGTH_MIN_DFLT);
}
int CSvgProcDlg::DoModal()   // CSvgProcDlg::DoDataExchange()
{
    int e = m_pfnExp(SVG_WRITENTW, m_pfnCB);
    if (!e) return IDCANCEL;
    log_.push_back({false, std::string("Passage outlines of the attached SVG were not used: ") + m_pfnErr(e)});
    return IDOK;
}
BOOL LoadNTW()   // plotsvg.cpp
{
    FILE *f = fopen(theDoc.WorkPath(NULL, CPrjDoc::TYP_NTW), "rb");
    if (!f) return FALSE;
    NTW_HEADER h;
    POINT *pts = NULL;
    BOOL ok = fread(&h, sizeof(h), 1, f) == 1;
    if (ok) {
        size_t n = h.nPoints * sizeof(POINT) + h.nPolygons * sizeof(NTW_POLYGON) + h.nPolyRecs * sizeof(NTW_RECORD) +
                   h.nMaskName * sizeof(SHP_MASKNAME);
        pts = (POINT *)malloc(n);
        ok = pts && fread(pts, 1, n, f) == n;
    }
    fclose(f);
    if (!ok) { free(pts); return FALSE; }
    CCompView::m_NTWhdr = h;
    CCompView::m_pNTWpnt = pts;
    CCompView::m_pNTWply = (NTW_POLYGON *)(pts + h.nPoints);
    return TRUE;
}

int CHierListNode::Attach(CHierListNode *pPrev, BOOL bIsSibling)   // hierlb.cpp
{
    if (bIsSibling) {
        m_pParent = pPrev->m_pParent;
        m_pNextSibling = pPrev->m_pNextSibling;
        pPrev->m_pNextSibling = this;
    }
    else {
        m_pParent = pPrev;
        CHierListNode *pNext = pPrev->m_pFirstChild, *pLast = NULL;
        while (pNext && Compare(pNext) >= 0) { pLast = pNext; pNext = pNext->m_pNextSibling; }
        m_pNextSibling = pNext;
        if (pLast) pLast->m_pNextSibling = this;
        else m_pParent->m_pFirstChild = this;
    }
    m_Level = m_pParent ? m_pParent->m_Level + 1 : 0;
    return 0;
}

static std::vector<std::unique_ptr<CPrjListNode>> prjNodes;
static PRJREF refs[64];

static CPrjListNode *addNode(const Project &prj, const Node &n, CPrjListNode *parent, const Node *wanted, CPrjListNode **found)
{
    prjNodes.emplace_back(new CPrjListNode);
    CPrjListNode *p = prjNodes.back().get();
    p->m_node = &n;
    p->m_pParent = parent;
    p->m_bLeaf = n.leaf;
    p->m_bFloating = n.floating;
    p->m_uFlags = n.flags;
    p->m_bGrid = n.inherited(FLG_GRIDMASK);
    p->m_bDate = n.inherited(FLG_DATEMASK);
    p->m_Title = n.title.c_str();
    p->m_Name = n.name.c_str();
    p->m_Base = n.baseName().c_str();
    p->m_Options = n.options.c_str();
    p->m_pRef = const_cast<PRJREF *>(n.assignedRef());
    p->m_dwFileChk = 0;
    if (n.leaf) {
        p->m_File = prj.surveyPath(n).c_str();
        p->m_dwFileChk = !n.isOther() && !n.name.empty() && !p->m_File.IsEmpty();
    }
    CHierListNode **link = &p->m_pFirstChild;
    for (auto &k : n.kids) {
        CPrjListNode *c = addNode(prj, *k, p, wanted, found);
        *link = c;
        link = &c->m_pNextSibling;
        if (!c->m_bFloating) p->m_dwFileChk |= c->m_dwFileChk;
    }
    if (&n == wanted) *found = p;
    return p;
}
static CPrjListNode *buildNodes(const Project &prj, const Node &branch)
{
    CPrjListNode *found = NULL;
    prjNodes.clear();
    addNode(prj, *prj.root, NULL, &branch, &found);
    CPrjDoc::m_pReviewNode = found;
    return found;
}

// ---- .NTA writer: the database half of srv_CB() and AddSegment() in compile.cpp ----

static std::string gradientFile;
static CTRXFile oldSEG;
static bool haveOld;

static void initHeader(SEGHDR *sh, bool feet)   // CSegView::InitSegHdr()
{
    memset(sh, 0, sizeof(*sh));
    sh->version = NTA_VERSION;
    sh->style[HDR_GRIDLINES].SetFloating(TRUE);
    sh->style[HDR_GRIDLINES].SetLineIdx(CSegView::PS_DOT_IDX);
    sh->style[HDR_GRIDLINES].SetLineColor(RGB_GRAY);
    sh->style[HDR_OUTLINES].SetLineColor(RGB_WHITE);
    sh->style[HDR_OUTLINES].SetLineIdx(CSegView::PS_SOLID_IDX);
    sh->style[HDR_OUTLINES].SetFloating(TRUE);
    sh->style[HDR_NOTES].SetLineColor(RGB_WHITE);
    sh->style[HDR_LABELS].SetLineColor(RGB_WHITE);
    sh->style[HDR_FLOOR].SetLineColor(RGB_GRAY);
    sh->style[HDR_FLOOR].SetLrudEnlarge(5);
    sh->style[HDR_FLOOR].SetLrudStyleIdx(0);
    sh->style[HDR_MARKERS].SetLineColor(RGB_WHITE);
    sh->style[HDR_MARKERS].SetMarkerSize(CPlotView::m_mfFrame.iMarkerSize);
    sh->style[HDR_MARKERS].SetMarkerShade(FST_SOLID);
    sh->style[HDR_MARKERS].SetMarkerShape(FST_PLUSES);
    sh->gf = CPlotView::m_GridFormat;
    if (feet) { sh->gf.fEastInterval *= 0.3048; sh->gf.fVertInterval *= 0.3048; sh->gf.fTickInterval *= 0.3048; }
}

bool nta::create(const std::string &path, const std::string &styleFile, bool feet, std::string &error)
{
    int e = ixSEG.Create(path.c_str(), sizeof(styletyp), 0, NTA_NUMTREES, sizeof(SEGHDR));
    if (!e) e = ixSEG.AllocCache(32, TRUE);
    if (e) { error = std::string("Cannot create ") + path + ": " + ixSEG.Errstr(e); return false; }
    pixSEGHDR = (SEGHDR *)ixSEG.ExtraPtr();
    initHeader(pixSEGHDR, feet);
    haveOld = false;
    gradientFile = styleFile.empty() ? "" : styleFile + (islower((unsigned char)styleFile.back()) ? "c" : "C");
    if (!styleFile.empty() && !oldSEG.Open(styleFile.c_str(), CTRXFile::ReadOnly)) {
        if (*(WORD *)oldSEG.ExtraPtr() == NTA_VERSION && oldSEG.SizExtra() == sizeof(SEGHDR)) {
            memcpy(pixSEGHDR, oldSEG.ExtraPtr(), sizeof(SEGHDR));
            pixSEGHDR->style[HDR_FLOOR].SetSVGAvail(FALSE);
            haveOld = true;
            oldSEG.SetExact();
        }
        else oldSEG.Close(FALSE);
    }
    pixSEGHDR->numFlagNames = 0;
    ixSEG.MarkExtra();
    ixSEG.SetUnique();
    ixSEG.UseTree(NTA_PREFIXTREE);
    ixSEG.InitTree(sizeof(WORD), SRV_LEN_PREFIX, CTRXFile::KeyUnique);
    ixSEG.SetExact();
    ixSEG.UseTree(NTA_NOTETREE);
    ixSEG.InitTree(sizeof(NTA_NOTETREE_REC), TRX_MAX_KEYLEN, CTRXFile::KeyUnique);
    ixSEG.UseTree(NTA_LRUDTREE);
    ixSEG.InitTree(sizeof(NTA_LRUDTREE_REC), TRX_MAX_KEYLEN, CTRXFile::KeyExact);
    ixSEG.UseTree(NTA_SEGTREE);
    return true;
}

static void pascal_(BYTE *buf, const void *p, size_t n) { if (n > TRX_MAX_KEYLEN) n = TRX_MAX_KEYLEN; buf[0] = (BYTE)n; memcpy(buf + 1, p, n); }

void nta::segment(const std::string &path, int id)
{
    BYTE key[TRX_MAX_KEYLEN + 2];
    pascal_(key, path.data(), path.size());
    styletyp st;
    memset(&st, 0, sizeof(st));
    if (pixSEGHDR->style[HDR_BKGND].LineColor() == 0) st.SetLineColor(RGB_BLUEGREEN);
    if (haveOld && !oldSEG.Find(key)) {
        oldSEG.GetRec(&st, sizeof(st));
    }
    st.seg_id = (WORD)id;
    ixSEG.InsertKey(&st, key);
}
void nta::prefix(const std::string &name, int id)
{
    BYTE key[TRX_MAX_KEYLEN + 2];
    pascal_(key, name.data(), name.size());
    short rec = (short)id;
    ixSEG.UseTree(NTA_PREFIXTREE);
    ixSEG.InsertKey(&rec, key);
    ixSEG.UseTree(NTA_SEGTREE);
}

static std::map<int, std::string> flagKeys;
void nta::flagName(const std::string &name, int id)
{
    BYTE key[TRX_MAX_KEYLEN + 2];
    pascal_(key, name.data(), name.size());
    NTA_FLAGTREE_REC rec, old;
    rec.id = rec.iseq = (WORD)id;
    rec.color = RGB_WHITE;
    rec.seg_id = M_STYLEINIT;
    M_SETSHADE(rec.seg_id, CPlotView::m_mfPrint.bFlagSolid);
    if (haveOld) {
        oldSEG.UseTree(NTA_NOTETREE);
        if (!oldSEG.Find(key) && !oldSEG.GetRec(&old, sizeof(old))) { rec.seg_id = old.seg_id; rec.color = old.color; }
        oldSEG.UseTree(NTA_SEGTREE);
    }
    ixSEG.UseTree(NTA_NOTETREE);
    if (!ixSEG.InsertKey(&rec, key)) pixSEGHDR->numFlagNames++;
    ixSEG.UseTree(NTA_SEGTREE);
    flagKeys[id] = name;
}
void nta::symbol(int id, const char *s, unsigned color)   // ParseFlagSymbol(); the spec is already validated
{
    BYTE key[TRX_MAX_KEYLEN + 2];
    const std::string &name = flagKeys[id];
    pascal_(key, name.data(), name.size());
    NTA_FLAGTREE_REC rec;
    ixSEG.UseTree(NTA_NOTETREE);
    ixSEG.SetExact();
    if (!ixSEG.Find(key) && !ixSEG.GetRec(&rec, sizeof(rec))) {
        const char *p;
        UINT shade = CPlotView::m_mfPrint.bFlagSolid, shape = CPlotView::m_mfPrint.iFlagStyle;
        if (*s != '-' && (p = strchr("CSOT", *s))) shade = p - "CSOT" + 0 * 0, shade = *p == 'C' ? FST_CLEAR : *p == 'S' ? FST_SOLID : *p == 'O' ? FST_OPAQUE : FST_TRANSPARENT;
        if (*s) s++;
        if (*s && *s != '-') shape = *s == 'S' ? FST_SQUARES : *s == 'C' ? FST_CIRCLES : *s == 'T' ? FST_TRIANGLES : FST_PLUSES;
        if (*s) s++;
        M_SETSHADE(rec.seg_id, shade);
        M_SETSHAPE(rec.seg_id, shape);
        if (*s && *s != '-' && atoi(s) < M_SIZEMASK) M_SETSIZE(rec.seg_id, atoi(s));
        if (color != (unsigned)-1) rec.color = color;
        ixSEG.PutRec(&rec);
    }
    ixSEG.SetExact(FALSE);
    ixSEG.UseTree(NTA_SEGTREE);
}
static void annotate(long station, int seg, BYTE prefix, int kind, const void *p, size_t n)
{
    BYTE body[TRX_MAX_KEYLEN + 2], key[TRX_MAX_KEYLEN + 2];
    if (n > TRX_MAX_KEYLEN - 5) n = TRX_MAX_KEYLEN - 5;
    body[0] = prefix;
    memcpy(body + 1, &station, 4);
    memcpy(body + 5, p, n);
    pascal_(key, body, n + 5);
    NTA_NOTETREE_REC rec;
    memset(&rec, 0, sizeof(rec));
    rec.id = station;
    rec.seg_id = (WORD)(seg | (kind << M_NOTESHIFT));
    ixSEG.UseTree(NTA_NOTETREE);
    ixSEG.InsertKey(&rec, key);   // repeated notes and flags are ignored, as in Walls
    ixSEG.UseTree(NTA_SEGTREE);
}
void nta::note(long station, int seg, const char *text) { annotate(station, seg, NTA_CHAR_NOTEPREFIX, M_NOTES, text, strlen(text)); }
void nta::flag(long station, int seg, int id) { WORD w = (WORD)id; annotate(station, seg, NTA_CHAR_FLAGPREFIX, M_FLAGS, &w, 2); }
void nta::lrud(long station, const void *rec)
{
    BYTE key[8] = {3};   // Walls uses 3 of the 4 id bytes
    memcpy(key + 1, &station, 4);
    ixSEG.UseTree(NTA_LRUDTREE);
    ixSEG.InsertKey((void *)rec, key);
    ixSEG.UseTree(NTA_SEGTREE);
}
void nta::close()
{
    if (haveOld) oldSEG.Close(FALSE);
    haveOld = false;
    if (ixSEG.Opened()) ixSEG.Close();
    pixSEGHDR = NULL;
    flagKeys.clear();
}

// ---- review ----

static CSegListNode *selected;

static bool openWork(CDBFile &db, const char *ext, std::string &error)
{
    std::string p = workStem + ext;
    int e = db.Open(p.c_str(), CDBFile::ReadWrite);
    if (!e && !db.Cache()) e = db.AllocCache(NTV_BUFRECS * db.SizRec(), NTV_NUMBUFS, TRUE);
    if (e) error = std::string("Cannot open work file ") + ext + ": " + db.Errstr(e);
    return !e;
}

static bool initSegTree(std::string &error)   // CSegView::InitSegTree()
{
    pSV->m_StyleHdr = pixSEGHDR->style;
    UINT n = (UINT)ixSEG.NumRecs();
    pSV->m_pRoot = new CSegListNode[n + 1];   // [n]: parent of the root segment
    pSV->m_pSegments = pSV->m_pRoot;
    char buf[SRV_SIZ_SEGBUF + 2];
    styletyp st;
    int e = ixSEG.First();
    for (bool first = true; !e; e = ixSEG.Next(), first = false) {
        if (ixSEG.GetRec(&st, sizeof(st)) || ixSEG.GetKey(buf, sizeof(buf) - 1) || st.seg_id >= n) break;
        std::string path(buf + 1, (BYTE)buf[0]);
        size_t cut = path.rfind((char)SRV_SEG_DELIM);
        std::string name = cut == std::string::npos ? path : path.substr(cut + 1);
        std::string parent = cut == std::string::npos ? "" : path.substr(0, cut);
        CSegListNode *node = pSV->m_pSegments + st.seg_id;
        node->m_pSeg = (segnodptr)calloc(1, sizeof(segnod) + name.size());
        node->m_pSeg->style = st;
        strcpy(node->Name(), name.c_str());
        if (first) {
            node->m_pSeg->m_pTitle = CPrjDoc::m_pReviewNode->Title();
            node->m_pSeg->style.SetUsingOwn(TRUE);
            node->m_pParent = pSV->m_pSegments + n;
            node->m_Level = 1;
        }
        else {
            CSegListNode *p = pSV->m_pSegments;
            for (size_t i = 0; p && !parent.empty() && i != std::string::npos;) {   // GetSegParent()
                size_t j = parent.find((char)SRV_SEG_DELIM, i);
                std::string part = parent.substr(i, j == std::string::npos ? j : j - i);
                p = p->FirstChild();
                while (p && part != p->Name()) p = p->NextSibling();
                i = j == std::string::npos ? j : j + 1;
            }
            if (!p) break;
            node->SetBranchTitle();
            node->Attach(p, FALSE);
        }
        node->m_bOpen = FALSE;
        node->m_bFloating = node->m_pSeg->style.IsFloating();
    }
    if (e != CTRXFile::ErrEOF) { error = "The segment index is damaged"; return false; }
    pSV->m_pSegments[n].m_bVisible = TRUE;
    pSV->m_pSegments->SetStyleParents(NULL);
    pSV->m_pSegments->SetBranchVisibility();
    return true;
}

// ---- colors by depth, date and F-ratio: GetGradient() in graphics.cpp, the rest from compile.cpp and segview.cpp ----

static CGradient gradients[SEG_NUM_GRADIENTS];
static std::map<long, double> fRatios;   // traverse -> its value in the gradient

double CPrjDoc::GetFRatio()
{
    auto it = fRatios.find(pPLT->str_id);
    return it == fRatios.end() ? GRAD_VAL_NONSTRING : it->second;
}

static void initFRatios(const Result &res)
{
    auto value = [](double f, double uve, const std::string &status) {
        return status == "float" || status == "bridge" ? GRAD_VAL_FLOATING : status == "fixed" ? GRAD_VAL_FIXED : f >= 0 ? f : uve;
    };
    fRatios.clear();
    for (const Traverse &t : res.traverses) {
        double h = value(t.fH, t.uveH, t.statusH), v = value(t.fV, t.uveV, t.statusV);
        if (h >= 0) { if (v >= 0) h = (2 * h + v) / 3; }
        else if (v >= 0) h = v;
        fRatios[t.id] = __min(GRAD_VAL_MAXFRATIO, h);
    }
}

static bool loadGradients(const std::string &path)   // the MFC archive of a CObArray with three CGradient objects
{
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    CArchive ar(f);
    WORD count, tag, schema, len;
    ar >> count;
    bool ok = count == SEG_NUM_GRADIENTS;
    for (int i = 0; ok && i < SEG_NUM_GRADIENTS; i++) {
        ar >> tag;
        if (tag == 0xFFFF) {   // the class is described before its first object
            char name[32] = "";
            ar >> schema >> len;
            ok = schema == 1 && len == 9 && ar.Read(name, len) && !memcmp(name, "CGradient", 9);
        }
        else ok = (tag & 0x8000) != 0;
        // The number of pegs follows 44 bytes of other members; do not trust it blindly.
        long at = ftell(f);
        int pegs = -1;
        if (ok) ok = !fseek(f, at + 40, SEEK_SET) && fread(&pegs, 4, 1, f) == 1 && pegs >= 0 && pegs < 1000 && !fseek(f, at, SEEK_SET);
        if (ok) gradients[i].Serialize(ar);
        ok = ok && ar.ok;
    }
    fclose(f);
    return ok;
}

static void initGradients(const std::string &saved)
{
    if (!saved.empty() && loadGradients(saved)) return;
    if (!saved.empty() && !_access(saved.c_str(), 0)) log_.push_back({false, "The colors in " + saved + " could not be read; using the standard ones"});
    for (int i = 0; i < SEG_NUM_GRADIENTS; i++) gradients[i] = *std::unique_ptr<CGradient>(new CGradient);
    auto set = [](CGradient &g, COLORREF a, COLORREF b, CGradient::InterpolationMethod m) { g.SetStartPegColor(a); g.SetEndPegColor(b); g.SetInterpolationMethod(m); };
    set(gradients[0], RGB_BLUE, RGB_YELLOW, CGradient::HSLLongest);
    set(gradients[1], RGB_BLUE, RGB_RED, CGradient::HSLLongest);
    set(gradients[2], RGB_CYAN, RGB_RED, CGradient::Linear);
}

CGradient *GetGradient(int idx)
{
    CGradient &g = gradients[idx];
    if (g.StartValue() < g.EndValue()) return &g;
    double lo = DBL_MAX, hi = -DBL_MAX, lastZ = 0;   // CPrjDoc::GetValueRange()
    bool haveZ = false;
    const DWORD keep = dbNTP.Position();
    for (DWORD rec = idx == 2 ? pNTN->plt_id1 : 1; rec <= (idx == 2 ? (DWORD)pNTN->plt_id2 : dbNTP.NumRecs()) && !dbNTP.Go(rec); rec++) {
        if (!pPLT->end_id || (idx && !pPLT->vec_id)) { haveZ = false; continue; }
        double v;
        if (idx == 0) {
            const double z = (lastZ + pPLT->xyz[2]) / 2;
            const bool use = haveZ && pPLT->vec_id;
            lastZ = pPLT->xyz[2];
            haveZ = true;
            if (!use) continue;
            v = z;
        }
        else if (idx == 1) {
            v = trx_DateToJul(pPLT->date);
            if (v <= TRX_EMPTY_DATE) continue;
        }
        else v = pPLT->str_id ? CPrjDoc::GetFRatio() : GRAD_VAL_NONSTRING;
        lo = __min(lo, v);
        hi = __max(hi, v);
    }
    dbNTP.Go(keep);
    if (idx == 2) {   // CPrjDoc::InitGradValues()
        g.m_fStartValue = -3.0;
        g.m_fEndValue = __max(3.0, hi);
        for (int i = g.GetPegCount(); i;) g.RemovePeg(--i);
        g.AddPeg(RGB_YELLOW, g.PosFromValue(-1.0));
        g.AddPeg(RGB_WHITE, g.PosFromValue(0.0));
    }
    else {
        if (lo > hi) lo = hi = idx ? TRX_EMPTY_DATE : 0;
        if (lo == hi) { lo -= idx ? 0 : 10; hi += idx ? 15 : 10; }
        g.m_fStartValue = lo;
        g.m_fEndValue = hi;
    }
    return &g;
}

bool review::setGradient(int by, GradientRange &r)
{
    for (int i = 0; i < (int)ixSEG.NumRecs(); i++) {
        styletyp &st = pSV->m_pSegments[i].m_pSeg->style;
        st.lineidx = (BYTE)((st.lineidx & ~SEG_MSK_GRADIDX) | (by << SEG_SHF_GRADIDX));
    }
    CGradient *g = GetGradient(by - 1);
    auto value = [&](double v) { char buf[16]; if (by != 2) { sprintf(buf, "%.2f", v); return std::string(buf); } return v <= TRX_EMPTY_DATE ? std::string() : std::string(trx_JulToDateStr((int)v, buf)); };
    auto color = [&](COLORREF c) { char buf[8]; sprintf(buf, "%02X%02X%02X", GetRValue(c), GetGValue(c), GetBValue(c)); return std::string(buf); };
    r.from = value(g->StartValue());
    r.to = value(g->EndValue());
    r.fromColor = color(g->ColorFromPosition(0));
    r.toColor = color(g->ColorFromPosition(1));
    return by != 2 || !r.from.empty();
}

// ---- profile views in SVG ----

static double sinP, cosP;
void profileCoords(double *xyz)   // TransAx(), TransAy()
{
    xyz[0] = xyz[0] * cosP - xyz[1] * sinP;
    xyz[1] = xyz[2];
}
bool profileLrud(const NTA_LRUDTREE_REC &r, const double *xy, SHP_TYP_LRUD *l)
{
    auto has = [](float d) { return d != LRUD_BLANK && d != LRUD_BLANK_NEG; };
    const bool up = has(r.dim[2]), down = has(r.dim[3]);
    l->flags = 0;
    l->xyFr[0] = l->xyTo[0] = xy[0];
    l->xyFr[1] = l->xyTo[1] = xy[1];
    if (r.dim[0] == LRUD_BLANK_NEG) {   // a wall shot
        if (has(r.dim[1]) && has(r.az)) l->xyTo[0] += r.dim[1] * (sin(r.az * U_DEGREES) * cosP - cos(r.az * U_DEGREES) * sinP);
        l->xyTo[1] += (up ? r.dim[2] : 0) - (down ? r.dim[3] : 0);
    }
    else {
        if (up) l->xyFr[1] += r.dim[2];
        if (down) l->xyTo[1] -= r.dim[3];
    }
    return l->xyFr[0] != l->xyTo[0] || l->xyFr[1] != l->xyTo[1];
}

static void initSegStats()   // CSegView::InitSegStats()
{
    int max_id = (int)ixSEG.NumRecs();
    for (int i = 0; i < max_id; i++) {
        segnodptr s = pSV->m_pSegments[i].m_pSeg;
        s->m_fTtLength = s->m_fHzLength = s->m_fVtLength = 0.0;
        s->m_nNumVecs = 0;
        s->m_fHigh = -DBL_MAX;
        s->m_fLow = DBL_MAX;
    }
    auto range = [](segnodptr s, UINT rec, double *xyz) {
        if (xyz[2] > s->m_fHigh) { s->m_fHigh = xyz[2]; s->m_idHigh = rec; }
        if (xyz[2] < s->m_fLow) { s->m_fLow = xyz[2]; s->m_idLow = rec; }
    };
    int lastseg = -2, lastid = 0;
    double xyz[3];
    for (UINT rec = (UINT)pNTN->plt_id1; rec <= (UINT)pNTN->plt_id2; rec++) {
        if (dbNTP.Go(rec)) break;
        if (pPLT->vec_id && pPLT->seg_id < max_id) {
            segnodptr s = pSV->m_pSegments[pPLT->seg_id].m_pSeg;
            s->m_nNumVecs++;
            if (lastid && pPLT->end_id) {
                double a = pPLT->xyz[0] - xyz[0], b = pPLT->xyz[1] - xyz[1], c = pPLT->xyz[2] - xyz[2];
                s->m_fHzLength += sqrt(a * a + b * b);
                s->m_fVtLength += fabs(c);
                s->m_fTtLength += sqrt(a * a + b * b + c * c);
            }
            if (lastseg != pPLT->seg_id) {
                if (lastid) range(s, rec - 1, xyz);
                lastseg = pPLT->seg_id;
            }
            if (pPLT->end_id) range(s, rec, pPLT->xyz);
        }
        else lastseg = -1;
        if ((lastid = pPLT->end_id)) memcpy(xyz, pPLT->xyz, sizeof(xyz));
    }
}

bool review::open(const std::string &stem, const Project &prj, const Node &branch, int component, const Result &res, std::string &error)
{
    workStem = stem;
    log_.clear();
    buildNodes(prj, branch);
    CPrjDoc::m_ReviewScale = (branch.flags & FLG_FEETUNITS) ? 1.0 / 0.3048 : 1.0;
    int e;
    if ((e = dbNTV.Open((stem + ".NTV").c_str()))) { error = std::string("Cannot open work file .NTV: ") + dbNTV.Errstr(e); return false; }
    if (!openWork(dbNTN, ".NTN", error) || !openWork(dbNTP, ".NTP", error)) return false;
    pVEC = (vectyp *)dbNTV.RecPtr();
    pNTN = (nettyp *)dbNTN.RecPtr();
    pPLT = (plttyp *)dbNTP.RecPtr();
    if ((e = ixSEG.Open((stem + ".NTA").c_str(), CTRXFile::ReadWrite))) { error = std::string("Cannot open .NTA: ") + ixSEG.Errstr(e); return false; }
    if (!ixSEG.Cache()) ixSEG.AllocCache(32, TRUE);
    pixSEGHDR = (SEGHDR *)ixSEG.ExtraPtr();
    ixSEG.SetExact();
    ixSEG.UseTree(NTA_PREFIXTREE); ixSEG.SetExact();
    ixSEG.UseTree(NTA_LRUDTREE); ixSEG.SetExact();
    ixSEG.UseTree(NTA_SEGTREE);

    if (component < 1 || dbNTN.Go(component) || pNTN->flag == NET_SURVEY_FLAG) { error = "There is no component " + std::to_string(component); return false; }
    if (!initSegTree(error)) return false;
    initSegStats();
    initFRatios(res);
    initGradients(gradientFile);
    CSegView::GetPrefixRecs();
    selected = pSV->m_pSegments;

    if (CPrjDoc::m_pReviewNode->IsProcessingSVG()) theDoc.ProcessSVG();   // passage outlines of an attached SVG
    if (pixSEGHDR->style[HDR_FLOOR].IsSVGAvail()) pixSEGHDR->style[HDR_FLOOR].SetSVGUseIfAvail(TRUE);
    return true;
}

void review::close()
{
    free(CSegView::pPrefixRecs);
    CSegView::pPrefixRecs = NULL;
    delete[] pSV->m_pRoot;
    pSV->m_pRoot = pSV->m_pSegments = NULL;
    if (ixSEG.Opened()) ixSEG.Close();
    dbNTP.Close();
    dbNTN.Close();
    dbNTV.Close();
    remove((workStem + ".NTW").c_str());
    remove((workStem + ".NAM").c_str());
}

static std::string plainName(CSegListNode *n)
{
    std::string s = n->Name();
    if (!s.empty()) s[0] &= 0x7F;
    return s;
}
static std::string segPath(CSegListNode *n)
{
    std::string s;
    for (; n && n->m_pSeg; n = n->Parent()) {
        std::string name = plainName(n);
        if (!name.empty()) s = s.empty() ? name : name + "/" + s;
    }
    return s;
}

static void countNotes(CSegListNode *node, unsigned &notes, unsigned &flags)   // CSegView::CountNotes(), whole branch
{
    static std::vector<bool> inComponent;
    static int forRec = -1;
    if (forRec != (int)dbNTN.Position()) {
        forRec = (int)dbNTN.Position();
        inComponent.assign(dbNTV.MaxID() + 1, false);
        for (DWORD r = pNTN->plt_id1; r <= pNTN->plt_id2 && !dbNTP.Go(r); r++) inComponent[pPLT->end_id] = true;
    }
    NTA_NOTETREE_REC rec;
    ixSEG.UseTree(NTA_NOTETREE);
    if (ixSEG.NumRecs() && !ixSEG.First()) do {
        ixSEG.GetRec(&rec, sizeof(rec));
        if (M_ISFLAGNAME(rec.seg_id) || rec.id >= inComponent.size() || !inComponent[rec.id]) continue;
        CSegListNode *p = pSV->m_pSegments + (rec.seg_id & M_SEGMASK);
        while (p && p != node) p = p->Parent();
        if (!p) continue;
        if (M_ISNOTE(rec.seg_id)) notes++;
        else flags++;
    } while (!ixSEG.Next());
    ixSEG.UseTree(NTA_SEGTREE);
}

static void branchStats(CSegListNode *node, SEGSTATS &st)   // CSegView::GetSegStats()
{
    memset(&st, 0, sizeof(st));
    st.highpoint = -DBL_MAX;
    st.lowpoint = DBL_MAX;
    node->AddSegStats(&st, FALSE);
    countNotes(node, st.numnotes, st.numflags);
    strcpy(st.refstation, "Ref: ");
    CPrjDoc::GetNetNameOfOrigin(st.refstation + 5);
    int comps = 0;
    DWORD here = dbNTN.Position();
    for (DWORD r = 1; !dbNTN.Go(r) && pNTN->flag != NET_SURVEY_FLAG; r++) comps++;
    dbNTN.Go(here);
    sprintf(st.component, "Component %u of %d", (UINT)here, comps);
    if (st.numvecs) {
        if (!dbNTP.Go(st.idlow)) GetStrFromFld(st.lowstation, pPLT->name, NET_SIZNAME);
        if (!dbNTP.Go(st.idhigh)) GetStrFromFld(st.highstation, pPLT->name, NET_SIZNAME);
    }
}

static void addSegments(CSegListNode *n, int depth, std::vector<review::SegmentStats> &out)
{
    SEGSTATS st;
    branchStats(n, st);
    review::SegmentStats s;
    s.path = segPath(n);
    s.title = n->TitlePtr() ? n->TitlePtr() : plainName(n);
    s.depth = depth;
    s.vectors = st.numvecs;
    s.notes = st.numnotes;
    s.flags = st.numflags;
    s.length = st.ttlength;
    s.horizontal = st.hzlength;
    s.vertical = st.vtlength;
    if (st.numvecs) { s.high = st.highpoint; s.low = st.lowpoint; s.highStation = st.highstation; s.lowStation = st.lowstation; }
    out.push_back(s);
    for (CSegListNode *k = n->FirstChild(); k; k = k->NextSibling()) addSegments(k, depth + 1, out);
}
std::vector<review::SegmentStats> review::segments()
{
    std::vector<SegmentStats> out;
    addSegments(pSV->m_pSegments, 0, out);
    return out;
}

bool review::selectSegment(const std::string &key)
{
    UINT n = (UINT)ixSEG.NumRecs();
    for (UINT i = 0; i < n; i++)
        if (!strcasecmp(segPath(pSV->m_pSegments + i).c_str(), key.c_str())) { selected = pSV->m_pSegments + i; return true; }
    for (UINT i = 0; i < n; i++) {
        CSegListNode *s = pSV->m_pSegments + i;
        if (s->TitlePtr() && !strcasecmp(s->TitlePtr(), key.c_str())) { selected = s; return true; }
    }
    return false;
}

void review::setColor(const std::string &what, unsigned rgb)
{
    static const struct { const char *name; int hdr; } hdr[] = {
        {"background", HDR_BKGND}, {"labels", HDR_LABELS}, {"markers", HDR_MARKERS}, {"notes", HDR_NOTES},
        {"floor", HDR_FLOOR}, {"grid", HDR_GRIDLINES}, {"outlines", HDR_OUTLINES}};
    for (auto &h : hdr) if (what == h.name) { pixSEGHDR->style[h.hdr].SetLineColor(rgb); return; }
    CSegListNode *keep = selected, *s = pSV->m_pSegments;
    if (what != "vectors") {
        if (!selectSegment(what)) { log_.push_back({true, "No map element or segment named " + what}); return; }
        s = selected;
        selected = keep;
    }
    s->m_pSeg->style.SetUsingOwn(TRUE);
    s->m_pSeg->style.SetLineColor(rgb);
    pSV->m_pSegments->SetStyleParents(NULL);
}

static bool good(size_t from)
{
    for (; from < log_.size(); from++) if (log_[from].error) return false;
    return true;
}

bool review::exportShp(const std::string &dir, const std::string &base, unsigned flags)
{
    CExpavDlg dlg;
    size_t from = log_.size();
    return pSV->ExportSHP(&dlg, dir.c_str(), base.c_str(), selected, flags) && good(from);
}

bool review::exportWrl(const std::string &path, const std::string &title, unsigned flags, unsigned cells, double scale)
{
    size_t from = log_.size();
    pSV->FlagVisible(selected);
    BOOL ok = pSV->ExportWRL(path.c_str(), (LPSTR)title.c_str(), flags, cells, (float)scale);
    pSV->UnFlagVisible(selected);
    return ok && good(from);
}

static int defaultView(const Node *n)   // CPrjListNode::InheritedView()
{
    unsigned v = (n->flags >> 16) & 7;
    if (n->parent && !v) return defaultView(n->parent);
    return n->parent ? (int)v - 1 : (int)v;
}

static void dfltFrame(double frameW, double frameH, double &view, double &width, double *mid, bool profile = false)   // GetDfltScale()
{
    double xrng = pNTN->xyzmax[0] - pNTN->xyzmin[0], yrng = pNTN->xyzmax[1] - pNTN->xyzmin[1];
    for (int i = 0; i < 3; i++) mid[i] = pNTN->xyzmin[i] + (pNTN->xyzmax[i] - pNTN->xyzmin[i]) / 2;
    if (view < 0) {
        switch (defaultView((const Node *)CPrjDoc::m_pReviewNode->m_node)) {
        case 1: view = (xrng < yrng) ? 270 : 0; break;
        case 2: view = 0; break;
        case 3: view = 90; break;
        case 4: view = 270; break;
        default: view = (xrng < yrng) ? 90 : 0;
        }
    }
    if (width > 0) return;
    double s = fabs(sin(view * U_DEGREES)), c = fabs(cos(view * U_DEGREES));
    double w = xrng * c + yrng * s, h = profile ? pNTN->xyzmax[2] - pNTN->xyzmin[2] : xrng * s + yrng * c;
    if (w < 1.0) w = 1.0;   // a single vertical shot
    width = w * 1.1;
    if (h && h * 1.1 * frameW / frameH > width) width = h * 1.1 * frameW / frameH;
}

static COLORREF safeColor(COLORREF clr)   // CSegView::SafeColor()
{
    if (clr == CSegView::BackColor()) clr = clr != RGB_BLACK ? RGB_BLACK : RGB_WHITE;
    return clr;
}

bool review::exportSvg(const SvgOptions &o, SvgResult &r)   // CSegView::OnSvgExport() and CExpSvgDlg
{
    size_t from = log_.size();
    double view = o.view, width = o.width, mid[3];
    dfltFrame(o.frameW, o.frameH, view, width, mid, o.profile);
    if (o.profile) {
        sinP = sin(view * U_DEGREES);
        cosP = cos(view * U_DEGREES);
        profileCoords(mid);
    }
    if (o.haveCenter) { mid[0] = o.centerE; mid[1] = o.centerN; }

    SVG_VIEWFORMAT svg;
    memset(&svg, 0, sizeof(svg));
    svg.backColor = CSegView::BackColor();
    svg.passageColor = CSegView::FloorColor();
    svg.lrudColor = pSV->LrudColor();
    svg.noteColor = safeColor(CSegView::NoteColor());
    svg.markerColor = safeColor(CSegView::MarkerColor());
    svg.labelColor = safeColor(CSegView::LabelColor());
    svg.gridColor = CSegView::m_StyleHdr[HDR_GRIDLINES].LineColor();
    svg.vectorColor = pSV->m_pSegments->LineColor();
    svg.noteSize = (float)(o.notePt * 10);
    svg.labelSize = (float)(o.labelPt * 10);
    svg.titleSize = (float)(o.titlePt * 10);
    svg.offLabelX = (float)CPlotView::m_mfPrint.iOffLabelX;
    svg.offLabelY = (float)CPlotView::m_mfPrint.iOffLabelY;
    svg.frameThick = (float)CPlotView::m_mfPrint.iFrameThick;
    svg.fMaxDiff = svg.fMaxDiff2 = -1.0f;
    svg.view = o.profile ? 0 : view;
    svg.width = o.frameW * 72.0;
    svg.height = o.frameH * 72.0;
    svg.scale = svg.width / width;
    svg.centerEast = mid[0];
    svg.centerNorth = mid[1];
    svg.gridint = LEN_INVSCALE(o.grid);
    svg.gridsub = o.gridSub;
    std::string title = o.title.empty() ? CPrjDoc::m_pReviewNode->Title() : o.title;
    svg.title = title.c_str();
    svg.svgpath = o.out.c_str();
    svg.mrgpath = o.merge.c_str();
    svg.mrgpath2 = o.merge2.c_str();
    svg.flags = o.flags | SVG_FEET * LEN_ISFEET();
    if (!_access(o.out.c_str(), 0)) svg.flags |= SVG_EXISTS;
    CSvgAdv::LoadAdvParams(&svg.advParams, !o.merge.empty());
    svg.advParams.decimals = (WORD)o.decimals;
    if (o.lruds) svg.advParams.uFlags |= SVG_ADV_LRUDBARS;

    overwriteOk = o.overwrite;
    CExpSvgDlg dlg;
    bProfile = o.profile;
    walls_profile = o.profile ? view : -1;
    int e = pSV->ExportSVG(&dlg, &svg);
    bProfile = FALSE;
    walls_profile = -1;
    overwriteOk = false;
    r.view = view;
    r.width = width;
    r.height = width * o.frameH / o.frameW;
    r.centerE = mid[0];
    r.centerN = mid[1];
    r.maxShift = svg.fMaxDiff;
    r.maxShift2 = svg.fMaxDiff2;
    r.shiftAt = std::string(svg.max_diff_idstr, strnlen(svg.max_diff_idstr, SIZ_DIFF_IDSTR));
    r.shiftAt2 = std::string(svg.max_diff_idstr2, strnlen(svg.max_diff_idstr2, SIZ_DIFF_IDSTR));
    return !e && good(from);
}

std::string review::vectorList(unsigned flags, unsigned decimals)
{
    SEGSTATS st;
    branchStats(selected, st);
    if (!st.numvecs) st.highpoint = st.lowpoint = 0;
    if (flags & LFLG_GROUPBYLOC) {
        double view = -1, width = 0, mid[3];
        dfltFrame(9.5, 7.5, view, width, mid);
        memset(&listFrame, 0, sizeof(listFrame));
        listFrame.fPanelWidth = width;
        listFrame.fCenterEast = mid[0]; listFrame.fCenterNorth = mid[1]; listFrame.fCenterUp = mid[2];
        listFrame.fPanelView = view;
        listFrame.fFrameWidth = 9.5; listFrame.fFrameHeight = 7.5;
    }
    pSV->WriteVectorList(&st, "", selected, (int)flags, decimals);
    return CFileBuffer::text();
}

// ---- SEF export, SEF and Compass import ----

bool review::exportSef(const Project &prj, const Node &branch, const std::string &path, unsigned flags, SefResult &r)
{
    size_t from = log_.size();
    if (!loadMagModel()) { log_.push_back({true, "Cannot load the geomagnetic model"}); return false; }
    std::string work = path;
    size_t dot = work.rfind('.');
    if (dot != std::string::npos && work.find('/', dot) == std::string::npos) work.resize(dot);
    workStem = work + "_speleokit";   // temporary prefix index
    CPrjListNode *node = buildNodes(prj, branch);
    int e = theDoc.ExportSEF(node, path.c_str(), flags);
    for (size_t i = from; i < log_.size(); i++) {   // the totals are only available in the closing message
        const char *p = strstr(log_[i].text.c_str(), "Files processed:");
        if (p) sscanf(p, "Files processed: %u Fixed Pts: %u Vectors: %u Total corrected vector length: %lf", &r.files, &r.fixed, &r.vectors, &r.length);
        if ((p = strstr(log_[i].text.c_str(), "longest prefixed name has"))) sscanf(p, "longest prefixed name has %d", &r.longestName);
    }
    return !e && good(from);
}

struct IMPORT_PARAMS { float fVersion; UINT flags; char torepl[6], repl[6]; };   // as in ImpSefDlg.cpp and ImpCssDlg.cpp
static IMPORT_PARAMS importParams;
static int PASCAL importCB(int, LPVOID p) { *(IMPORT_PARAMS **)p = &importParams; return TRUE; }

bool review::importSef(const std::string &sef, const std::string &wpj, unsigned flags)
{
    importParams = {4.0f, flags, "#:,; ", "~|`^@"};
    std::string a = sef, b = wpj;
    int e = sefimp_Import(&a[0], &b[0], importCB);
    LPCSTR msg = "";
    int line = e ? sefimp_ErrMsg(&msg, e) : 0;
    if (e) log_.push_back({true, (line > 0 ? "line " + std::to_string(line) + ": " : std::string()) + msg});
    return !e;
}
bool review::importCompass(const std::string &in, const std::string &wpj, unsigned flags)
{
    importParams = {2.0f, flags, "#:,;", "~|`^"};
    std::string a = in, b = wpj;
    int e = css_Import(&a[0], &b[0], importCB);
    LPCSTR msg = "", path = "";
    int line = e ? css_ErrMsg(&path, &msg, e) : 0;
    if (e) log_.push_back({true, (path && *path ? std::string(path) + ": " : std::string()) + (line > 0 ? "line " + std::to_string(line) + ": " : "") + msg});
    return !e;
}
