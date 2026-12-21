// The passage as a volume, estimated from shots, LRUDs and wall shots. Maps and 3D models are both cut from it.
#ifndef SPELEOKIT_SHAPE_H
#define SPELEOKIT_SHAPE_H
#include <stdint.h>
#include "app.h"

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
    int group = -1;       // pieces of one shot (see natural.cpp)
    double endA = 0, endB = 0;   // how far the passage goes on beyond an end nobody surveyed on from
    const struct Room *room = nullptr;   // at a; then nothing else is used
    double size() const;  // mean half-width
};
double smoothStep(double a, double b, double x);
double outlineCell(const std::vector<Tube> &tubes, double size);   // grid for the outline of a cave that is size metres across

// A chamber seen from one station by wall shots all around.
struct Room {
    std::vector<std::pair<double, double>> wall;   // direction (radians, counterclockwise from +x) and distance, in order
    std::vector<double> slope;
    double up, down, most;                         // most: the greatest distance
    double radius(double direction) const;
};
// How rock looks where nobody measured it (natural.cpp).
struct Look {
    unsigned seed = 1;
    double relief = 1;                  // height of the unevenness, 1 = usual
    std::vector<Vec> keep;              // measured points on the wall, where it stays put
    double height(double size) const;
    double uneven(const Vec &p, double size, double floor) const;   // floor: 1 on the ground, 0 on walls and roof; at most 2.5 heights
};
double noise(const Vec &p, unsigned seed);   // smooth, -1 to 1, a feature about every metre

struct Leg { long from, to; Vec a, b; };                       // a shot as drawn
struct Splay { long station; Vec a, b; };                      // a wall shot as drawn
struct Cut { long station; Vec left, right, up, down; bool has[4], known[4] = {}; };   // a measured LRUD as drawn; has: more than 0

// One component of the survey in view coordinates.
struct Scene {
    std::vector<Leg> legs;
    std::vector<Splay> splays;
    std::vector<Cut> cuts;
    std::vector<Tube> tubes;
    std::map<long, Vec> at;            // stations
    std::vector<long> assumed;         // stations with passage dimensions taken from a neighbour
    bool measured = false;             // there is at least one LRUD or wall shot
};
// azimuth: the horizontal direction of +x (90 = east, then y is north). unrolled: horizontal distance from this station as x.
Scene makeScene(const Result &r, int component, double azimuth, long unrolled);
double mainAzimuth(const Result &r, int component);   // horizontal direction of the greatest extent
long highestStation(const Result &r, int component);

// Field counts from 0 and does not reach UTM coordinates: where to put 0 for these tubes. No shift if they are near enough.
Vec fieldOrigin(const std::vector<Tube> &tubes);
std::vector<Tube> shifted(std::vector<Tube> tubes, const Vec &by);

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
