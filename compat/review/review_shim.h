/* Replaces walls.h, prjdoc.h, segview.h, compile.h ... for the review-side sources of Walls that are compiled
   unmodified: expshp.cpp, expwrl.cpp, expsef.cpp, lrudshp.cpp, hull2d.cpp, seglist.cpp and getRayPoints() of
   plotlrud.cpp. Those files read the open work files through a few globals and view classes; here the views are
   plain data (no windows) and every message box is recorded instead of shown. Filled in by src/review.cpp. */
#ifndef REVIEW_SHIM_H
#define REVIEW_SHIM_H
#define __AFXSTR_H__
#include "windows.h"
const char *walls_string(UINT id);   /* the STRINGTABLE of Walls.rc */
#include "../mfc/stdafx.h"   /* CString */
#include <math.h>
#include <float.h>
#include <trx_file.h>
#include "dbfile.h"
#include "trxfile.h"
#include "ntfile.h"
#include "netlib.h"
#include "wall_srv.h"
#include "wallmag.h"
#include "prjref.h"
#include "colors.h"
#include "resource.h"

#define HIERLB_H
#define __PRJFONT_H
#define __WALLS_H
#define VERIFY(x) ((void)(x))
#define VISTA_INC_
#define __min(a, b) ((a) < (b) ? (a) : (b))
#define __max(a, b) ((a) > (b) ? (a) : (b))
#define PI 3.141592653589793
#define PI2 (PI / 2.0)
#define U_DEGREES (PI / 180.0)
#define afx_msg
#define DECLARE_DYNAMIC(c)
#define DECLARE_DYNCREATE(c)
#define DECLARE_MESSAGE_MAP()
#define SEM_NOOPENFILEERRORBOX 0
#define PS_SOLID 0
#define _strtime walls_strtime
#define TRY if (1)
#define CATCH(type, e) else for (type *e = 0; e;)
#define END_CATCH
#define END_TRY
typedef void *HPEN, *HBRUSH;
class CDC;
inline HPEN CreatePen(int, int, COLORREF) { return 0; }
typedef void *LPDRAWITEMSTRUCT;
typedef unsigned LINENO;
typedef LPVOID *PPVOID;
inline void BeginWaitCursor() {}
inline void EndWaitCursor() {}
inline UINT SetErrorMode(UINT) { return 0; }

/* ---- messages ---- */
enum { MB_OK = 0, MB_OKCANCEL = 1, MB_YESNO = 4, MB_ICONEXCLAMATION = 0x30, MB_ICONINFORMATION = 0x40, MB_ICONASTERISK = 0x40 };
enum { IDOK = 1, IDCANCEL = 2, IDYES = 6, IDNO = 7 };
int walls_message(UINT type, const char *text);  /* records; answers OK/NO, or OK to overwrite questions when forced */
int CMsgBox(UINT type, const char *format, ...);
int CMsgBox(UINT type, UINT id, ...);
#undef AfxMessageBox
#define AfxMessageBox(x) walls_AfxMessageBox(x)
int walls_AfxMessageBox(UINT id);
inline int walls_AfxMessageBox(const char *text) { return walls_message(0, text); }

/* ---- former DLLs, now linked in ---- */
HINSTANCE LoadLibrary(const char *name);
void *GetProcAddress(HINSTANCE lib, const char *name);
inline void FreeLibrary(HINSTANCE) {}

/* ---- stand-ins for MFC and application classes ---- */
class CDialog {};
class CFileException {};
class CFile {
public:
    enum { modeCreate = 1, modeReadWrite = 2, shareExclusive = 4 };
};
class CFileBuffer : public CFile {   /* keeps the text; review.cpp decides where it goes */
public:
    CFileBuffer(UINT) { text().clear(); }
    static std::string &text();
    BOOL OpenFail(const char *, UINT) { return FALSE; }
    void Write(const void *p, UINT n) { text().append((const char *)p, n); }
    void CDECL WriteArgv(const char *format, ...);
    void CDECL WriteArgv(UINT idFormat, ...);
    void WriteLn() { Write("\r\n", 2); }
    void Close() {}
    void Abort() {}
    void ReportException(const char *, CFileException *, BOOL, UINT) {}
};
enum { AFX_IDP_FAILED_TO_SAVE_DOC };
struct CWallsApp { void OpenDocumentFile(const char *) {} };
CWallsApp *AfxGetApp();
struct PRJFONT { int PointSize; };
struct CPoint { int x, y; };
typedef void *CView_;
class CDocument {};
struct CView { CDocument *GetDocument() { return 0; } };

class CHierListNode {
public:
    int m_Level;
    BOOL m_bOpen, m_bFloating;
    CHierListNode *m_pParent, *m_pFirstChild, *m_pNextSibling;
    CHierListNode() : m_Level(0), m_bOpen(0), m_bFloating(0), m_pParent(0), m_pFirstChild(0), m_pNextSibling(0) {}
    virtual ~CHierListNode() {}
    CHierListNode *Parent() { return m_pParent; }
    CHierListNode *FirstChild() { return m_pFirstChild; }
    CHierListNode *NextSibling() { return m_pNextSibling; }
    BOOL IsFloating() { return m_bFloating; }
    BOOL IsOpen() { return m_bOpen; }
    int Level() { return m_Level; }
    virtual int Compare(CHierListNode *) { return -1; }
    int Attach(CHierListNode *pPrev, BOOL bIsSibling = FALSE);
};
struct CListBoxExDrawStruct;
class CHierListBox {   /* only so that the original seghier.h compiles */
public:
    struct Res { int BitmapHeight() { return 0; } } *m_pResources;
    int GetCurSel() { return -1; }
    LPVOID GetItemData(int) { return 0; }
    CView *GetParent() { return 0; }
    virtual void DrawItemEx(CListBoxExDrawStruct &) {}
    virtual void OpenNode(CHierListNode *, int) {}
    virtual ~CHierListBox() {}
};
class CPrjListNode;
class CSegView;
class CPlotView;
#define WALLS_LINEDOC
#include "seghier.h"

enum {   /* prjhier.h */
    FLG_DEFINESEG = 1, FLG_FEETUNITS = 2, FLG_DATEUNCHK = 1 << 5, FLG_DATECHK = 1 << 6, FLG_GRIDUNCHK = 1 << 7,
    FLG_GRIDCHK = 1 << 8, FLG_SURVEYNOT = 1 << 13, FLG_SVG_PROCESS = 1 << 19,
    FLG_DATEMASK = FLG_DATEUNCHK + FLG_DATECHK, FLG_GRIDMASK = FLG_GRIDCHK + FLG_GRIDUNCHK
};
class CPrjListNode : public CHierListNode {
public:
    const void *m_node;      /* the Node this one was made from */
    BOOL m_bLeaf;
    DWORD m_dwFileChk;       /* nonzero if the node has survey data */
    UINT m_uFlags;
    BOOL m_bGrid, m_bDate;
    CString m_Title, m_Name, m_Base, m_Options, m_File;
    PRJREF *m_pRef;          /* assigned (inherited) reference */
    BOOL InheritedState(UINT mask) { return mask == FLG_GRIDMASK ? m_bGrid : mask == FLG_DATEMASK ? m_bDate : FALSE; }
    PRJREF *GetAssignedRef() { return m_pRef; }
    CPrjListNode *Parent() { return (CPrjListNode *)m_pParent; }
    CPrjListNode *FirstChild() { return (CPrjListNode *)m_pFirstChild; }
    CPrjListNode *NextSibling() { return (CPrjListNode *)m_pNextSibling; }
    char *Title() { return (char *)(LPCSTR)m_Title; }
    char *Name() { return (char *)(LPCSTR)m_Name; }
    char *BaseName() { return (char *)(LPCSTR)m_Base; }
    char *Options() { return (char *)(LPCSTR)m_Options; }
    BOOL OptionsEmpty() { return m_Options.IsEmpty(); }
    BOOL IsLeaf() { return m_bLeaf; }
    BOOL IsOther() { return (m_uFlags & FLG_SURVEYNOT) != 0; }
    BOOL IsProcessingSVG() { return (m_uFlags & FLG_SVG_PROCESS) != 0; }
    CPrjListNode *FindName(const char *pName);
    CPrjListNode *FindFirstSVG(CPrjListNode *pFirst = NULL);
};

#define LEN_SCALE(m) (CPrjDoc::m_ReviewScale * (m))
#define LEN_INVSCALE(f) ((f) / CPrjDoc::m_ReviewScale)
#define LEN_ISFEET() (CPrjDoc::m_ReviewScale > 1.0)
#define LEN_UNITSTR() (CPrjDoc::UnitStr())
class CPrjDoc {
public:
    enum { SAVEBUFSIZ = 0x400 };
    enum { TYP_NTV, TYP_NTN, TYP_NTP, TYP_NTS, TYP_NTA, TYP_NAM, TYP_TMP, TYP_LST, TYP_3D, TYP_WMF, TYP_SEF, TYP_LOG,
           TYP_2D, TYP_NTW, TYP_NTAC, TYP_COUNT };
    static CPrjListNode *m_pReviewNode, *m_pErrorNode;
    static CPrjDoc *m_pLogDoc;
    static double m_ReviewScale;
    static LINENO m_nLineStart;
    static int m_nCharStart;
    FILE *m_fplog;
    CPrjListNode *m_pNodeLog;
    CPrjDoc() : m_fplog(0), m_pNodeLog(0) {}
    int log_write(LPCSTR text);
    void InitLogPath(CPrjListNode *) {}
    LPCSTR LogPath() { return ""; }
    void LaunchFile(CPrjListNode *, int) {}
    char *WorkPath(CPrjListNode *node, int typ);
    char *SurveyPath(CPrjListNode *node) { return (char *)(LPCSTR)node->m_File; }
    int ExportBranch(CPrjListNode *pNode);
    int ExportSEF(CPrjListNode *pNode, const char *pathname, UINT flags);
    void ProcessSVG();
    static const char *UnitStr() { return m_ReviewScale > 1.0 ? "ft" : "m"; }
    static double GetFRatio();
    static void InitViewFormat(VIEWFORMAT *pVF);
    static LPCSTR GetDatumStr(char *buf, CPrjListNode *node);
    static char *GetNetNameOfOrigin(char *name);
};
class CMainFrame {
public:
    static void PutRef(PRJREF *pr);
    static void ConvertUTM2LL(double *xy);
    static void CloseLineDoc(LPCSTR, BOOL) {}
};
class CPlotView {
public:
    static MAPFORMAT m_mfFrame, m_mfPrint;
    static GRIDFORMAT m_GridFormat;
    BOOL m_bProfile;
    void ClearTracker() {}
};
class CPageView; class CTraView;

#include "wall_shp.h"
#include "wall_wrl.h"
class CCompView { public: static NTW_HEADER m_NTWhdr; static POINT *m_pNTWpnt; static NTW_POLYGON *m_pNTWply; };

class CExpavDlg : public CDialog { public: void StatusMsg(int) {} };
class CExpSvgDlg : public CDialog { public: void StatusMsg(char *) {} };
class CSvgAdv { public: static void LoadAdvParams(SVG_ADV_PARAMS *adv, BOOL merging); };
class CSvgProcDlg : public CDialog {
public:
    LPFN_SVG_EXPORT m_pfnExp; LPFN_ERRMSG m_pfnErr; LPFN_EXPORT_CB m_pfnCB;
    CSvgProcDlg(LPFN_SVG_EXPORT exp, LPFN_ERRMSG err, LPFN_EXPORT_CB cb) : m_pfnExp(exp), m_pfnErr(err), m_pfnCB(cb) {}
    void StatusMsg(char *) {}
    int DoModal();
};
typedef struct { BYTE rgbtBlue, rgbtGreen, rgbtRed; } RGBTRIPLE;
#include "gradient.h"
CGradient *GetGradient(int idx);   /* 0 depth, 1 date, 2 F-ratio */

struct SEGSTATS {   /* statdlg.h */
    double highpoint, lowpoint, hzlength, vtlength, ttlength, exlength;
    UINT numvecs, numnotes, numflags, idlow, idhigh;
    char lowstation[NET_SIZNAME + 2], highstation[NET_SIZNAME + 2], refstation[NET_SIZNAME + 8], component[30], title[128 + 6];
};
enum { LFLG_VECTOR = 1, LFLG_NOTEONLY = 2, LFLG_GROUPBYFLAG = 4, LFLG_GROUPBYLOC = 8, LFLG_LATLONG = 32 };   /* listdlg.h */

class CSegView {
public:
    enum { PS_SOLID_IDX, PS_HEAVY_IDX, PS_DASH_IDX, PS_DOT_IDX, PS_DASHDOT_IDX, PS_DASHDOTDOT_IDX, PS_NULL_IDX };
    static DWORD *pPrefixRecs, *pFlagNamePos, *pFlagNameSeq;
    static styletyp *m_StyleHdr;
    static int m_PenStyle[SEG_NUM_PENSTYLES];
    CSegListNode *m_pRoot, *m_pSegments;

    static void GetPrefixRecs();
    static UINT GetPrefix(char *sprefix, UINT pfx, BOOL bLblFlags = 8);
    static void GetLRUD(UINT id, float *lrud);
    static BOOL FlagVisible(CSegListNode *pNode);
    static void UnFlagVisible(CSegListNode *pNode) { pNode->FlagVisible(~LST_INCLUDE); }
    static UINT GetFlagNameRecs();
    static void FreeFlagNameRecs() { free(pFlagNamePos); pFlagNamePos = NULL; }

    CSegListNode *SegNode(UINT i) { return m_pSegments + i; }
    COLORREF SegColor(UINT i) { return SegNode(i)->LineColor(); }
    BOOL LstInclude(int i) { return ((m_pSegments + i)->m_bVisible & LST_INCLUDE) != 0; }
    void GetParentTitles(int segid, char *buf, UINT bufsiz);
    void GetAttributeNames(int segid, char *buf, UINT bufsiz);

    static COLORREF BackColor() { return m_StyleHdr[HDR_BKGND].LineColor(); }
    static COLORREF FloorColor() { return m_StyleHdr[HDR_FLOOR].LineColor(); }
    static COLORREF NoteColor() { return m_StyleHdr[HDR_NOTES].NoteColor(); }
    static COLORREF LabelColor() { return m_StyleHdr[HDR_LABELS].LabelColor(); }
    static COLORREF MarkerColor() { return m_StyleHdr[HDR_MARKERS].MarkerColor(); }
    COLORREF LrudColor() { return m_StyleHdr[HDR_OUTLINES].LineColor(); }
    static BOOL IsHideNotes() { return m_StyleHdr[HDR_MARKERS].IsHideNotes(); }
    int LrudEnlarge() { return m_StyleHdr[HDR_FLOOR].LrudEnlarge(); }
    bool HasSVGFloors() { return m_StyleHdr[HDR_FLOOR].IsSVGAvail() && m_StyleHdr[HDR_FLOOR].IsSVGUseIfAvail(); }

    CPlotView *InitPlotView();
    CPrjDoc *GetDocument() { return CPrjDoc::m_pLogDoc; }
    void WriteVectorList(SEGSTATS *st, LPCSTR pathname, CSegListNode *pNode, int uFlags, UINT uDecimals);
    BOOL ExportWRL(LPCSTR pathname, LPSTR title, UINT flags, UINT dimGrid, float fScaleVert);
    BOOL ExportSHP(CExpavDlg *pDlg, LPCSTR pathname, LPCSTR basename, CSegListNode *pNode, UINT flags);
    int ExportSVG(CExpSvgDlg *pDlg, SVG_VIEWFORMAT *pVF);
};

UINT getShortPrefix(char *field, UINT pfx);   /* at most SHP_LEN_PREFIX characters */

/* ---- compile.h: the open work files ---- */
typedef struct { double az, x, y; } RAYPOINT;
extern CSegView *pSV;
extern CPlotView *pPV;
extern float fLrudExag;
extern double zLastPt, fView;
extern BOOL bProfile;
extern UINT rayCnt;
extern std::vector<RAYPOINT> vRayPnt;
extern std::vector<POINT> vPnt;
extern CDBFile dbNTN, dbNTS, dbNTP;
extern CNTVFile dbNTV;
extern CTRXFile ixSEG;
extern CTRXFile *pixNAM;
extern SEGHDR *pixSEGHDR;
extern strtyp *pSTR;
extern vectyp *pVEC;
extern plttyp *pPLT;
extern nettyp *pNTN;
BOOL LoadNTW();

/* utility.h */
void PASCAL GetStrFromFld(char *s, const void *f, int len);
void GetStrFromDateFld(char *s, void *date, LPCSTR delim);
void ElimNL(char *p);
int CompareNumericLabels(LPCSTR p, LPCSTR p1);
LPCSTR TrimPath(const CString &path, int maxlen);
enum { REF_FMTDM = 1, REF_FMTDMS = 2, REF_LONDIR = 4, REF_LATDIR = 8, REF_NAD27 = 254, REF_MAXDATUM = 250 };   /* Mainfrm.h */
enum { SEG_NUM_GRADIENTS = 3 };
#define GRAD_VAL_MAXFRATIO 100.0   /* compile.h */
#define GRAD_VAL_NONSTRING -3.0
#define GRAD_VAL_FLOATING -2.0
#define GRAD_VAL_FIXED -1.0
/* profile views in SVG: called from the adapted copy of expshp.cpp */
void profileCoords(double *xyz);
bool profileLrud(const NTA_LRUDTREE_REC &r, const double *xy, SHP_TYP_LRUD *l);
#define NTA_VERSION 0x0306
#endif
