# walls-cli

A command line version of the [Walls](https://github.com/wallscavesurvey/walls) cave survey software. `wallsc` compiles
the original Walls sources on Linux and runs them without a graphical interface, so that scripts and LLM agents can
check, adjust, report, export and edit cave survey projects.

The guide for LLM agents is [AGENTS.md](AGENTS.md).

## Build

You need `clang`, `make` and 32-bit libraries (Arch: `lib32-glibc lib32-gcc-libs`).

    git clone --recurse-submodules https://github.com/05Arda/walls-cli
    cd walls-cli
    make -j
    make test

The result is `build/wallsc`, a static 32-bit x86 program that runs on x86 and x86-64 Linux.

The original sources are not in this repository: the submodule `walls/` points to
[wallscavesurvey/walls](https://github.com/wallscavesurvey/walls). If the submodule is empty, the Makefile looks for the
Walls sources in the parent directory.

## Use

    build/wallsc summary  "Project.wpj"
    build/wallsc check    "Project.wpj"
    build/wallsc loops    "Project.wpj" --limit 10
    build/wallsc stations "Project.wpj" --json
    build/wallsc export   "Project.wpj" svg map.svg
    build/wallsc export   "Project.wpj" shp out/cave
    build/wallsc import   old.mak new/project.wpj
    build/wallsc replace-lines "Project.wpj" SURVEY 12 "A1	A2	10.5	45	-5" --expect A1 --write

Commands that change an existing project only show a preview unless you add `--write`. When they write, they keep a
dated `.bak` copy of each changed file.

`build/wallsc help` lists all commands, and `build/wallsc help COMMAND` the options of one. Use `--encoding cp1254` for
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
| Replacements for Windows functions | `compat/`, `src/platform.c`, `src/win32_shim.cpp`: **new** |

The original files are never modified. The build adapts copies of some of them in `build/`; every adaptation is visible
in the `Makefile`:

- `PASCAL` becomes `__stdcall`, and a few type conversions that only MSVC accepts get a cast.
- `wall-wrl.cpp` uses a standard `va_list`.
- `expshp.cpp` shortens station prefixes to 8 characters. This fixes a bug: Walls copies longer ones into a field of
  10 bytes and overruns it.

## Verification

Compared with Walls 2.2.4.0 on Kaua North Maze (1493 vectors, 503 loops):

- The `.NTP` (2666 plot points) and `.NTN` records are byte-identical.
- The `.NTV` and `.NTS` records differ in 13 fields, by at most 2×10⁻¹⁵ m (the last bit).
- The statistics of the 1076 traverses that Walls displays (F-ratio, UVE, float and bridge status) and 42 shot rows are
  the same. The only difference: Walls adds a link number to the status of two traverses (`<FLT-006>`), `wallsc` does not.
- It takes about 30 ms and 13 MB of memory.

Compared with files that Walls exported from the survey KRMNDR:

- VRML is byte-identical.
- SVG at the same scale differs only in the date line and by 0.001 units, from rounding of the scale.

**Not compared with Walls output:** shapefiles, SEF, SVG merging, text reports, segment statistics, and SEF and Compass
import. These run, and a SEF round trip of Kaua keeps all 1493 vectors and 990 stations (length differs by 6 mm).

## Limits

- Linux on x86 or x86-64 only. The engine contains 32-bit x86 assembly and assumes a 32-bit `long`; ARM and macOS
  would need those parts rewritten. A Windows build has not been tried.
- No GPS download, printing, bitmaps, metafiles or color gradients. Profile views cannot be exported to SVG, as in
  Walls 2.2.4.
- The Walls repository has no license file. Ask its owners before you distribute builds.
