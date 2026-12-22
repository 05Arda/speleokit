# SpeleoKit

Cave survey from the notebook to the finished map and 3D model, for the command line and for LLM agents. `speleokit` checks and
adjusts surveys, draws maps to scale, and shows the cave in the browser. It needs no graphical interface.

- **Data in**: notebook tables, Walls projects, SEF, Compass, Survex `.3d`, GPX, Garmin GPS
- **Survey**: loop closure, blunder search, declination and UTM, reports, editing with a preview of every change
- **Maps**: plan and (unrolled) section with outline, sketch, symbols and title block; SVG, PDF, PNG, EPS, EMF, printing at true scale. Two template
  sheets (framed, or plain with logo and watermark), and template files to change their looks or make new ones
- cross sections of the galleries on every map: at chosen stations or at all, estimated from LRUDs and wall shots or as drawn in the notebook, with the
  ground, water, rocks and formations known there; `cuts` lists the stations worth one, those that the notes ask for first
- stalagmites, boulders, guano and water from the station notes and the notebook sketch, at their place on the map and in the 3D model
- **Google Earth**: entrance, survey line, stations and passage outline on the satellite picture (KML)
- corrections in plain words: "the stalagmite at c2 is 3 m high", "there is no guano" become facts that every later map and model follows
- **3D**: a page that opens in any browser, Blender, 3D printing, and an optional rock-like illustration between the measured points

It grew out of [Walls](https://github.com/wallscavesurvey/walls), the cave survey software by David McKenzie, and still compiles the
original Walls sources for the calculation, so results agree with Walls (exceptions are listed below). It is a separate project, not made
or endorsed by the authors of Walls. Until December 2026 it was called walls-cli, with the command `wallsc`.

The guide for LLM agents is [AGENTS.md](AGENTS.md).

## Build

You need `clang`, `make` and 32-bit libraries (Arch: `lib32-glibc lib32-gcc-libs`).

    git clone --recurse-submodules https://github.com/05Arda/speleokit
    cd speleokit
    make -j
    make test

PDF, PNG, EPS and EMF output also needs the program `rsvg-convert` when it runs (Arch: `librsvg`, Debian and Ubuntu: `librsvg2-bin`,
Fedora: `librsvg2-tools`), and `print` needs CUPS. Everything else works without them.

The result is `build/speleokit`, a static 32-bit x86 program that runs on x86 and x86-64 Linux.

The original sources are not in this repository: the submodule `walls/` points to
[wallscavesurvey/walls](https://github.com/wallscavesurvey/walls). If the submodule is empty, the Makefile looks for the
Walls sources in the parent directory.

## For LLM agents

[AGENTS.md](AGENTS.md) is the guide. For Claude Code, install the skill once, from the repository folder:

    ln -s "$PWD/skills/speleokit" ~/.claude/skills/speleokit

## Use

    build/speleokit summary  "Project.wpj"
    build/speleokit check    "Project.wpj"
    build/speleokit loops    "Project.wpj" --limit 10
    build/speleokit stations "Project.wpj" --json
    build/speleokit export   "Project.wpj" svg map.svg
    build/speleokit export   "Project.wpj" svg side.svg --profile --view 40 --gradient depth
    build/speleokit export   "Project.wpj" shp out/cave
    build/speleokit export   "Project.wpj" kml cave.kml
    build/speleokit cuts     "Project.wpj" --limit 20
    build/speleokit enter    "Project.wpj" PAGE1 page1.csv --units cm --write
    build/speleokit map      "Project.wpj" sheet.svg --scale 1:200 --sketch sketch.txt
    build/speleokit map      "Project.wpj" sheet.pdf --format framed --antet antet.txt
    build/speleokit map      "Project.wpj" sheet.pdf --format plain --page A1 --detail 1:500   # overview and detail sheets
    build/speleokit render   sheet.svg sheet.pdf --tile A4
    build/speleokit model    "Project.wpj" cave.html --natural
    build/speleokit model    survex.3d cave.html
    build/speleokit import   old.mak new/project.wpj
    build/speleokit import   track.gpx surface/project.wpj
    build/speleokit replace-lines "Project.wpj" SURVEY 12 "A1	A2	10.5	45	-5" --expect A1 --write

Commands that change an existing project only show a preview unless you add `--write`. When they write, they keep a
dated `.bak` copy of each changed file.

`build/speleokit help` lists all commands, and `build/speleokit help COMMAND` the options of one. Use `--encoding cp1254` for
projects with Turkish text (the default is cp1252).

## What is original and what is new

| Part | Source |
|---|---|
| `.srv` parser, `.wpj` tokenizer | `Walls32/wall-srv.cpp`, `trx_str/cfg.c` |
| Declination, datums, UTM | `wallmag.cpp`, `gpslib`, `res/igrf.bin` |
| Loop adjustment | `Walls32/wallnet` |
| Files and database | `dbf_file`, `trx_file`, `trx_csh` |
| SVG, shapefile, VRML and SEF writers | `wallsvg`, `wallshp`, `wall-wrl.cpp`, `wallexp` (DLLs in Walls) |
| Application side of exports and reports | `expshp.cpp`, `expwrl.cpp`, `expsef.cpp`, `seglist.cpp`, `lrudshp.cpp`, `hull2d.cpp`, and the parts of `plotlrud.cpp` and `seghier.cpp` without drawing code |
| SEF and Compass import | `wallsef`, `wallcss` (DLLs in Walls) |
| Messages and report formats | string table of `Walls.rc` |
| Compile sequence, statistics | `src/engine.cpp`: **port** of `compile.cpp` without MFC |
| Project tree | `src/project.cpp`: **port** of the logic in `Prjdoc.cpp` |
| Segment tree, replacements for window classes | `src/review.cpp`, `compat/review/review_shim.h`: **new** |
| Project and survey editing, geographic commands | `src/edit.cpp`, `src/geo.cpp`: **new** (calculations by `wallmag.cpp`) |
| Notebook tables, map sheet, Google Earth, 3D model | `enter` in `src/edit.cpp`, `src/map.cpp`, `src/kml.cpp`, `src/sheet.cpp`, `src/detail.cpp`, `src/style.cpp`, `src/cuts.cpp`, `src/cutfill.cpp`, `src/cutplaces.cpp`, `src/model.cpp`, `src/shape.cpp`, `src/halls.cpp`, `src/smooth.cpp`, `src/natural.cpp`, `src/survex.cpp`, `src/viewer.html`: **new**; they use the stations and LRUDs that the engine computed |
| Colors by depth, date and F-ratio | `Gradient.cpp`; its setup in `src/review.cpp` follows `compile.cpp` and `graphics.cpp` |
| GPS data to a project, Garmin download | `wallgps.c`, `garmin.c`, `gpsutil.c`; serial port and GPX reader in `src/gps_port.c`, `src/gps.cpp`: **new** |
| PDF, PNG, EPS, EMF, tiled sheets, printing | `src/render.cpp`: **new**; `rsvg-convert` interprets the SVG |
| Replacements for Windows functions | `compat/`, `src/platform.c`, `src/win32_shim.cpp`: **new** |

The original files are never modified. The build adapts copies of some of them in `build/`; every adaptation is visible
in the `Makefile`:

- `PASCAL` becomes `__stdcall`, and a few type conversions that only MSVC accepts get a cast.
- `wall-wrl.cpp` uses a standard `va_list`.
- `wall-srv.cpp` is corrected where it loses or misdirects passage dimensions (`src/wall-srv.sed` lists every change). Stations, lengths and loop
  adjustment are not affected. **LRUDs can therefore differ from Walls:**
  - A bisector LRUD (`LRUD=TB`, `FB`) survives a wall shot, an LRUD-only line, `#UNITS LRUD=` or a vertical shot after it.
  - Its direction comes from the shot that carries the passage on, not from the next line of the file: at a junction from the main passage, at the
    end of a branch from the branch itself.
  - Up and down are kept where left and right are both zero.
  - A facing azimuth given as fifth value gets declination and grid convergence like any compass reading.
  - A wall shot measured from the wall to the station gets its height the right way up.

  `check` lists the lines where the Walls program gives another bisector.
- `expshp.cpp` and `wallsvg.cpp` can draw a profile: distance along the page and elevation take the place of east and north. Walls cannot.
- `wallgps.c` and `gpsutil.c` are corrected: Walls dates GPS tracks a day early, and places points of the southern hemisphere wrongly.
- `expshp.cpp` shortens station prefixes to 8 characters. This fixes a bug: Walls copies longer ones into a field of
  10 bytes and overruns it.

## Verification

Compared with Walls 2.2.4.0 on Kaua North Maze (1493 vectors, 503 loops):

- The `.NTP` (2666 plot points) and `.NTN` records are byte-identical.
- The `.NTV` and `.NTS` records differ in 13 fields, by at most 2×10⁻¹⁵ m (the last bit).
- The statistics of the 1076 traverses that Walls displays (F-ratio, UVE, float and bridge status) and 42 shot rows are
  the same. The only difference: Walls adds a link number to the status of two traverses (`<FLT-006>`), `speleokit` does not.
- It takes about 30 ms and 13 MB of memory.

Compared with files that Walls exported from the survey KRMNDR:

- VRML is byte-identical.
- SVG at the same scale differs only in the date line and by 0.001 units, from rounding of the scale.

**Not compared with Walls output:** shapefiles, SEF, SVG merging, text reports, segment statistics, and SEF and Compass
import. These run, and a SEF round trip of Kaua keeps all 1493 vectors and 990 stations (length differs by 6 mm).

**New and only checked on their own:** profile SVGs (coordinates checked against the station list), color gradients (the original color code, but
not compared with a Walls screen; reading colors that Walls saved in an `.NTAC` file was not tried with a real one), the GPS download (with a
simulated Garmin receiver, not a real one), EMF (opened in LibreOffice), and printing (with a stand-in for `lp`, not on a printer).

Wall shots of neighbouring stations are joined to halls and high galleries, on maps and in the model. A single shot up a chimney or down a pit
stays a tapering shaft of guessed width, and a station far above the ground stands on guessed blocks or a ledge; the output lists both.
`model --natural` is an illustration: curved walls, level floors, uneven rock and formations. It keeps to the measured
points (the output counts how many the wall goes through and misses), everything else is invented, and the page and the `.glb` say so.

The map sheet and the 3D model have no counterpart in Walls. Their walls pass through the measured LRUD points; between stations they are
interpolated. The `.glb` was opened in Blender 5.3; the sheet has not been opened in Affinity yet.

## Limits

- Linux on x86 or x86-64 only. The engine contains 32-bit x86 assembly and assumes a 32-bit `long`; ARM and macOS
  would need those parts rewritten. A Windows build has not been tried.
- `model` reads `.3d` files of Survex in format 8 (Survex 1.2.7 and later). Many programs write them without passage dimensions; then there is only a line.
- EMF has no transparency and no pictures: transparent parts become opaque, a sketch photo is left out.
- The GPS download speaks the serial Garmin protocol only. Newer receivers give their `.gpx` files as a USB drive.
- In a profile, passages are shown by their up and down measurements (`--layers +lruds`), not as an outline. `map` draws outlines.
- The Walls repository has no license file. Ask its owners before you distribute builds.
