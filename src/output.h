// Command context and output in text, CSV or JSON.
#ifndef SPELEOKIT_OUTPUT_H
#define SPELEOKIT_OUTPUT_H
#include <stdio.h>
#include "app.h"
#include "settings.h"

extern bool looksTurkish;                     // it probably should be
extern bool turkish;                          // ANSI text is cp1254 instead of cp1252

std::string text(const std::string &s);       // file text (ANSI or UTF-8) to UTF-8
std::string ansi(const std::string &utf, bool &ok);   // and back; ok = false if a character does not exist there
std::string quoted(const std::string &s);     // JSON string literal
std::string num(double v, int decimals = 3);
std::string opt(double v, int decimals = 2);  // "" if negative
std::string str(long v);

struct Table {
    const char *key;                 // name in JSON
    std::vector<std::string> cols;   // a leading '#' marks a numeric column
    std::vector<std::vector<std::string>> rows;
};

struct Output {
    std::string command, project;
    std::vector<std::pair<std::string, std::string>> summary;   // value is a JSON literal
    std::vector<Table> tables;
    std::vector<Diag> diags;
    int code = 0;
};

void printDiags(const std::vector<Diag> &diags, FILE *f);
void print(const Output &o, bool json, bool csv);

struct Command {
    std::string name;
    std::vector<std::string> args;                 // after the command name
    std::map<std::string, std::string> opts;       // without the dashes; "" for switches
    bool json = false, csv = false, printed = false;
    Output out;
    Project prj;

    bool has(const char *o) const { return opts.count(o) != 0; }
    std::string get(const char *o, const std::string &dflt = "") const { auto i = opts.find(o); return i == opts.end() ? dflt : i->second; }
    double number(const char *o, double dflt) const { auto i = opts.find(o); return i == opts.end() ? dflt : atof(i->second.c_str()); }
    std::string arg(size_t i) const { return i < args.size() ? args[i] : ""; }
    int fail(const std::string &msg, int code);    // reports an error and returns the exit code
    int loadProjectArg();                          // args[0]; 0 if loaded
    int compile(CompileOptions &o, Result &r);     // the branch chosen with --branch; 0 if compiled without errors
    const Node *branch = nullptr;
    Settings settings;                             // see loadSettings()
};

// Exit codes
const int OK = 0, SURVEY_ERRORS = 1, USAGE_ERROR = 2, FAILURE = 3, NOT_FOUND = 4;

std::string stationName(const Result &r, long id);

int cmdQuery(Command &c);      // main.cpp
int cmdExport(Command &c);     // export.cpp: export, report, segments
int cmdImport(Command &c);
int cmdProject(Command &c);    // project.cpp editing commands
int cmdEdit(Command &c);       // edit.cpp: survey files
int cmdEnter(Command &c);      // edit.cpp: a notebook table
int cmdGeo(Command &c);        // geo.cpp
int cmdRender(Command &c);     // render.cpp: render, print
bool isDrawing(const std::string &path);      // .pdf, .png, .eps, .emf
bool readDrawing(const std::string &path, std::string &svg);
int writeDrawing(Command &c, const std::string &svg, const std::string &dir, const std::string &path);
int importGps(Command &c, const std::string &in, const std::string &wpj);   // gps.cpp
int cmdMap(Command &c);        // map.cpp
int cmdCuts(Command &c);       // cutplaces.cpp
int cmdModel(Command &c);      // model.cpp
#endif
