// Formations somebody saw: from the notes of the stations and from the sketch.
#ifndef SPELEOKIT_FORMATIONS_H
#define SPELEOKIT_FORMATIONS_H
#include "sheet.h"

struct NoteSign {
    long station;
    std::string sign;                 // a symbol, or a ground
    bool big;
    bool fact = false, placed = false;   // from "fact formation"; placed: by says where
    double height = 0, radius = 0;    // 0: nobody said
    Vec by;                           // metres east and north of the station
};
// Reads the notes of the stations in the scene, then the facts about formations. What it does not understand is reported.
// notes = false: only the facts. hidden: what facts say is not there.
int noteSigns(Command &c, const Result &r, const Scene &sc, std::vector<NoteSign> &out, std::vector<NoteSign> *hidden = nullptr, bool notes = true);
bool factsShow(const Command &c);     // a formation fact says that something is there
// True if the sketch already shows this near p.
bool sketched(const std::vector<Item> &items, const std::string &sign, const Vec &p);
// As items of the view. azimuth: the direction of +x.
void addNoteSigns(Command &c, View &v, const std::vector<NoteSign> &signs, const Result &r, double azimuth);
// Facts do not delete from the sketch: a warning for each thing it shows where a fact says there is none.
void hiddenButSketched(Command &c, const Result &r, const Scene &sc, bool section, const std::vector<Item> &items, const std::vector<NoteSign> &hidden);
int readPlanSketch(Command &c, const Result &r, const Scene &plan, Sketch &sk);   // map.cpp
#endif
