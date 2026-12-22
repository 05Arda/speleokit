# speleokit: guide for LLM agents

`speleokit` takes a cave survey from the notebook to the map and the 3D model. Its projects are Walls projects (`.wpj` + `.srv`), and the
original Walls source code does the calculation.

    speleokit COMMAND PROJECT.wpj [ARGUMENTS] [OPTIONS]      speleokit help COMMAND lists the options

Pass `--json` when you parse the output. Pass `--encoding cp1254` for Turkish projects (default cp1252).
Envelope: `{schema_version, command, ok, exit_code, project, summary, diagnostics[], data{}}`.
Exit codes: 0 ok, 1 survey errors, 2 usage, 3 failure, 4 not found.

## What to hand over

| the user wants | make |
|---|---|
| a map, nothing said about its look | the project's template if there is one (fact `map format` or a `.sheet` file); else `--format plain` with a title block; else the default format |
| a sheet with title block and legend in boxes | `--format framed` |
| a sheet with logo and watermark, no boxes | `--format plain` |
| "make it look different", a new template | a template file (below) |
| to finish it in Affinity or Illustrator | the `.svg` of the same command |
| to print or send | the `.pdf`; a `.png` to show in the chat |
| every cross section | a second file with `--cuts all`, or `fact P "map cuts" all` |
| a 3D model, "what does it look like" | `model P cave.html --lang tr` (add `--natural` only if asked for a realistic one, and say what is invented) |
| Google Earth, "where is it on the surface" | `export P kml cave.kml --lang tr` |
| Blender, 3D printing | `model` to `.glb` or `.stl` |
| GIS | `export P shp` |

"A map" from a Turkish user means the `.pdf`, `.svg` and `.png` of one sheet. One sheet per survey that is not connected (`--branch`).
Render and look at every sheet before you hand it over.

### Before you say a map is finished

- **On the sheet**: cave name, place, length and depth, survey date and surveyors, who drew it, scale bar, north arrow with its kind (magnetic,
  geographic or grid), legend, plan and section, cross sections with their places marked on the plan. `framed` adds coordinates with their datum,
  survey grade and archive number. What is blank is listed in the output: ask for it, never fill it in yourself.
- **Against the notebook**: left and right not swapped, no compass reading turned by 180 degrees, LRUDs at the right station, units (cm or m) right,
  every note's formation there, names of places there.
- **Told to the user**: walls between stations and cross sections without a drawing are estimates; which facts are assumed; which parts you guessed.

### Rules of the field, when the user asks or a page is unclear

- Azimuth is from magnetic north, clockwise; clino in degrees, positive upwards; turning right makes the azimuth grow (check it against the sketch).
- Every page should give team, date, cave name, the station LRUDs belong to and their axis. Ask for what is missing; without a date north cannot be
  corrected to true north.
- Main passage `0, 1, 2`; side branches by station and letter (`13A1, 13A2`, a second branch `13B1`).
- BCRA grade (`BCRA` in the title block): 3 is coarse (about 2.5 degrees, 0.5 m), 5 precise (under 1 degree, 1 cm). Class of the passage sizes:
  A from memory, B estimated, C measured at each station, D also between. **Only the surveyors can say it.**
- A project file name has up to 8 characters; keep Turkish letters out of file and folder names.
- A coordinate is worth nothing without its datum. `coordinates` and `#FIX` here are WGS 84; Turkish map sheets often use ED50 (`--from-datum`).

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
    station 4:left 170,915             # where the wall measured to the left of 4 is on the picture; also :right, in a section :up and :down
    wall 220,860 250,880 300,930      # smooth line through the points; "closed" as first word closes it
    symbol anchor 2:0,0 size=3 turn=45 # 2:0,0 is station 2 plus metres to the right and up on the page
    text 500,800 open chimney
    view cut 3                         # the cross section drawn at station 3
    wall 3:-2,0 3:-1,1.8 3:1.5,1 3:2,-0.8 3:-1.8,-0.9

- Lines: `wall presumed line contour ceiling step water block rope sling stream` (sling: red, a natural anchor; stream:
  wavy arrows in the drawing direction, downstream; `water` is an area, `block` a pillar of rock,
  `boulder` the outline of one big stone). `step` has its ticks on the right of the drawing direction, the low side.
- Ground: `area KIND x,y x,y ...` fills an area with a pattern, cut off at the walls; `floor KIND` fills the whole passage below the areas.
  Kinds: `soil gravel blocks flowstone clay guano bedrock lake`. `climate x,y 14.5 92` is a temperature (°C) and humidity (%).
- A sketch drawn from memory is distorted. It is turned and scaled to the given stations, then bent so that they match exactly, so
  give every station that you can place. `*_sketch_misfit_m` says how far it had to be bent; a warning means names, view or
  `--section` direction are probably wrong. Do not invent station positions: say which ones you estimated.
- Give `STATION:left` and `:right` wherever the sketch shows that wall: the drawn wall then runs through the measured point. A side measured as 0 is at
  the station. Leave out those that contradict the sketch, and tell the user which; so too a station whose place in the sketch folds the walls.
- Symbols: stalactite stalagmite column flowstone curtain straws gours crystal boulders gravel clay water spring arrow draught entrance anchor bolt pit continues guano soil.
  `--symbols DIR` adds or replaces them with `DIR/NAME.svg`.
- If the sketch has `wall` lines, the outline estimated from LRUDs is only a thin dashed reference.

### Cross sections

`map --cuts 3,7,12` (every format) marks the places on the plan and draws the sections in a layer of their own (`cut-marks`, `cross-sections`).
`--cuts auto` chooses up to four along the cave, the default of `framed` and `plain`; the default format has none unless you ask. `--cuts all` takes every
station with a complete LRUD in the order of the survey, `--cuts none` leaves out all.

- Up to 26 are called A-A', B-B'...; with `all`, or more than 26, they have the names of their stations on the plan and at the section.
- They wrap into rows. The sheet gets larger or its scale smaller to make room; with `--page` and `--scale` both given it may not fit (exit code 2).
  `cross_section_scale` in the output, and the heading on the sheet, tell when the sections have another scale than the sheet.
- Without a sketch a section is the LRUD with a smooth line between: an **estimate**. The legend and `cross_sections_estimated_from_lrud` say so.
- **If the notebook shows a section, draw it**: `view cut STATION` in the sketch file. Points are only `STATION:dx,dy`, metres from that station, dx to the
  right as seen looking along the survey (the side where R was measured), dy up. Words: `wall presumed line boulder water symbol text`. One `wall` goes around and closes
  itself; with a `presumed` line for the rest it stays open. It replaces the estimate, needs no LRUD, and is on the sheet without `--cuts`
  (`cross_sections_from_sketch`). Beside drawn sections the estimated ones are dashed.
- A side that differs from the LRUD by more than 0.5 m and 25 % is reported. Check first whether the section was drawn looking the other way
  (left and right swapped) or belongs to another station.
- A file with only `view cut` needs no `image` and no `station` lines. Said in words, "left 2 m, right 4 m, roof 3 m, a ledge high on the right", with 1 m down from the LRUD:

      view cut 3
      wall 3:-2,-1 3:4,-1 3:4,1.6 3:2.8,1.8 3:2.8,2.3 3:3.6,2.4 3:2,3 3:-1.4,2.8     # goes in and out again at the ledge

  Tell the user which part of it is your guess. It changes neither the plan nor the long section nor the 3D model.

### Sheet

`--section 130` is the direction to the right on the section, `--section unrolled --start 0` the passage unrolled along its course (Walls itself
cannot do that). `--scale 1:200 --page A3` fix the scale and paper; otherwise they are chosen. `--zero STATION` sets height 0, for example the entrance.

### Framed sheet

    speleokit map cave.wpj cave.pdf --format framed --antet antet.txt --sketch sketch.txt [--section unrolled] [--cuts 3,7,12]

A black and white sheet, always in Turkish, with fixed places: title on top; plan, cross sections and
long section on the left, with north and scale in the upper right corner of the plan (the drawing makes room for them); on the right only
legend, title block and archive number.
In a deep cave the long section stands beside the plan. A4 to A0, landscape. `--antet` is a text file; every line is optional:

    name = Example Cave
    province = Antalya
    district = Ibradi
    village = Urunlu
    mapsheet = O27-a1
    date = 10.05.2026
    surveyors = A. Yilmaz, B. Kaya
    drawnby = B. Kaya
    X = 4105230              # from the project if it is georeferenced, or the fact coordinates, if the entrance is known; X is the northing
    Y = 372110
    Z = 812 m
    Datum = ED50
    entrance = 0             # entrance station: height 0 of all depths
    mainend = 27             # station at the end of the main passage
    archive = 00001
    BCRA = 4D
    north = magnetic         # magnetic (mK), true (K) or grid (gK)

The keys also have Turkish names, which `fact "sheet KEY"` uses: ad il ilce koy pafta tarih olcenler cizenler giris anakolsonu arsiv kuzey.
The words printed on the sheet are Turkish; write names with their Turkish letters.

- Unknown fields stay blank and are listed in the output.
  **Ask the user for them; never invent a place, coordinate, archive number or name.**
- Length, deepest and highest point, passage heights (^), depths (boxed), sloping floor (arcs, from the shots) and cross sections are drawn from
  the survey. Cross sections are the LRUDs with a smooth line between: estimates, like the walls.
- `--cuts` names the stations for cross sections (see above); without it up to four are chosen.
- The legend explains only the signs on the sheet, always in the same order; `--legend full` shows all. `--survey-line` adds the survey line, `--slope none`
  leaves the arcs out.

### Plain sheet

    speleokit map cave.wpj cave.pdf --format plain --antet group.txt,cave.txt --sketch sketch.txt [--views section] [--page A4-portrait]

The same content as `--format framed` and the same options, without any frames: drawings on the left; on the right logo, name and place, length and depth, survey,
drawing, coordinates, scale with north, and legend; a watermark across the page. Portrait or landscape, A4 if the scale stays at 1:500 or larger, else A3.
`--antet` takes several files: keep what never changes in one of them, and what belongs to the cave in another. Two more keys:

    logo = logo.svg          # SVG, PNG or JPEG, relative to this file
    watermark = TEAM         # watermark

- Lines nobody filled in are left out. Shots that go down 5 m or more almost vertically are marked `M 20` on the section: that is the length of the drop
  between two stations, not of the rope.

### Templates: changing how a sheet looks

A template is a small text file that changes the framed or the plain sheet: `--format my.sheet`, remembered with `fact P "map format" my.sheet`.
`templates/example.sheet` lists every key. **When the user asks for another look, or for a new template, write or edit such a file**, render, look, and
show it. Keep it next to the project; several may exist side by side.

| the user says | line in the template |
|---|---|
| "legend on the left" | `column = left` |
| "wider legend column" | `column-width = 1.2` |
| "bigger lettering", "thicker walls" | `text-size = 1.2`, `wall-width = 1.3` |
| "dark blue instead of black" | `ink = #1b2a41` |
| "another font" | `font = 'DejaVu Sans', sans-serif` |
| "no watermark / north arrow / legend" | `hide = watermark, north, legend` |
| "scale above the text" (plain) | `order = scale, logo, info` |
| "add a line: ..." (plain) | `note = ...` |
| "call the legend Key" | `rename Açıklamalar = Key` (the old word exactly as printed on the sheet) |
| "our logo and name on every sheet" | `logo = logo.svg`, `watermark = NAME` |
| "always A3, every section" | `page = A3`, `cuts = all` |

A template cannot move blocks freely, draw new boxes or add table cells: say so, and that it needs a change in `src/sheet.cpp`.

### Formations from the notes

The notes of the stations say what is where: `c2 "dikit, guano"` puts a stalagmite and guano at c2, inside the passage, on the plan and on the section
(floor or roof). Turkish and English words are known; "yok" or "no" in a note leaves it out, "dev" or "giant" makes it bigger.

- `map --formations notes|none`: on for `framed` and `plain`, off for the default format. What the sketch shows within about 3 m is not drawn twice.
- `formations_from_notes` in the output lists station and sign. **Check it against the notebook**, and read `Notes without a sign`: draw those with
  `--sketch`, or say what the words mean with a fact (next section) or `--note-words FILE`, one `WORDS = SIGN` a line. Ask the user about words you do not know.

      beyaz baba = stalagmite
      cikinti = nothing

- `Words not understood in notes with a sign` lists the rest of the words: with "Kristal baba" and `word baba = big` the crystal becomes a big one.

- `model` puts the same ones into the 3D model (`--formations none` leaves them out); `--sketch FILE` adds symbols, `boulder` outlines and `area blocks` of the plan.
  With `--natural`, `few` and `many` add invented ones around them, in a mesh of their own.
- Where they stand comes from the notes and the sketch. **Their sizes are assumed** unless a fact gives them; tell the user, and store what the user answers.

### Facts: what the user tells you

What is known beyond the survey is kept in `PROJECT.kit` next to the project, and every later map and model uses it. Store it with `fact`, do not edit
the survey notes for it. `facts PROJECT` lists them.

| the user says | command: `speleokit fact cave.wpj ...` |
|---|---|
| "The entrance is station 0" | `entrance 0` |
| "The entrance is at 37.6381 N, 31.4022 E, 812 m" | `coordinates "37.6381 31.4022 812"` (WGS 84); of another station: `"17 37.6381 31.4022"` |
| "By *baba* we mean a very big one" | `"word baba" big` |
| "*beyaz baba* is a stalagmite", "*cikinti* means nothing special" | `"word beyaz baba" stalagmite`, `"word cikinti" nothing` |
| "There is a stalagmite at c2 too" | `"formation c2 stalagmite" yes` |
| "There is no guano at c2" | `"formation c2 guano" hide` |
| "The stalagmite at c2 is 3 m high, half a metre east and one metre south of the station" | `"formation c2 stalagmite" "height 3 at 0.5,-1"` |
| "The stone at c5 is 2 m wide", "...is huge" | `"formation c5 boulders" "width 2"`, `"formation c5 boulders" big` |
| "The cave is called ...", "it is in Antalya", "measured by A. B.", "on 14 June 2025" | `"sheet ad" "..."`, `"sheet il" Antalya`, `"sheet olcenler" "A. B."`, `"sheet tarih" 14.06.2025` (printed as written; also ilce koy pafta cizenler arsiv anakolsonu kuzey logo filigran, as in `--antet`) |
| "Always show all cross sections", "this sketch belongs to survey A" | `"map cuts" all`, `"map sketch" a.txt --branch A` (path from the project's folder) |
| "I think so, but I am not sure" | the same command with `--assumed`: the messages of every command that uses it say so, the drawing does not |
| "Yes, that is certain now" | the same command again without `--assumed` |
| "Forget that" | `"formation c2 guano" --remove` |

- A formation is `yes`, `hide`, or any of `big`, `height M`, `radius M` (or `width M`), `at EAST,NORTH` in metres from the station. One command holds all that
  is known of it: a new one replaces the old one, so repeat what stays. What the note says (such as "dev", big) stays by itself. Signs: stalagmite stalactite column straws curtain flowstone gours crystal boulders gravel clay soil guano
  water spring pit bolt.
- `at` counts along the axes of the plan. Coordinates have a decimal point: turn 36,98 or 36°58'52" into 36.98111 first, and read `position` in the output: latitude
  and longitude are easily swapped. With `entrance` they also appear as X and Y on the framed and plain sheets; tell the user.
- `map` remembers with `"map OPTION"`: format cuts sketch views section start scale page legend slope; `model` takes the sketch from there too. An option on the command
  line goes before it, and `options_from_facts` lists what was used. Other options are not remembered: repeat them.
- On the map a formation is a sign, not to scale (tell the user). It is drawn bigger if it is `big` or at least 2 m high. In the model it has its real size and place; it is cut down only where the
  passage is lower, and the output says so. Curtains, flowstone, pools, ground and water have no shape there. A column always reaches from floor to roof.
- `--branch NAME` stores a fact for one survey or book only; it goes before the general one. A formation in another survey than the one on the sheet is skipped without a message.
- `--note-words`, `--antet` and `--features` go before facts, facts before the notes. A sketch keeps what it draws: a fact gives it size and place, and if a fact says
  `hide`, a warning names the line to delete (not for signs in a `view cut`).
- Formation facts are drawn even without `--formations`; `--formations none` leaves them out.
- **Then make the map, the model and the KML again** (`--force`): files that exist do not change by themselves. Read `formations_from_notes`: it marks what came from a fact and what one hides.
- Never store a guess of yours without `--assumed`.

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
    crystal 3 1,1 0.8 0.5       # a cluster: height, radius

`--natural` shapes the passage like a real cave: it bends through the stations, has a level floor and uneven rock, and turns four or more wall shots
around a station into one chamber (without it they are separate tubes). `--formations few` (its default) or `many` adds invented stalactites, stalagmites, columns and
boulders, never in a measured line. `--relief 0..3` is the unevenness, `--seed N` another variant; the same seed gives the same cave.

A chamber has one roof and one floor, so a single shot must not set them: no wall shot takes a chamber further up or down than U or D of the station,
or than half of the wall shots are away. What reaches further (a chimney, a pit) is a narrow passage of its own, and the output names the station. A real
high chamber needs its height in U or D. **Do not fill U or D from a chimney or pit shot**: that raises the passage on every map and model.

- Only stations, LRUD points and wall shots are measured. Tell the user that the rest is invented, and never take volumes, widths or formations from it.
- `points_missed` counts measured points the wall does not reach. If it is not 0, look for a wrong LRUD first.
- For formations of known size use a fact, or `--features`, which replaces the same formation of facts, notes and sketch within 3 m;
  `--formations none` leaves out all others, `--formations notes` only the invented ones.
- Look at the page yourself in a browser with WebGL; `cave.html#station=3` opens it inside, at station 3.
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
    speleokit export P.wpj kml cave.kml [--lang tr]                         # Google Earth, see below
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

### Google Earth

    speleokit fact P.wpj coordinates "0 37.12345 31.54321 1240"              # STATION LATITUDE LONGITUDE [ELEVATION], WGS 84; once
    speleokit export P.wpj kml cave.kml --lang tr [--title TEXT] [--at "0 37.12345 31.54321 1240"] [--decl 5.2]

Folders: entrance, survey line (one placemark a survey), stations (switched off), passage outline estimated from the LRUDs. Everything lies on the
surface, because Google Earth cannot show what is below; elevation and depth from the entrance are in the descriptions.

- **A cave location is sensitive. The file gives the exact place away, and so do X and Y on a map sheet: ask the user before you share or upload either.**
- A project with a reference, `grid=on` and `#FIX` points uses its own coordinates, converted from its datum to WGS 84. Any other needs the fact
  `coordinates`, or `--at` for one file, which goes before the fact. Without a station they belong to the fact `entrance`.
  Exit code 4 means that nobody has said where the cave is: **ask the user, never guess coordinates**.
- North: readings that neither the survey (`DECL=`) nor the project (`dates=on`) corrects are turned by the declination of the place and of each `#DATE`.
  `north` and `declination` in the output say what was done. Without dates nothing is turned, and a warning says so: ask when the cave was
  surveyed, or give `--decl`. `--decl 0`: the readings already count from true north.
- Only parts of the cave with a known position are in the file; the output names the others.
- `map --format framed|plain` fills X, Y, Z and datum from the same fact if they are blank and the point is the entrance of the sheet (WGS 84, UTM).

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
