# speleokit: guide for LLM agents

`speleokit` takes a cave survey from the notebook to the map and the 3D model. Its projects are Walls projects (`.wpj` + `.srv`), and the
original Walls source code does the calculation. The older name of the command is `wallsc`.

    speleokit COMMAND PROJECT.wpj [ARGUMENTS] [OPTIONS]      speleokit help COMMAND lists the options

Pass `--json` when you parse the output. Pass `--encoding cp1254` for Turkish projects (default cp1252).
Envelope: `{schema_version, command, ok, exit_code, project, summary, diagnostics[], data{}}`.
Exit codes: 0 ok, 1 survey errors, 2 usage, 3 failure, 4 not found.

## From the notebook to the map

The usual job: photos of notebook pages in, a map sheet and a 3D model out.

1. **Copy the table** from the photo into a CSV file, one line per row, exactly as written:

       From,To,Distance,Clino,Compass,L,R,U,D,Note
       -,0,,,,40,90,10,120,end room
       0,1,520,+20,310,110,180,260,30,end of rope
       1,1a,300,-10,230,20,60,450,610,narrow
       1a,ws,500,-60,280,,,,,ws
       1,2,700,+50,330,90,250,inf,400,anchor

   - Turkish headers work (F,T,Uzak,Klino,Pusula,L,R,U,D,Not). Skip crossed-out readings; a blank or `-` is a missing one.
   - `ws` (wall shot) as To: a point measured without going there. It is not a station.
   - `inf` or `sonsuz`: open, out of range.
   - **Put `?` after every reading you are not sure of** (`300?`). It becomes a warning and a comment in the survey. Ask the
     surveyors about those, do not guess silently.
   - Names: `0, 1, 2` is the main passage, `1a` or `13A1, 13A2` branches off at 1 or 13.
   - Notebooks usually hold centimetres: then give `--units cm`.
2. **Enter it**: `speleokit new cave.wpj "Cave"`, then
   `speleokit enter cave.wpj PAGE1 page1.csv --units cm --date 2026-01-31 --team "A, B"`. Read the warnings, compare the preview with
   the photo line by line, then repeat with `--write`. One survey per page or team; stations of the same name join.
   - The page should say where and how LRUDs were measured. Defaults: at the To station (`--lrud-at to`), along the bisector
     (`--lrud-axis bisector`). Otherwise `--lrud-at from`, `--lrud-axis shot`.
   - Teams that reuse station names need `--prefix K1`; the shared station is then written `K1:17` in the other table.
   - North: `speleokit declination LAT LON DATE` gives the value for `--decl`.
3. **Check it**: `check`, `loops` if there are any, and the shape in `map`. Frequent mistakes: left and right swapped, compass turned by
   180 degrees, LRUDs assigned to the wrong station.
4. **Trace the sketch** into a text file (below) and draw the sheet:
   `speleokit map cave.wpj cave.svg --lang tr --place "..." --date ... --team "..." --sketch sketch.txt --symbols DIR`.
   Render it (`rsvg-convert -w 1600 cave.svg -o cave.png`), look at it next to the photo, and correct.
5. **PDF, PNG or paper**: `map` also writes `.pdf`, `.png`, `.eps` and `.emf`. For a sheet finished in Affinity, export it there as SVG and use
   `render` (below).
6. **Finish in Affinity**: open the SVG; grid, outline, sketch, centreline, stations, labels and symbols are separate layers, in millimetres at scale.

### Sketch file

    view section                       # or plan; what follows belongs to this view
    image page1.jpg 1000x1400          # optional; the size is that of the picture YOU measured the points in
    station 4 200,900                  # where a station is on the picture: x,y in pixels, y down. At least two per view
    station 0 800,1300
    wall 220,860 250,880 300,930      # smooth line through the points; "closed" as first word closes it
    symbol anchor 2:0,0 size=3 turn=45 # 2:0,0 is station 2 plus metres to the right and up on the page
    text 500,800 open chimney

- Lines: `wall presumed line contour ceiling step water block`. `step` has its ticks on the right of the drawing direction, the low side.
- A sketch drawn from memory is distorted. It is turned and scaled to the given stations, then bent so that they match exactly, so
  give every station that you can place. `*_sketch_misfit_m` says how far it had to be bent; a warning means names, view or
  `--section` direction are probably wrong. Do not invent station positions: say which ones you estimated.
- Symbols: stalactite stalagmite column flowstone curtain straws gours boulders gravel clay water arrow draught entrance anchor pit continues.
  `--symbols DIR` adds or replaces them with `DIR/NAME.svg`.
- If the sketch has `wall` lines, the outline estimated from LRUDs is only a thin dashed reference.

### Sheet

`--section 130` is the direction to the right on the section, `--section unrolled --start 0` the passage unrolled along its course (Walls itself
cannot do that). `--scale 1:200 --page A3` fix the scale and paper; otherwise they are chosen. `--zero STATION` sets height 0, for example the entrance.

### 3D model

    speleokit model cave.wpj cave.html [--lang tr]                   # one file, opens in any browser; click a station to go inside
    speleokit model cave.3d cave.html                                # a Survex file; without LRUDs in it only the line
    speleokit model cave.wpj cave.glb [--features features.txt]      # Blender, web viewers; also .obj
    speleokit model cave.wpj cave.stl --scale 1:200                  # 3D printing, millimetres

A closed surface around the shots, LRUDs and wall shots, coloured by height. In the .glb every station is a named empty (`Station 1a`), so more
can be modelled in Blender at the right place. `--features` adds what the photos or sketch show, one per line: `KIND STATION EAST,NORTH SIZE...`
in metres from the station; formations find floor and roof themselves.

    room 3 0,0 4 3 2            # radii east, north, up
    column 3 1.5,0 0.3          # radius
    stalactite 3 -1,0.5 1.2 0.2 # length, radius; also stalagmite
    boulder 3 0,-2 0.6          # radius

`--natural` shapes the passage like a real cave: it bends through the stations, has a level floor and uneven rock, and turns four or more wall shots
around a station into one chamber (without it they are separate tubes). `--formations none|few|many` adds invented stalactites, stalagmites, columns and
boulders, never in a measured line. `--relief 0..3` is the unevenness, `--seed N` another variant; the same seed gives the same cave.

- Only stations, LRUD points and wall shots are measured. Tell the user that the rest is invented, and never take volumes, widths or formations from it.
- `points_missed` counts measured points the wall does not reach. If it is not 0, look for a wrong LRUD first.
- For known formations use `--features`, with `--formations none` if nothing else should be shown.
- Without `--branch`, only the largest connected part is in the model: make one file for each survey that is not connected.

Between stations the model is interpolation, and where nobody measured it repeats the neighbouring station (a warning names those). Tell the user
that volume and walls are estimates. More LRUDs and wall shots make it better.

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

    speleokit export P.wpj svg map.svg [--view 0] [--width 300] [--layers +prefixes,-grid] [--color vectors=FF0000]
    speleokit export P.wpj svg map.svg --merge drawing.svg --adjustable     # walls drawn in an SVG editor follow the survey
    speleokit export P.wpj svg side.svg --profile [--view 40]               # from the side, looking towards 40 degrees
    speleokit export P.wpj svg map.svg --gradient depth|date|error          # also for shp; the output gives the range and its colors
    speleokit export P.wpj pdf|png|emf|eps map.pdf [options of svg]         # or: map P.wpj sheet.pdf
    speleokit render any.svg out.pdf|.png|.emf|.eps [--dpi 300] [--tile A4 --overlap 20]
    speleokit print sheet.svg|.pdf [--tile A4] [--printer NAME] [--copies 2]
    speleokit export P.wpj shp out/cave [--types vectors,stations,notes,flags,walls] [--latlon]
    speleokit export P.wpj wrl cave.wrl          # 3D model
    speleokit export P.wpj sef cave.sef
    speleokit import cave.sef|cave.mak|cave.dat newdir/cave.wpj             # newdir must be empty or new
    speleokit import track.gpx|/dev/ttyUSB0 newdir/gps.wpj [--gps waypoints|tracks] [--near CAVE,500]

- Existing files are only replaced with `--force`.
- The colors that Walls saved for the project (`.NTA`) are used unless `--no-style` is given. The default background is black;
  for paper add `--no-style --color background=FFFFFF,labels=000000,markers=000000,notes=000000`.
- `--gradient error` colors shots by the F-ratio of their loop: cyan is not in a loop, green floated, yellow fixed, white good, red bad.
- With `--profile`, `--center` is ACROSS,UP as reported by an earlier export. `--layers +lruds` draws up and down at the stations, and the wall shots (in a plan: left and right). `--merge` only takes a drawing made with the same `--view`.
- `pdf`, `png`, `eps`, `emf` and `print` keep the true scale. `--tile` spreads a large drawing over sheets with crosses for joining them.
  They need `rsvg-convert`; the error message says how to install it. Ask the user before you `print`.
- GPS data becomes a project of its own: waypoints as `#FIX` points, tracks as shots, one survey for each UTM zone. `/dev/ttyUSB0` downloads from an
  older Garmin receiver with a serial cable. Newer ones show up as a USB drive with `.gpx` files. GPS heights are rough.
- `shp` needs a branch with a reference and `grid=on`, and `#FIX` points in UTM to land in the right place.
- A SEF round trip keeps stations and lengths, not variance settings or floated traverses.

## Change

Every command below only shows the change, with the survey compiled before and after. Add `--write` to make it.
A timestamped `.bak` is kept next to each changed file. A change that adds survey errors is not written
(`--no-check` overrides this). Encoding and line ends are preserved.

    speleokit show P.wpj SURVEY [--lines 10-20]
    speleokit search P.wpj TEXT [SURVEY|BOOK]          # --word --regex --match-case
    speleokit insert-lines P.wpj SURVEY 12|end "A1<TAB>A2<TAB>10<TAB>45<TAB>-5" ...     # one argument per line, - = stdin
    speleokit replace-lines P.wpj SURVEY 12-13 "..." --expect "A1"
    speleokit delete-lines P.wpj SURVEY 12 --expect "A1"
    speleokit replace P.wpj OLD NEW [SURVEY|BOOK] --word
    speleokit new P.wpj "Title"
    speleokit add P.wpj book|survey|file NAME "Title" [--to BOOK] [--after ITEM] [--create]
    speleokit set P.wpj ITEM title=... name=... path=... options=... state=attached|detached units=feet|meters
                          segment=on|off reference=LAT,LON[,ELEV]|none|inherit grid=on|off|inherit dates=on|off|inherit ...
    speleokit move P.wpj ITEM --to BOOK [--after ITEM]
    speleokit remove P.wpj ITEM                        # only from the project; files stay

- Find the line of a shot with `shots` or `station`, look at it with `show`, then edit it with `--expect` so that a
  shifted line number cannot hit the wrong shot. The meaning of the columns depends on the `#UNITS` lines above it.
- `replace` is textual. Renaming station `3` also hits the number 3: read the preview before `--write`, or edit lines.
- Survey names have up to 8 characters and are unique in the project. Use `BOOK/ITEM` if a title is ambiguous.
- `dates=on` derives declination from `#DATE` and the reference; `grid=on` makes coordinates relative to UTM north.
- Do not edit a project that is open in the Walls window: it would overwrite the change when it saves.

## Geography

`declination LAT LON YYYY-MM-DD`, `utm LAT LON`, `latlon EAST NORTH ZONE`, `datums`; `--from-datum` and `--datum` convert.

## Reading the results

- "The Walls program gets LRUDs at bisectors wrong here": `speleokit` uses the shot that carries the passage on (0, 1, 2 rather than the branch 1a), or at
  the end of a branch the shot itself. Walls takes whatever line comes next, and drops the LRUD if that is a wall shot or a vertical shot. So maps
  drawn in the Walls program differ. To get the same there, add the facing azimuth as fifth value: `<0.2,0.6,4.5,6.1,230>`.
- `loops`: a large F-ratio marks a traverse that disagrees with the rest of its loop system. `uve_*` is the unit variance
  without that traverse. `loop ID` shows which single shot could explain the misclosure: a hint, not proof of a blunder.
- `status_*`: `float` (left out of the adjustment), `bridge` (not part of a loop in that dimension), `fixed` (cannot move).
- Stations with prefixes are written `PREFIX:NAME`. `<REF>` is the datum origin, so a shot from `<REF>` is a `#FIX`.
- `fixed: yes` means tied to `#FIX` control. It does not prove that the coordinates are right.

## Not available

Screen features of Walls such as the interactive map and the gradient editor (`--color` and `--gradient` replace them).
