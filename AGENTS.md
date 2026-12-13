# wallsc: guide for LLM agents

`wallsc` is the Walls cave survey program without its windows: it compiles projects (`.wpj` + `.srv`), reports,
exports, imports and edits them, using the original Walls source code.

    wallsc COMMAND PROJECT.wpj [ARGUMENTS] [OPTIONS]      wallsc help COMMAND lists the options

Pass `--json` when you parse the output. Pass `--encoding cp1254` for Turkish projects (default cp1252).
Envelope: `{schema_version, command, ok, exit_code, project, summary, diagnostics[], data{}}`.
Exit codes: 0 ok, 1 survey errors, 2 usage, 3 failure, 4 not found.

## Read

| command | answers |
|---|---|
| `tree` | books, surveys, attached files; which are detached or missing (no compile) |
| `check` | errors and warnings with file, line, column |
| `summary` | totals, datum/UTM zone, components, loop systems, surveys |
| `stations [TEXT]` | adjusted coordinates in metres; `--latlon` adds latitude and longitude |
| `station NAME` | coordinates, shots, notes, flags, LRUD of one station |
| `distance A B` | straight-line distance, grid azimuth, inclination |
| `shots [SURVEY]` | measured and adjusted vectors, distance/azimuth/inclination, date, segment, file line |
| `loops`, `loop ID` | traverses, worst F-ratio first; shots of one and what each would have to change |
| `notes`, `flags`, `lrud` | annotations |
| `segments` | length, vertical extent and counts for every book, survey and `#SEG` segment |
| `report KIND [FILE]` | the text reports of Walls: vectors, stations, notes, flags, locations |

`--branch NAME` compiles one book or survey only. `--segment PATH` (from `segments`) limits reports, shapefiles and
VRML to a part of the result. `--float 12,15v` answers "what if these traverses were left out of the adjustment"
(ids from `loops`; `h`/`v` for one dimension; a traverse that already floats is put back in). Nothing is saved.

## Convert

    wallsc export P.wpj svg map.svg [--view 0] [--width 300] [--layers +prefixes,-grid] [--color vectors=FF0000]
    wallsc export P.wpj svg map.svg --merge drawing.svg --adjustable     # walls drawn in an SVG editor follow the survey
    wallsc export P.wpj shp out/cave [--types vectors,stations,notes,flags,walls] [--latlon]
    wallsc export P.wpj wrl cave.wrl          # 3D model
    wallsc export P.wpj sef cave.sef
    wallsc import cave.sef|cave.mak|cave.dat newdir/cave.wpj             # newdir must be empty or new

- Existing files are only replaced with `--force`.
- The colors that Walls saved for the project (`.NTA`) are used unless `--no-style` is given. The default background is black.
- `shp` needs a branch with a reference and `grid=on`, and `#FIX` points in UTM to land in the right place.
- A SEF round trip keeps stations and lengths, not variance settings or floated traverses.

## Change

Every command below only shows the change, with the survey compiled before and after. Add `--write` to make it.
A timestamped `.bak` is kept next to each changed file. A change that adds survey errors is not written
(`--no-check` overrides this). Encoding and line ends are preserved.

    wallsc show P.wpj SURVEY [--lines 10-20]
    wallsc search P.wpj TEXT [SURVEY|BOOK]          # --word --regex --match-case
    wallsc insert-lines P.wpj SURVEY 12|end "A1<TAB>A2<TAB>10<TAB>45<TAB>-5" ...     # one argument per line, - = stdin
    wallsc replace-lines P.wpj SURVEY 12-13 "..." --expect "A1"
    wallsc delete-lines P.wpj SURVEY 12 --expect "A1"
    wallsc replace P.wpj OLD NEW [SURVEY|BOOK] --word
    wallsc new P.wpj "Title"
    wallsc add P.wpj book|survey|file NAME "Title" [--to BOOK] [--after ITEM] [--create]
    wallsc set P.wpj ITEM title=... name=... path=... options=... state=attached|detached units=feet|meters
                          segment=on|off reference=LAT,LON[,ELEV]|none|inherit grid=on|off|inherit dates=on|off|inherit ...
    wallsc move P.wpj ITEM --to BOOK [--after ITEM]
    wallsc remove P.wpj ITEM                        # only from the project; files stay

- Find the line of a shot with `shots` or `station`, look at it with `show`, then edit it with `--expect` so that a
  shifted line number cannot hit the wrong shot. The meaning of the columns depends on the `#UNITS` lines above it.
- `replace` is textual. Renaming station `3` also hits the number 3: read the preview before `--write`, or edit lines.
- Survey names have up to 8 characters and are unique in the project. Use `BOOK/ITEM` if a title is ambiguous.
- `dates=on` derives declination from `#DATE` and the reference; `grid=on` makes coordinates relative to UTM north.
- Do not edit a project that is open in the Walls window: it would overwrite the change when it saves.

## Geography

`declination LAT LON YYYY-MM-DD`, `utm LAT LON`, `latlon EAST NORTH ZONE`, `datums`; `--from-datum` and `--datum` convert.

## Reading the results

- `loops`: a large F-ratio marks a traverse that disagrees with the rest of its loop system. `uve_*` is the unit variance
  without that traverse. `loop ID` shows which single shot could explain the misclosure: a hint, not proof of a blunder.
- `status_*`: `float` (left out of the adjustment), `bridge` (not part of a loop in that dimension), `fixed` (cannot move).
- Stations with prefixes are written `PREFIX:NAME`. `<REF>` is the datum origin, so a shot from `<REF>` is a `#FIX`.
- `fixed: yes` means tied to `#FIX` control. It does not prove that the coordinates are right.

## Not available

GPS download, printing, bitmaps and metafiles, color gradients, profile views in SVG (Walls cannot export them either).
