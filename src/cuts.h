// Places for cross sections and what belongs in them.
#ifndef SPELEOKIT_CUTS_H
#define SPELEOKIT_CUTS_H
#include "formations.h"

const double CUT_REACH = 2;   // m along the passage: what is farther from the plane of a section does not belong in it

inline bool measuredDim(double v) { return v > -9000 && v < 9000; }
bool facing(const Result &r, long id, double &azimuth);   // the way one looks at a station without LRUDs, in degrees
struct Plane { double azimuth = 0; Vec right, ahead; std::vector<Vec> ring; int shots = 0; };   // ring: measured points around the station in this plane, x to the right, y up; empty if there are too few
Plane cutPlane(const Scene &sc, long station, const Lrud *l, double azimuth);
bool shotsEnough(const Scene &sc, long station, const Lrud *l, double azimuth);   // to cut a section although left, right, up or down is missing

struct CutPlace {
    long station = 0;
    std::string note, how;                    // how: LRUD, wall shots, drawn, or "" if no section is possible
    bool asks = false, poor = false;          // the note asks for a section; poor: at a pitch or a dead end
    double width = -1, height = -1, score = 0, value = 0;
    std::vector<std::string> reasons, against;
};
// The best first, those whose note asks for a section before all others. drawn: the sketch has their walls.
std::vector<CutPlace> cutPlaces(const Result &r, const Scene &plan, const std::vector<NoteSign> &signs, const std::vector<Item> &sketch, const std::set<long> &drawn);
std::vector<long> autoCuts(const std::vector<CutPlace> &ranked, const Scene &plan, size_t most);   // what --cuts auto takes, in that order

int quietSigns(Command &c, const Result &r, const Scene &sc, bool notes, std::vector<NoteSign> &out);   // noteSigns() without its messages
// What notes, facts and the sketch have within CUT_REACH of the plane of this section.
void collectThings(CrossCut &q, const std::vector<View> &views, const std::vector<NoteSign> &signs);
#endif
