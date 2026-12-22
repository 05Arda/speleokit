// Command and option tables: one place for parsing, validation and help.
#ifndef SPELEOKIT_HELP_H
#define SPELEOKIT_HELP_H
#include <string.h>
#include "output.h"

struct Option { const char *name, *value, *help; };
static const Option options[] = {
    {"json", 0, "JSON output"},
    {"csv", 0, "CSV output"},
    {"limit", "N", "show at most N rows"},
    {"encoding", "cp1252|cp1254", "code page of non-UTF-8 project text (default cp1252; cp1254 for map --format framed and plain)"},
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
    {"layers", "LIST", "svg: grid,vectors,flags,labels,notes,walls,detail,legend,prefixes,lruds; wrl: colors,grid,elevgrid,lrud,lrudpoints; +x or -x changes the default"},
    {"view", "DEG", "direction at the top of the page; with --profile the direction one looks in"},
    {"profile", 0, "svg: a view from the side, elevations upwards"},
    {"gradient", "depth|date|error", "svg, shp: color shots by depth, survey date, or F-ratio of their loop"},
    {"width", "M", "metres across the page (default: everything fits)"},
    {"center", "EAST,NORTH", "middle of the page"},
    {"page", "SIZE", "export: WxH in inches (default 9.5x7.5); map: A0 to A5, A4-portrait, or WxH in mm (default: fits)"},
    {"grid", "N", "grid interval; export: in survey units (default 100), map: in metres"},
    {"grid-sub", "N", "grid subdivisions (default 1)"},
    {"label-size", "PT", "font size of labels (default 6)"},
    {"note-size", "PT", "font size of notes"},
    {"title-size", "PT", "font size of the title"},
    {"decimals", "N", "decimals in the output"},
    {"dpi", "N", "png: pixels per inch (default 200)"},
    {"tile", "PAPER", "pdf: spread the drawing over sheets of A0 to A5, Letter or WxH in mm, at its true scale"},
    {"overlap", "MM", "what neighbouring sheets have in common, with marks for joining them (default 20)"},
    {"printer", "NAME", "printer queue (default: the system default)"},
    {"copies", "N", "number of copies"},
    {"gps", "waypoints|tracks|all", "which GPS data to take (default all)"},
    {"near", "WAYPOINT,M", "only GPS data within M metres of this waypoint"},
    {"track-break", "M", "start a new track where points are further apart (default 5000)"},
    {"gps-csv", 0, "also write the GPS data as CSV, attached to the project"},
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
    {"scale", "1:N", "map: paper scale (default: the largest round one that fits A3); model: .stl in millimetres at this scale"},
    {"views", "LIST", "plan,section or one of them (default both)"},
    {"section", "DEG|unrolled", "direction of +x in the section (default: the greatest extent), or the passage unrolled along its course"},
    {"start", "STATION", "where the unrolled section starts (default: the highest station)"},
    {"sketch", "FILE", "lines, symbols and texts read from the notebook sketch (see AGENTS.md)"},
    {"symbols", "DIR", "your own symbols: NAME.svg is drawn for symbol NAME"},
    {"format", "speleokit|framed|plain|FILE", "layout of the sheet; framed: title block and legend in boxes; plain: the same content without frames, with logo and watermark; FILE: a template that changes one of the two (see templates/ and AGENTS.md)"},
    {"antet", "FILE[,FILE]", "framed, plain: title block, KEY = VALUE lines: ad il ilce koy pafta tarih olcenler cizenler x y z datum arsiv bcra giris anakolsonu kuzey uzunluk logo filigran"},
    {"cuts", "LIST|auto|all|none", "map: stations with a cross section, for example 3,7,12; auto: up to four, the best of the command cuts, and every station whose note asks for one (default for framed and plain); all: every complete LRUD. Those drawn in the sketch (view cut STATION) are always there, except with none"},
    {"cut-content", "known|none", "map: estimated cross sections show what notes, facts and the sketch have there: ground, water, rocks, formations (known, default), or only the outline (none)"},
    {"legend", "used|full", "framed, plain: explain only the signs on the sheet (default), or all"},
    {"slope", "auto|none", "framed, plain: arcs on sloping floor, from the shots (default auto)"},
    {"overview", "auto|on|off", "framed, plain: a sheet without signs: walls, names, heights and section marks; auto (default): where half of the passage is too narrow on paper for a sign"},
    {"detail", "1:N", "framed, plain: also detail sheets at this scale that together show the whole cave, with all signs: OUT-1.pdf, OUT-2.pdf...; OUT itself is the overview that shows where they are"},
    {"detail-page", "SIZE", "paper of all detail sheets, as --page (default: for each the smallest that fits, up to A3 if that takes at most 12 sheets)"},
    {"around", "LIST", "framed, plain: one detail sheet OUT (1:500 unless --scale) of the way along these stations, for example 12,20, and what lies within 40 mm of it on paper"},
    {"survey-line", 0, "framed, plain: also draw the survey line with station names"},
    {"place", "TEXT", "location in the title block"},
    {"team", "TEXT", "surveyors"},
    {"date", "YYYY-MM-DD", "survey date"},
    {"lang", "en|tr", "language of the sheet, the .html model or the .kml (default en)"},
    {"no-walls", 0, "no passage outline estimated from the LRUDs"},
    {"features", "FILE", "rooms and formations to add to the model (see AGENTS.md)"},
    {"natural", 0, "shape the model like rock: curved walls, flat floors, relief. Measured points stay; the rest is invented"},
    {"formations", "notes|none|few|many", "map: signs from the notes of the stations (notes, default for framed and plain) or none; facts about formations count without it too; model: real ones from the notes and facts (notes, default), or with --natural also few (default) or many invented ones; none"},
    {"note-words", "FILE", "what words in the notes mean, one WORDS = SIGN a line, for example: baba = stalagmite"},
    {"relief", "F", "with --natural: how uneven the rock is, 0 to 3 (default 1)"},
    {"seed", "N", "with --natural: another number gives another variant (default 1)"},
    {"cell", "M", "grid spacing of the model in metres (default: by size)"},
    {"units", "m|cm", "unit of the distances and LRUDs in the table"},
    {"lrud-at", "to|from", "the station that LRUDs of a line belong to (default to)"},
    {"lrud-axis", "bisector|shot", "how left and right were measured: along the bisector of two shots (default), or square to the shot"},
    {"prefix", "NAME", "station prefix of this survey"},
    {"at", "[STATION] LAT LON [ELEV]", "kml: where a station is (default the entrance): degrees with decimals, WGS 84; goes before the fact coordinates"},
    {"decl", "DEG", "magnetic declination of this survey, east positive (see declination); export kml: for surveys that give none themselves"},
    {"zero", "STATION", "heights count from this station, for example the entrance (default: the highest station)"},
    {"assumed", 0, "nobody confirmed this yet: every output that uses it says so"},
    {"remove", 0, "delete this fact"},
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
    {"cuts", "PROJECT", 1, 1, cmdCuts, COMPILE_OPTS "component sketch note-words ", "Read", "stations worth a cross section, best first, with their notes and the reasons"},
    {"segments", "PROJECT", 1, 1, cmdExport, REVIEW_OPTS, "Read", "segment tree with length, depth and counts"},
    {"report", "PROJECT vectors|stations|notes|flags|locations [FILE]", 2, 3, cmdExport, REVIEW_OPTS "latlon decimals force ", "Read", "the text reports of Walls"},
    {"export", "PROJECT svg|pdf|png|emf|eps|kml|shp|wrl|sef OUTPUT", 3, 3, cmdExport,
     REVIEW_OPTS "latlon force title layers view profile gradient width center page grid grid-sub label-size note-size title-size decimals merge merge2 "
     "adjustable types flat grid-cells vertical-scale keep-prefixes all-sef vertical-distance dpi tile overlap at decl lang ", "Convert", "map, Google Earth (kml), shapefiles, 3D model or SEF"},
    {"import", "FILE.sef|.mak|.dat|.gpx|/dev/ttyUSB0 NEW.wpj", 2, 2, cmdImport, " keep-colons combine attach-source gps near track-break gps-csv ", "Convert", "SEF, Compass or GPX data, or a download from a Garmin GPS, to a new Walls project"},
    {"map", "PROJECT OUT.svg|.pdf|.png|.emf|.eps", 2, 2, cmdMap, COMPILE_OPTS "dpi tile overlap format antet cuts cut-content legend slope overview detail detail-page around survey-line component force title place team date page scale views section start zero grid sketch symbols lang no-walls formations note-words ",
     "Draw", "sheet to scale: plan and section, passage outline, sketch, symbols, title block; layers for Affinity or Inkscape"},
    {"model", "PROJECT|FILE.3d OUT.html|.glb|.obj|.stl", 2, 2, cmdModel, COMPILE_OPTS "component force scale features cell natural formations note-words sketch relief seed title lang ",
     "Draw", "3D model of the passage, estimated from the LRUDs; .html opens in any browser"},
    {"render", "FILE.svg OUT.pdf|.png|.emf|.eps", 2, 2, cmdRender, " force dpi tile overlap ", "Draw", "any SVG at its true size, for example a map finished in Affinity"},
    {"print", "FILE.svg|.pdf", 1, 1, cmdRender, " printer copies tile overlap ", "Draw", "print at true size (needs CUPS)"},
    {"facts", "PROJECT", 1, 1, cmdSettings, "", "Facts", "what is known beyond the survey: entrance, coordinates, words, formations, title block"},
    {"fact", "PROJECT KEY [VALUE]", 2, 3, cmdSettings, " branch assumed remove force ", "Facts",
     "store or change one: entrance | coordinates | \"word WORDS\" | \"formation STATION SIGN\" | \"station STATION\" hanging | \"sheet KEY\" | \"map OPTION\"\n                  value of a formation: yes | hide | big | height M | radius M | at EAST,NORTH, together if needed"},
    {"enter", "PROJECT SURVEY TABLE.csv|-", 3, 3, cmdEnter, " units lrud-at lrud-axis prefix decl date team title to after force write no-check ",
     "Survey data", "a table copied from the notebook: From,To,Distance,Clino,Compass,L,R,U,D,Note"},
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
        fputs("speleokit - cave survey from the notebook to the map and 3D model (reads Walls projects)\n\n"
              "usage: speleokit COMMAND ARGUMENTS [OPTIONS]      speleokit help COMMAND shows its options\n", f);
        const char *group = "";
        for (const Spec &s : specs) {
            if (strcmp(group, s.group)) fprintf(f, "\n%s:\n", group = s.group);
            fprintf(f, "  %-13s %-46s\n                  %s\n", s.name, s.usage, s.help);
        }
    }
    else fprintf(f, "usage: speleokit %s %s\n%s\n", only->name, only->usage, only->help);
    fputs(only ? "\noptions:\n" : "\noptions of every command:\n", f);
    for (const Option &o : options) {
        if (only ? !accepts(*only, o.name) : !accepts(Spec{"", "", 0, 0, 0, " ", "", ""}, o.name)) continue;
        std::string left = std::string("--") + o.name + (o.value ? std::string(" ") + o.value : "");
        fprintf(f, "  %-28s %s\n", left.c_str(), o.help);
    }
    if (!only) fputs("\nexit codes: 0 ok, 1 survey errors, 2 usage, 3 failure, 4 not found\n", f);
}
#endif
