// The passage as a volume, estimated from shots, LRUDs and wall shots. Maps and 3D models are both cut from it.
#ifndef SPELEOKIT_SHAPE_H
#define SPELEOKIT_SHAPE_H
#include <stdint.h>
#include "app.h"

const double LEDGE = 1.25;            // m: how far below a station its ledge is, where D is deeper than people stand (2 m)
inline double groundUnder(double down) { return down <= 2 ? down : std::max(LEDGE, 2 - 1.5 * (down - 2)); }   // a D of 2.1 m is no other place than one of 2 m

struct Vec {
    double x = 0, y = 0, z = 0;
    Vec() {}
    Vec(double x, double y, double z = 0) : x(x), y(y), z(z) {}
    Vec operator+(const Vec &o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec operator-(const Vec &o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec operator*(double s) const { return {x * s, y * s, z * s}; }
};
double dot(const Vec &a, const Vec &b);
Vec cross(const Vec &a, const Vec &b);
double norm(const Vec &a);

// A piece of passage between two points. z is up; dims are left, right, up, down seen along the shot.
struct Tube {
    Vec a, b;
    double da[4], db[4];
    Vec right;            // horizontal, unit length, square to the shot
    Vec ra, rb;           // the direction in which right was measured at each end
    bool round = false;   // a wall shot: da[0] and db[0] are radii
    int leg = -1;         // the shot it belongs to
    int group = -1;       // pieces of one shot (see natural.cpp)
    double endA = 0, endB = 0;   // how far the passage goes on beyond an end nobody surveyed on from
    double soft = 0;      // m: how much it rounds the edge where it meets others; 0: a little, as in a survey without wall shots
    std::shared_ptr<const struct Hall> hall;   // counted from a; then nothing else is used
    bool rock = false;    // a ledge: solid. a: at the station, b: in the wall. da and db: half width, thickness; da[2]: 1 under a, -1 over it
    bool block = false;   // rock that stands on the floor: a stack of blocks with its top at a, steep on the side away from right. da[0]: size of the top, da[1]: height
    double size() const;  // mean half-width
    std::pair<Vec, Vec> box() const;
};
double tubeValue(const Tube &t, const Vec &q);     // negative inside, about the distance to its wall
double ledgeValue(const Tube &t, const Vec &q);    // halls.cpp; negative in the rock
double smoothStep(double a, double b, double x);
double outlineCell(const std::vector<Tube> &tubes, double size);   // grid for the outline of a cave that is size metres across

// A hall, a gallery or a pit on a grid in plan: outline, floor and roof. The outline of a gallery changes with the height.
struct Hall {
    double x0 = 0, y0 = 0, step = 1, z0 = 0, dz = 1;
    int nx = 0, ny = 0, nz = 1;
    std::vector<float> outline, floor, roof, corner;   // distance to the wall, negative inside; heights; rounding between wall and roof
    std::vector<Vec> marks;                            // measured points on its surface
    Vec lo, hi;
    double size = 0.5;                                 // half of the usual width
    double side(const Vec &q) const;
    double floorAt(const Vec &q) const;
    double roofAt(const Vec &q) const;
    double value(const Vec &q) const;                  // negative inside
    void bound();                                      // sets lo, hi and size
};
// How rock looks where nobody measured it (natural.cpp).
struct Look {
    unsigned seed = 1;
    double relief = 1;                  // height of the unevenness, 1 = usual
    std::vector<Vec> keep;              // measured points on the wall, where it stays put
    std::vector<std::pair<Vec, Vec>> open;   // measured lines, into which no rock may grow
    double height(double size) const;
    double uneven(const Vec &p, double size, double floor, double cell) const;   // in heights, nothing finer than the grid. floor: 1 on the ground, 0 on walls and roof; at most 2.5 heights
};
double noise(const Vec &p, unsigned seed);   // smooth, -1 to 1, a feature about every metre

struct Leg { long from, to; Vec a, b; };                       // a shot as drawn
struct Splay { long station; Vec a, b; };                      // a wall shot as drawn
struct Cut { long station; Vec left, right, up, down; bool has[4], known[4] = {}; };   // a measured LRUD as drawn; has: more than 0

struct Height { std::vector<long> stations; double reach; bool down, alone; };   // a gallery or a pit; alone: a single shot, so its width is a guess

// One component of the survey in view coordinates.
struct Scene {
    std::vector<Leg> legs;
    std::vector<Splay> splays;
    std::vector<Cut> cuts;
    std::vector<Tube> tubes;
    std::map<long, Vec> at;            // stations
    std::vector<long> assumed;         // stations with passage dimensions taken from a neighbour
    std::vector<long> ledges;          // stations with a ledge under them that nobody measured
    std::vector<long> pitches;         // stations with none, because a shot goes down there
    std::shared_ptr<std::map<long, struct Spot>> spots;   // halls.cpp: what is known of each station
    std::vector<Height> heights;
    long halls = 0;
    bool measured = false;             // there is at least one LRUD or wall shot
};
// The tubes are the finished shape: passages, halls and ledges, in no order that means anything. To cut the passage somewhere, build a
// Field from those near by.
// azimuth: the horizontal direction of +x (90 = east, then y is north). unrolled: horizontal distance from this station as x.
Scene makeScene(const Result &r, int component, double azimuth, long unrolled);
double mainAzimuth(const Result &r, int component);   // horizontal direction of the greatest extent
void makeHalls(Scene &sc, const std::vector<long> &hanging);   // halls.cpp: replaces the tubes of a survey with wall shots
void mendGround(Scene &sc);                                    // after the passages were bent
long highestStation(const Result &r, int component);

// Field counts from 0 and does not reach UTM coordinates: where to put 0 for these tubes. No shift if they are near enough.
Vec fieldOrigin(const std::vector<Tube> &tubes);
std::vector<Tube> shifted(std::vector<Tube> tubes, const Vec &by);

void smoothMesh(std::vector<Vec> &points, std::vector<uint32_t> &triangles, double most);   // smooth.cpp

// Signed values on a sparse grid: negative inside the passage.
class Field {
public:
    bool build(const std::vector<Tube> &tubes, double wantedCell, const Look *look = nullptr);   // false if there is nothing to build
    double cell = 0;
    float at(int i, int j, int k) const;
    float value(const Vec &p) const;       // at the nearest grid point
    double exact(const Vec &p) const;      // between grid points; at most 4 cells
    Vec point(double i, double j, double k) const { return Vec(i * cell, j * cell, k * cell); }
    void add(const std::function<double(const Vec &)> &f, const Vec &lo, const Vec &hi);      // unite with f < 0
    void remove(const std::function<double(const Vec &)> &f, const Vec &lo, const Vec &hi);   // take away f < 0
    // smooth.cpp: takes away blades of space and rock too thin for the grid, rounds the edges. lines: stay open; points: stay on the wall
    void soften(const std::vector<Tube> &tubes, const std::vector<std::pair<Vec, Vec>> &lines, const std::vector<Vec> &points);
    void mesh(std::vector<Vec> &points, std::vector<uint32_t> &triangles) const;
    // Outline of the shadow along an axis (2: onto x,y; 1: onto x,z). Closed lines; tolerance simplifies them.
    std::vector<std::vector<Vec>> outline(int axis, double tolerance) const;
private:
    struct Block { float v[512]; };
    std::unordered_map<uint64_t, Block> blocks;
    Block *touch(int bi, int bj, int bk);
    void cover(const std::function<double(const Vec &)> &f, const Vec &lo, const Vec &hi, int op);
};
#endif
