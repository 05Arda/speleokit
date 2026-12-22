// What people know about a cave beyond the survey, in PROJECT.kit next to PROJECT.wpj: entrance, coordinates, what words in the
// notes mean, corrections of formations, title block. One fact a line, changed with "speleokit fact".
#ifndef SPELEOKIT_SETTINGS_H
#define SPELEOKIT_SETTINGS_H
#include <string>
#include <vector>

struct Setting {
    std::string group, name, value;   // entrance, coordinates, word, formation, station, sheet or map; "baba"; "big"
    std::string branch;               // only for this book or survey, "" for all
    bool assumed = false;             // nobody confirmed it: the line starts with ?
    long line = 0;
    std::string label() const { return (branch.empty() ? "" : "@" + branch + " ") + group + (name.empty() ? "" : " " + name); }
};

struct Command;
struct Result;
struct Settings {
    std::string path;
    std::vector<Setting> all;
    bool loaded = false;
};

int loadSettings(Command &c);         // into c.settings, after loadProjectArg(); no file is no error
// Those that apply to the branch in use: first the general ones, then those of the branch.
std::vector<const Setting *> settingsFor(const Command &c, const std::string &group);
const Setting *settingFor(const Command &c, const std::string &group);   // the last of them, or null
void usedSetting(Command &c, const Setting &s);   // call where one takes effect: assumed ones are listed in the output
int mapFacts(Command &c, const std::vector<std::string> &names);   // "map NAME" facts for options that were not given
int hangingStations(Command &c, Result &r);   // "station NAME" facts into r.hanging; compile() calls it for what draws the passage
int cmdSettings(Command &c);          // fact, facts

// Checks of the values, where they are used.
std::string checkFormation(std::string &name, const std::string &value);   // formations.cpp; "" or what is wrong
std::string formationKey(const std::string &name);
std::string stationKey(const std::string &name);      // the same for a Turkish name read with the western code page
std::string checkWord(const std::string &name, const std::string &value);
std::string wordKey(const std::string &words);
std::string antetKey(const std::string &name);        // sheet.cpp; "" if unknown
std::string antetKeys();
struct Place { std::string station; double lat = 0, lon = 0, elev = 0; bool hasElev = false; };   // station "": the entrance
bool readPlace(const std::string &value, Place &p);   // "[STATION] LAT LON [ELEVATION]", WGS 84
#endif
