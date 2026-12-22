// What the map layouts share: views, sketches and SVG output. One user unit is a millimetre.
#ifndef SPELEOKIT_SHEET_H
#define SPELEOKIT_SHEET_H
#include <math.h>
#include <set>
#include "output.h"
#include "shape.h"

typedef std::vector<Vec> Line;
std::string xml(const std::string &s);
std::string mm(double v);                                  // a coordinate
bool slurp(const std::string &path, std::string &data);
std::string curve(const Line &p, bool closed);             // path data of a smooth line; p in page coordinates
Line flattened(const Line &p, bool closed);                // the same line in short straight pieces
double niceStep(double least);                             // 1, 2, 5, 10, 20...
std::string plain(double v);
double textWidth(const std::string &s, double size);

struct Item {
    std::string kind, name, words;
    Line p;
    bool closed = false;
    double size = 0, turn = 0;
    long line;
    bool loose = false, big = false;           // loose: from a note, near this place
    std::string at;                            // the station of a cut
    std::vector<long> of;                      // for each point the station it was given from, 0 or missing if none
    Vec from;                                  // of a text: that station
    long station(size_t i) const { return i < of.size() ? of[i] : 0; }
};
struct Sketch {   // of one view
    std::vector<Item> items;
    std::string image;           // data URI
    double iw = 0, ih = 0;       // its size in sketch coordinates
    Vec px, py, po;              // where the picture goes: view = po + px * x + py * y
    double rms = -1;
};
struct View {
    std::string id, title;
    bool section = false, unrolled = false;
    Scene sc;
    std::vector<Line> walls;
    Sketch sk;
    Vec lo, hi;      // extent in metres
    double x = 0, y = 0, w = 0, h = 0;   // panel on the page
    double quarter = -1, middle = -1;    // width of the passage in metres: a quarter of its length is narrower than this, and half
    // A part of the cave (detail.cpp). walls then reach a little further than what is drawn: own, and thin what belongs to other sheets.
    bool part = false;
    struct Piece { Line p; bool closed; };
    std::vector<Piece> own, other;
    std::vector<Line> drawn;             // closed walls of the sketch, of which the items hold only the pieces in this part
    struct Seam { Vec p, dir; int next; };   // where the drawing goes on in another part; next: its number, 0 if there is none
    std::vector<Seam> seams;
    struct Frame { Vec lo, hi; int number; };
    std::vector<Frame> frames;           // on the overview: where the details are
    Vec flat(const Vec &p) const { return section ? Vec(p.x, p.z) : Vec(p.x, p.y); }
};
std::string say(const std::vector<std::pair<std::string, std::string>> &rename, const std::string &t);   // a printed word as the template calls it
struct Svg {
    std::string s;
    int depth = 1;
    const std::vector<std::pair<std::string, std::string>> *rename = nullptr;
    void add(const std::string &l) { s += std::string(depth * 2, ' ') + l + "\n"; }
    void begin(double w, double h, const std::string &title, const std::string &font = "Arial, Helvetica, sans-serif");
    void open(const std::string &id, const std::string &label, const std::string &more = "")
    {
        add("<g id=\"" + id + "\" inkscape:groupmode=\"layer\" inkscape:label=\"" + xml(label) + "\" serif:id=\"" + xml(label) + "\"" + more + ">");
        depth++;
    }
    void close() { depth--; add("</g>"); }
    void write(double x, double y, double size, const std::string &t, const std::string &more = "") { add("<text x=\"" + mm(x) + "\" y=\"" + mm(y) + "\" font-size=\"" + mm(size) + "\"" + more + ">" + xml(rename ? say(*rename, t) : t) + "</text>"); }
    void line(double x1, double y1, double x2, double y2, const std::string &more = "") { add("<line x1=\"" + mm(x1) + "\" y1=\"" + mm(y1) + "\" x2=\"" + mm(x2) + "\" y2=\"" + mm(y2) + "\"" + more + "/>"); }
    void rect(double x, double y, double w, double h, const std::string &more) { add("<rect x=\"" + mm(x) + "\" y=\"" + mm(y) + "\" width=\"" + mm(w) + "\" height=\"" + mm(h) + "\"" + more + "/>"); }
};

// Built-in symbols and those of --symbols DIR, drawn one unit in size.
class Symbols {
public:
    explicit Symbols(const std::string &dir) : dir(dir) {}
    void standard() { standard_ = true; }                  // the signs of the template sheets
    void place(Svg &o, const std::string &name, double x, double y, double size, double turn);
    std::map<std::string, std::string> used;
    int check(Command &c) const;                           // reports a symbol that does not exist
private:
    std::string dir, error, missing;
    bool standard_ = false;
    const std::string &drawing(const std::string &name);
};
std::string symbolLabel(const std::string &name, bool turkish);

// What the ground is made of, drawn as single strokes so that every drawing program can edit it.
struct Ground { const char *name, *en, *tr; };
extern const Ground grounds[];                             // ends with a null name
bool insideLines(const Vec &p, const std::vector<Line> &lines);
// where: closed lines on the page, all of which hold p that gets a sign (even-odd within one list). except: closed lines that keep it out.
void drawGround(Svg &o, const std::string &kind, const std::vector<std::vector<Line>> &where, double unit, const std::vector<Line> &except = {});
bool imageData(const std::string &path, std::string &uri, double &w, double &h);   // a PNG or JPEG file as a data URI
void drawSteps(Svg &o, const Line &page, bool closed);     // ticks to the right, the low side
// free_: leaves out arrows of which a point is not free. drawn: gets the points of the others.
void drawStream(Svg &o, const Line &page, double u, const std::string &style, const std::function<bool(const Vec &)> &free_ = nullptr, std::vector<Vec> *drawn = nullptr);
std::string boulderMarks(const Line &page, double u);      // path data of the hatching on a big stone

// Cross sections at stations (cuts.cpp). Points are metres from the station, x to the right as seen looking along the survey, y up.
struct Box { double x0, y0, x1, y1; };
struct Thing {                   // what is known to be near a section (cutfill.cpp)
    std::string kind, name, from;        // kind: ground water boulder block sign; from: note, fact, sketch
    bool placed = false, big = false, stream = false;   // placed: somebody said where across the passage it is, x0 to x1
    double x0 = 0, x1 = 0, height = 0, width = 0;       // metres; 0: nobody said
    double level = NAN;                  // of water, from the station
};
struct CrossCut {
    long station = 0;
    std::string name;            // A, or that of the station
    Vec right;                   // on the plan
    std::vector<Line> shape;     // cut out of the estimated passage: the outline, then rocks in it. z = 1: from here to the next point nobody knows the wall
    int shots = 0;               // that many wall shots in the plane of the section make its outline
    std::vector<Thing> things;   // what stands or lies in an estimated one
    std::vector<Item> items;     // from the sketch
    bool drawn = false;          // the sketch has its walls
    bool asked = false;          // it stays, even if room is short
    int rank = 0;                // of those the program chose: 0 is the last to give way
    double scale = 0;            // of its own if not 0
    double l = 0, r = 0, up = 0, down = 0, along = 0;
};
class CrossCuts {
public:
    // want: auto, none, all, a list of stations, or drawn: only those of the sketch, which the others except none add too.
    int find(Command &c, const Result &r, int comp, std::vector<View> &views, long zero, const std::string &want);
    bool pack(double n, double W, double most, double u);   // in rows of width W for a sheet at 1:n; sets scale and height, false if there is no room
    bool giveWay();                                         // leaves out one that nobody asked for
    void draw(Svg &o, Symbols &signs, double sheetScale, double u, std::set<std::string> &used);
    // on: metres to page. walls: of the sketch, on the page. The marks avoid ink and taken and are added to them.
    void marks(Svg &o, const View &v, const std::function<Vec(const Vec &)> &on, double u, const std::vector<Line> &walls, std::vector<Vec> &ink, std::vector<Box> &taken);
    void report(Command &c, const Result &r, double sheetScale) const;
    void quiet() { wishes.clear(); }                        // says nothing about notes that ask for another section
    int count(bool drawn) const;
    double markRoom(double u) const;                        // that a mark needs outside the wall
    bool empty() const { return off || all.empty(); }
    std::vector<CrossCut> all;
    bool byStation = false, oneRow = false, off = false, shrink = false;   // shrink: sections may be smaller than the sheet; oneRow: up to four that the program chose; off: lay out as if there were none
    double scale = 0, height = 0, x = 0, y = 0, w = 0;
    double wall = 0;                                        // width of the walls in mm, 0: the usual one
private:
    enum { Usual, Framed, Bare } style = Usual;
    bool tr = false;
    struct Row { std::vector<std::vector<size_t>> columns; double high; };   // sections in a column stand one above the other
    std::vector<Row> rows;
    std::vector<size_t> hidden;                             // those whose names had no room on the plan
    std::vector<std::pair<long, std::string>> wishes;       // stations whose note asks for a section, and that note
    std::vector<std::string> content, assumed, left;        // what draw() put into the estimated sections
    struct Extent { double l, r, up, down; };
    Extent extent(const CrossCut &q, double m, double u) const;
    double metre(const CrossCut &q) const { return 1000 / (q.scale > 0 ? q.scale : scale); }
    double side(double u) const;
    void letter();
    void fill(Svg &o, Symbols &signs, const CrossCut &q, double cx, double cy, double u, std::set<std::string> &used);   // cutfill.cpp
};
int readCutSketch(Command &c, const Result &r, const Scene &sc, Sketch &sk);   // map.cpp: every "view cut"
double reachLines(const Vec &p, const Vec &dir, const std::vector<Line> &lines);   // how far it is from p to one of these closed lines

// Detail sheets (detail.cpp): parts of the cave, each a set of stations.
typedef std::set<long> Stations;
View partView(const View &full, const std::vector<Stations> &parts, size_t me, double scale, bool quick);   // quick: only the extent
// Connected parts along the cave that fit, in the order of the survey from zero. stuck: a stretch between two stations that never fits.
std::vector<Stations> splitCave(const Result &r, const Scene &plan, long zero, const std::function<bool(const Stations &)> &fits, std::string &stuck);
void followSurvey(const Scene &sc, bool section, Item &i);   // a stream from station to station does not cut through the rock between them
Stations stretch(const Scene &plan, const std::vector<long> &way, double reach);   // the way along these stations and what is within reach of it

struct Style {                                             // a template file
    std::string file, base, font, ink, watermark;
    double column = 1, text = 1, wall = 1;
    bool left = false;
    std::set<std::string> hide;
    std::vector<std::string> order, notes;
    std::vector<std::pair<std::string, std::string>> rename;
    std::map<std::string, std::string> options, antet;     // used where neither the command nor a fact says otherwise
};
int readStyle(Command &c, const std::string &path, Style &style);
struct Antet;
int readAntet(Command &c, Antet &a);                       // --antet FILE
struct Antet {                                             // the title block of the template sheets
    std::map<std::string, std::string> v;
    std::string get(const char *k) const { auto i = v.find(k); return i == v.end() ? "" : i->second; }
};
struct SheetPlan {                                         // what is special about one sheet of several
    std::string title;                                     // "Detay 1/5"
    int number = 0;
    CrossCuts *cuts = nullptr;                             // already found; those that are left come back here
    struct Way { Vec a, b; int part; };
    std::vector<Way> key;                                  // the whole cave for the key map; part: number of its sheet
    double detail = 0;                                     // on the overview: the scale of the details
    double scale = 0, pw = 0, ph = 0;                      // result
};
// The paper on which this fits at 1:scale: pw x ph if given, else the smallest up to A3, A2, A1 or A0 (most = 0 to 3). shrink: cross sections may be smaller than the sheet.
bool detailPaper(Command &c, const Result &r, std::vector<View> &views, const Antet &a, const Style &style, CrossCuts &cuts, double scale, int most, bool shrink, double &pw, double &ph);
int drawSheet(Command &c, const Result &r, int comp, std::vector<View> &views, const Antet &a, const Style &style, double scale, double pw, double ph, std::string &svg, SheetPlan *plan = nullptr);
#endif
