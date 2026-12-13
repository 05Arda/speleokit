// Command and option tables: one place for parsing, validation and help.
#ifndef WALLSC_HELP_H
#define WALLSC_HELP_H
#include <string.h>
#include "output.h"

struct Option { const char *name, *value, *help; };
static const Option options[] = {
    {"json", 0, "JSON output"},
    {"csv", 0, "CSV output"},
    {"limit", "N", "show at most N rows"},
    {"encoding", "cp1252|cp1254", "code page of non-UTF-8 project text (default cp1252)"},
    {"branch", "NAME", "work on this book or survey only (file name or title)"},
    {"check-duplicates", 0, "warn about shots entered twice"},
    {"float", "ID[h|v],...", "what if: float these loop traverses (ids from loops)"},
    {"keep", "DIR", "keep the Walls work files in DIR"},
    {"latlon", 0, "latitude and longitude instead of (or next to) UTM"},
    {"force", 0, "replace existing output files"},
    {"component", "N", "connected component to use (default 1)"},
    {"segment", "PATH", "only this part of the segment tree (see segments)"},
    {"style", "FILE.NTA", "take colors from this file instead of the one Walls keeps"},
    {"no-style", 0, "ignore the colors saved by Walls"},
    {"color", "NAME=RRGGBB,...", "vectors, labels, markers, notes, floor, grid, outlines, background or a segment"},
    {"title", "TEXT", "title of the drawing"},
    {"layers", "LIST", "svg: grid,vectors,flags,labels,notes,walls,detail,legend,prefixes; wrl: colors,grid,elevgrid,lrud,lrudpoints; +x or -x changes the default"},
    {"view", "DEG", "direction at the top of the page"},
    {"width", "M", "metres across the page (default: everything fits)"},
    {"center", "EAST,NORTH", "middle of the page"},
    {"page", "WxH", "page size in inches (default 9.5x7.5)"},
    {"grid", "N", "grid interval in survey units (default 100)"},
    {"grid-sub", "N", "grid subdivisions (default 1)"},
    {"label-size", "PT", "font size of labels (default 6)"},
    {"note-size", "PT", "font size of notes"},
    {"title-size", "PT", "font size of the title"},
    {"decimals", "N", "decimals in the output"},
    {"merge", "FILE.svg", "take the w2d_ walls, detail and legend layers from this drawing, adjusted to the survey"},
    {"merge2", "FILE.svg", "a second drawing to merge"},
    {"adjustable", 0, "write an SVG that can be merged again after the survey changes"},
    {"types", "LIST", "shapefiles to write: vectors,stations,notes,flags,walls,lruds"},
    {"flat", 0, "2D shapefiles"},
    {"grid-cells", "N", "grid cells along the longer side (default 20)"},
    {"vertical-scale", "F", "vertical exaggeration"},
    {"keep-prefixes", 0, "sef: do not convert name prefixes"},
    {"all-sef", 0, "sef: use every SEF directive"},
    {"vertical-distance", 0, "sef: write vertical distances"},
    {"keep-colons", 0, "keep ':' in names as Walls prefix separators"},
    {"combine", 0, "put the surveys in one book"},
    {"attach-source", 0, "attach the source file to the new project"},
    {"write", 0, "change the files (without it the change is only shown)"},
    {"no-check", 0, "do not compile before and after the change"},
    {"expect", "TEXT", "refuse unless the addressed lines contain TEXT"},
    {"lines", "A[-B]", "line range"},
    {"to", "BOOK", "destination book (default: the project root)"},
    {"after", "NAME", "place it after this item"},
    {"file", "NAME", "name of the root book (default PROJECT)"},
    {"path", "DIR", "directory relative to the book"},
    {"options", "TEXT", "compile options, as after #UNITS"},
    {"create", 0, "create the survey file if it does not exist"},
    {"regex", 0, "the pattern is a regular expression (ECMAScript)"},
    {"match-case", 0, "distinguish upper and lower case"},
    {"word", 0, "match whole words only"},
    {"from-datum", "NAME", "datum of the given coordinates (default WGS 1984)"},
    {"datum", "NAME", "datum of the result (default WGS 1984)"},
    {"zone", "N", "UTM zone, negative in the southern hemisphere"},
    {"elev", "M", "elevation in metres"},
};

struct Spec {
    const char *name, *usage;
    int minArgs, maxArgs;
    int (*run)(Command &);
    const char *opts;      // besides json, csv, limit, encoding
    const char *group, *help;
};
#define COMPILE_OPTS " branch check-duplicates float keep "
#define REVIEW_OPTS COMPILE_OPTS "component segment style no-style color "
#define EDIT_OPTS " branch write no-check expect "
static const Spec specs[] = {
    {"tree", "PROJECT", 1, 1, cmdQuery, " branch ", "Read", "books, surveys and attached files (does not compile)"},
    {"check", "PROJECT", 1, 1, cmdQuery, COMPILE_OPTS, "Read", "compile and report errors and warnings"},
    {"summary", "PROJECT", 1, 1, cmdQuery, COMPILE_OPTS, "Read", "totals, components, loop systems and surveys"},
    {"stations", "PROJECT [TEXT]", 1, 2, cmdQuery, COMPILE_OPTS "latlon ", "Read", "adjusted station coordinates, filtered by name"},
    {"station", "PROJECT NAME", 2, 2, cmdQuery, COMPILE_OPTS "latlon ", "Read", "one station: coordinates, shots, notes, flags, LRUD"},
    {"distance", "PROJECT FROM TO", 3, 3, cmdQuery, COMPILE_OPTS, "Read", "distance and bearing between two stations"},
    {"shots", "PROJECT [SURVEY]", 1, 2, cmdQuery, COMPILE_OPTS, "Read", "measured and adjusted shots"},
    {"loops", "PROJECT", 1, 1, cmdQuery, COMPILE_OPTS, "Read", "loop traverses, worst F-ratio first"},
    {"loop", "PROJECT ID", 2, 2, cmdQuery, COMPILE_OPTS, "Read", "shots of one traverse and the correction each would need"},
    {"notes", "PROJECT", 1, 1, cmdQuery, COMPILE_OPTS, "Read", "station notes"},
    {"flags", "PROJECT", 1, 1, cmdQuery, COMPILE_OPTS, "Read", "station flags"},
    {"lrud", "PROJECT", 1, 1, cmdQuery, COMPILE_OPTS, "Read", "passage dimensions"},
    {"segments", "PROJECT", 1, 1, cmdExport, REVIEW_OPTS, "Read", "segment tree with length, depth and counts"},
    {"report", "PROJECT vectors|stations|notes|flags|locations [FILE]", 2, 3, cmdExport, REVIEW_OPTS "latlon decimals force ", "Read", "the text reports of Walls"},
    {"export", "PROJECT svg|shp|wrl|sef OUTPUT", 3, 3, cmdExport,
     REVIEW_OPTS "latlon force title layers view width center page grid grid-sub label-size note-size title-size decimals merge merge2 "
     "adjustable types flat grid-cells vertical-scale keep-prefixes all-sef vertical-distance ", "Convert", "map, shapefiles, 3D model or SEF"},
    {"import", "FILE.sef|.mak|.dat NEW.wpj", 2, 2, cmdImport, " keep-colons combine attach-source ", "Convert", "SEF or Compass data to a new Walls project"},
    {"show", "PROJECT SURVEY", 2, 2, cmdEdit, " lines ", "Survey data", "the file of a survey with line numbers"},
    {"search", "PROJECT PATTERN [SURVEY|BOOK]", 2, 3, cmdEdit, " branch regex match-case word ", "Survey data", "find text in the survey files"},
    {"replace", "PROJECT PATTERN TEXT [SURVEY|BOOK]", 3, 4, cmdEdit, " branch regex match-case word write no-check ", "Survey data", "replace text in the survey files (--word to rename a station)"},
    {"insert-lines", "PROJECT SURVEY LINE|end TEXT...", 4, 99999, cmdEdit, EDIT_OPTS, "Survey data", "insert before a line; one argument per line, - reads standard input"},
    {"replace-lines", "PROJECT SURVEY A[-B] TEXT...", 4, 99999, cmdEdit, EDIT_OPTS, "Survey data", "replace lines"},
    {"delete-lines", "PROJECT SURVEY A[-B]", 3, 3, cmdEdit, EDIT_OPTS, "Survey data", "delete lines"},
    {"new", "NEW.wpj TITLE", 2, 2, cmdProject, " file ", "Project", "create an empty project"},
    {"add", "PROJECT book|survey|file NAME [TITLE]", 3, 4, cmdProject, " to after path options create write no-check ", "Project", "add a book, a survey (up to 8 characters, without .SRV) or another file"},
    {"set", "PROJECT ITEM PROPERTY=VALUE...", 3, 99, cmdProject, " datum write no-check ", "Project",
     "title, name, path, options, state=attached|detached, units=feet|meters,\n                  segment=on|off, reference=LAT,LON[,ELEV]|none|inherit, grid, dates,\n"
     "                  fix-vertical-shots, fix-vertical-lengths=on|off|inherit, view=..., svg=on|off"},
    {"move", "PROJECT ITEM", 2, 2, cmdProject, " to after write no-check ", "Project", "move an item to another book or position"},
    {"remove", "PROJECT ITEM", 2, 2, cmdProject, " write no-check ", "Project", "take an item out of the project; its files stay on disk"},
    {"declination", "LAT LON YYYY-MM-DD", 3, 3, cmdGeo, " elev from-datum ", "Geography", "magnetic declination (IGRF) and grid convergence"},
    {"utm", "LAT LON", 2, 2, cmdGeo, " from-datum datum zone ", "Geography", "latitude and longitude to UTM or UPS, with datum conversion"},
    {"latlon", "EAST NORTH ZONE", 3, 3, cmdGeo, " from-datum datum ", "Geography", "UTM or UPS to latitude and longitude, with datum conversion"},
    {"datums", "", 0, 0, cmdGeo, " ", "Geography", "datum names"},
};

static bool accepts(const Spec &s, const std::string &opt)
{
    if (opt == "json" || opt == "csv" || opt == "limit" || opt == "encoding") return true;
    return strstr(s.opts, (" " + opt + " ").c_str()) != nullptr;
}

static void printHelp(FILE *f, const Spec *only)
{
    if (!only) {
        fputs("wallsc - Walls cave survey software without a graphical interface\n\n"
              "usage: wallsc COMMAND ARGUMENTS [OPTIONS]      wallsc help COMMAND shows its options\n", f);
        const char *group = "";
        for (const Spec &s : specs) {
            if (strcmp(group, s.group)) fprintf(f, "\n%s:\n", group = s.group);
            fprintf(f, "  %-13s %-46s\n                  %s\n", s.name, s.usage, s.help);
        }
    }
    else fprintf(f, "usage: wallsc %s %s\n%s\n", only->name, only->usage, only->help);
    fputs(only ? "\noptions:\n" : "\noptions of every command:\n", f);
    for (const Option &o : options) {
        if (only ? !accepts(*only, o.name) : !accepts(Spec{"", "", 0, 0, 0, " ", "", ""}, o.name)) continue;
        std::string left = std::string("--") + o.name + (o.value ? std::string(" ") + o.value : "");
        fprintf(f, "  %-28s %s\n", left.c_str(), o.help);
    }
    if (!only) fputs("\nexit codes: 0 ok, 1 survey errors, 2 usage, 3 failure, 4 not found\n", f);
}
#endif
