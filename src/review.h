// What Walls does after a compilation: the segment/flag/note/LRUD index (.NTA), exports and reports.
#ifndef SPELEOKIT_REVIEW_H
#define SPELEOKIT_REVIEW_H
#include <string>
#include <vector>
#include "app.h"

// Writes the .NTA index while compiling, as srv_CB() in compile.cpp does.
namespace nta {
bool create(const std::string &path, const std::string &styleFile, bool feet, std::string &error);
void segment(const std::string &path, int id);              // "/" in the path is SRV_SEG_DELIM
void prefix(const std::string &name, int id);
void flagName(const std::string &name, int id);
void symbol(int flagId, const char *spec, unsigned color);   // color -1: unchanged
void note(long station, int seg, const char *text);
void flag(long station, int seg, int flagId);
void lrud(long station, const void *rec);                    // NTA_LRUDTREE_REC
void close();
}

namespace review {
struct Message { bool error; std::string text; };

struct SegmentStats {
    std::string path, title;
    int depth = 0;
    unsigned vectors = 0, notes = 0, flags = 0;              // of the segment itself or of its whole branch
    double length = 0, horizontal = 0, vertical = 0, high = 0, low = 0;
    std::string highStation, lowStation;
};

struct SvgOptions {
    std::string out, merge, merge2, title;
    double view = -1;                // direction at the top of the page; -1: as Walls would choose
    double width = 0;                // metres shown across the frame; 0: whole component
    double frameW = 9.5, frameH = 7.5;   // inches
    bool haveCenter = false;
    double centerE = 0, centerN = 0;
    double grid = 100;               // interval in metres (feet if the branch displays feet)
    int gridSub = 1;
    unsigned flags = 0;              // e_svgflags
    double labelPt = 6, notePt = 6, titlePt = 6;
    int decimals = 3;
    bool overwrite = false;
    bool lruds = false;              // bars at the stations: left and right, or up and down in a profile
    bool profile = false;            // elevations upwards on the page; view is then the direction one looks in
};

struct SvgResult { double view = 0, width = 0, height = 0, centerE = 0, centerN = 0, maxShift = -1, maxShift2 = -1; std::string shiftAt, shiftAt2; };

// Results of the compiled branch (work files stem.NTV, .NTS, .NTP, .NTN, .NTA).
bool open(const std::string &stem, const Project &prj, const Node &branch, int component, const Result &res, std::string &error);
void close();
std::vector<Message> &messages();

std::vector<SegmentStats> segments();
bool selectSegment(const std::string &pathOrTitle);          // limits reports, SHP and WRL to one branch of the tree
// Colors shots by 1 depth, 2 date or 3 F-ratio, with the colors chosen in Walls if it saved any.
struct GradientRange { std::string from, to, fromColor, toColor; };
bool setGradient(int by, GradientRange &r);
void setColor(const std::string &what, unsigned rgb);        // see review.cpp; "" on unknown names is ignored

bool exportShp(const std::string &dir, const std::string &base, unsigned flags);
bool exportWrl(const std::string &path, const std::string &title, unsigned flags, unsigned gridCells, double vertScale);
bool exportSvg(const SvgOptions &o, SvgResult &r);
std::string vectorList(unsigned flags, unsigned decimals);   // the Walls text report

// Needs no compilation.
struct SefResult { unsigned files = 0, vectors = 0, fixed = 0; double length = 0; int longestName = 0; };
bool exportSef(const Project &prj, const Node &branch, const std::string &path, unsigned flags, SefResult &r);

// Importers. params.flags: 1 keep colons, 2 combine into one book, 16 attach the source file.
bool importSef(const std::string &sef, const std::string &wpj, unsigned flags);
bool importCompass(const std::string &in, const std::string &wpj, unsigned flags);
}
#endif
