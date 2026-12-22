// Headless front end for the Walls engine: shared types.
#ifndef SPELEOKIT_APP_H
#define SPELEOKIT_APP_H

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "prjref.h"

// Project tree (.wpj), the parts of CPrjListNode that affect compilation.
struct Node {
    bool leaf = false;
    bool floating = false;   // detached branch: not compiled with its parent
    bool open = false;       // shown expanded in the Walls project window
    unsigned flags = 0;
    std::string title, name, path, options;
    std::unique_ptr<PRJREF> ref;
    Node *parent = nullptr;
    std::vector<std::unique_ptr<Node>> kids;

    bool inherited(unsigned mask) const;
    const PRJREF *assignedRef() const;
    std::string baseName() const;
    bool isOther() const;    // attached file that is not survey data
};

struct Project {
    std::string file;        // .wpj path as opened
    std::string dir;         // directory of the .wpj, with trailing '/'
    std::unique_ptr<Node> root;
    std::map<std::string, std::string> replaced;   // survey file -> file with its proposed contents
    std::string surveyPath(const Node &n) const;   // existing file, or "" if missing
    std::string wantedPath(const Node &n) const;   // the path the project asks for
    const Node *find(const std::string &nameOrTitle) const;
};

bool loadProject(const std::string &wpj, Project &prj, std::string &error);

struct Diag { std::string severity, file, message; long line = 0; int column = 0; };

struct Survey { std::string name, title, file; unsigned long vectors = 0; double length = 0; };

struct Component {
    std::string reference;
    bool fixed = false;      // tied to #FIX control
    unsigned long vectors = 0;
    double length = 0;
    int systems = 0;
    long loops = 0;
    double uveH = -1, uveV = -1;   // < 0: not available
};

struct Station { long id = 0; int component = 0; double e = 0, n = 0, u = 0; };

struct Shot {
    std::string survey;
    unsigned long line = 0;
    long from = 0, to = 0;   // station ids; from == 0 is a #FIX
    double raw[3] = {0, 0, 0}, adj[3] = {0, 0, 0};
    bool fixed = false;
    bool compass = false;    // its direction is a compass reading, corrected by this declination in degrees
    double declination = 0;
    long traverse = 0;
    std::string date, segment;   // yyyy-mm-dd or ""
};

struct LoopSystem { int component = 0, system = 0; long traverses = 0, loops = 0; double uveH = -1, uveV = -1; };

struct TravShot {
    std::string survey;
    unsigned long line = 0;
    long from = 0, to = 0;
    double dist = 0, azimuth = 0, incline = 0;          // as measured (grid azimuth)
    double dDist = 0, dAzimuth = 0, dIncline = 0;       // change if this shot took the whole correction
};

struct Traverse {
    int component = 0, system = 0;   // system 0: isolated loop
    long id = 0;
    std::string statusH, statusV;    // "", "float", "bridge" or "fixed"
    double fH = -1, fV = -1;         // F-ratio (< 0: not applicable)
    double uveH = -1, uveV = -1;     // UVE without this traverse, or of the loop if fH < 0
    double correction[3] = {0, 0, 0};
    double hzLength = 0, vtLength = 0;
    std::vector<TravShot> shots;
};

struct Note { long station; std::string text; };
struct Flag { long station; std::string flag; };
// splay: a wall shot. Then dim holds nothing, the horizontal distance, up, down, and azimuth points to the wall.
struct Lrud { long station; float dim[4]; float azimuth; unsigned flags; unsigned long line; std::string survey; bool splay; };

struct Result {
    std::vector<Diag> diags;
    bool ok = false;         // parsed and adjusted without errors
    unsigned long vectors = 0;
    double length = 0;
    std::string datum;       // "" when coordinates are not georeferenced
    int zone = 0, datumIndex = 0;
    std::vector<Survey> surveys;
    std::vector<Component> components;
    std::vector<Station> stations;
    std::vector<Shot> shots;
    std::vector<LoopSystem> systems;
    std::vector<Traverse> traverses;
    std::vector<Note> notes;
    std::vector<Flag> flags;
    std::vector<Lrud> lruds;
    std::vector<long> hanging;                     // stations measured from the rope (facts, see settings.h): no ground under them
    std::unordered_map<long, std::string> names;   // station id -> [PREFIX:]NAME
};

struct CompileOptions {
    bool checkDuplicates = false;
    bool adjust = true;
    std::string keepDir;     // keep the Walls workfiles (.NTV/.NTS/.NTP/.NTN) here
    bool index = false;      // also write the .NTA index (segments, prefixes, notes, flags, LRUDs)
    std::string styleFile;   // .NTA of an earlier compilation by Walls to take colors and styles from
    std::function<void(const std::string &stem, Result &)> review;   // runs while the work files exist
    // For compass readings the project does not correct itself: degrees for a #DATE, or for shots before any (year 0).
    std::function<double(int year, int month, int day)> declination;
    struct Float { long traverse; bool vertical; };
    std::vector<Float> floats;   // traverses to float (or unfloat) after the adjustment
};

Result compileBranch(const Project &prj, const Node &branch, const CompileOptions &opt);

bool loadMagModel();
bool utmToLatLon(double east, double north, int zone, int datum, double &lat, double &lon);   // after compileBranch()
bool toWgs84(double &lat, double &lon, int datum);        // geo.cpp
bool declinationAt(double lat, double lon, double elev, int y, int m, int d, double &decl);   // WGS 84; false outside of the model
bool makeReference(double lat, double lon, int elev, const std::string &datum, PRJREF &r, std::string &error);

#endif
