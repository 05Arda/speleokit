// Passage walls that look like rock, and formations. Everything here is invention around the measured points.
#ifndef SPELEOKIT_NATURAL_H
#define SPELEOKIT_NATURAL_H
#include "shape.h"

struct Formation {
    enum Kind { STALACTITE, STALAGMITE, COLUMN, BOULDER, CRYSTAL } kind;
    Vec base;               // where it leaves the rock; for a boulder its middle
    double height, radius;  // height goes down for a stalactite
    unsigned seed;
    Vec stretch = Vec(1, 1, 1);         // of a boulder whose size is known
    Vec axis(double s) const;        // s: 0 at the base, 1 at the tip
    double width(double s) const;
    double solid(const Vec &p) const;   // negative inside
    double thin() const;                // the radius that a grid has to catch
    void fit(double wide, double tall); // boulder: this radius seen from above, on average, and this height from top to bottom; 0 keeps it
    double top() const;                 // boulder: how far it reaches above base
};
struct Mesh {
    std::string name;
    bool calcite = false;
    std::vector<Vec> p, normal;
    std::vector<uint32_t> t;
    std::vector<float> rgb;
};

struct Shaft { long station; double up, down; };                // how far the shots reach that a chamber was not raised to
struct Chambers { std::vector<std::unique_ptr<Room>> rooms; std::vector<Shaft> shafts; };   // rooms: owns what the tubes point to
void naturalShape(Scene &sc, Look &look, Chambers &keep);        // replaces sc.tubes
void openSight(const Scene &sc, Field &field);                   // nothing may stand in a measured line
void dropBubbles(Mesh &m);      // closed bits that relief split off the passage
std::vector<Formation> formations(const Scene &sc, const Field &field, const Mesh &rock, double perArea, unsigned seed);
void addMesh(const Formation &f, double embed, Mesh &m);
void rockColor(const Vec &p, const Vec &normal, unsigned seed, double *rgb);
bool loadSurvex(const std::string &path, Result &r, std::string &title, std::vector<Diag> &diags, std::string &error);   // survex.cpp
#endif
