#!/bin/sh
# Smoke test: builds a small project with speleokit, then exports, imports and edits it. Run by "make test".
W=$(realpath "${1:-build/speleokit}")
T=$(mktemp -d) || exit 1
trap 'rm -rf "$T"' EXIT
cd "$T" || exit 1
fails=0
ok() {   # name, expected exit code, text expected in the output, command...
    name=$1 code=$2 want=$3; shift 3
    out=$("$@" 2>&1); got=$?
    if [ $got -ne $code ] || ! printf '%s' "$out" | grep -qF -- "$want"; then
        echo "FAIL: $name (exit $got, expected $code and \"$want\")"; printf '%s\n' "$out" | head -5; fails=$((fails + 1))
    fi
}
ok new 0 'cave.wpj' $W new cave.wpj 'Test Cave'
ok new-exists 3 'already exists' $W new cave.wpj 'Test Cave'
ok add-book 0 'written: true' $W add cave.wpj book MAIN 'Main Gallery' --write
ok add-missing 4 '--create' $W add cave.wpj survey A1 'First trip' --to MAIN
ok add-survey 0 'written: true' $W add cave.wpj survey A1 'First trip' --to MAIN --create --write
ok preview 0 'written: false' $W insert-lines cave.wpj A1 end '1	2	10	45	-5'
ok insert 0 'vectors_after: 5' $W insert-lines cave.wpj A1 end '#UNITS Meters Order=DAV' '#FIX 1 546169 4632305 350' \
    '1	2	10	45	-5	<1,2,3,4>' '2	3	12.5	90	0	<1,2,3,4>' '3	1	18.9	250	3	<1,2,3,4>' '3	4	7	10	-40	<1,2,3,4>' \
    '#FLAG 1 /Entrance' '#NOTE 2 Water' --write
ok bad-edit 1 'Not written' $W replace-lines cave.wpj A1 4 '1	2	x	45	-5' --write
ok expect 3 'does not contain' $W delete-lines cave.wpj A1 4 --expect nothing --write
ok reference 0 'WGS 1984' $W set cave.wpj PROJECT reference=41.8413,27.5561,350 grid=on --write
ok summary 0 'utm_zone: 35' $W summary cave.wpj
ok latlon 0 '41.84' $W stations cave.wpj --latlon
ok distance 0 'azimuth' $W distance cave.wpj 1 4
ok segments 0 'MAIN/A1' $W segments cave.wpj
ok report 0 'Water' $W report cave.wpj notes
ok svg 0 'frame_width_m' $W export cave.wpj svg a.svg --adjustable
ok svg-merge 3 'Export aborted' $W export cave.wpj svg b.svg --merge cave.wpj
ok svg-exists 3 '--force' $W export cave.wpj svg a.svg
ok shp 0 'a_w.shp' $W export cave.wpj shp a --types vectors,stations,notes,flags,walls
ok wrl 0 'a.wrl' $W export cave.wpj wrl a.wrl --layers +lrud
ok sef 0 'vectors: 4' $W export cave.wpj sef a.sef
ok import 0 'back.wpj' $W import a.sef back/back.wpj
ok import-dir 3 'not empty' $W import a.sef back/other.wpj
ok round-trip 0 'stations: 4' $W summary back/back.wpj
ok float 0 'float' $W loops cave.wpj --float 1
ok replace 0 'replacements: 1' $W replace cave.wpj water Pool --word
ok search 0 'matching_lines: 1' $W search cave.wpj Water
ok detach 0 'vectors_after: 0' $W set cave.wpj A1 state=detached
ok move 0 'written: false' $W move cave.wpj A1 --after MAIN
ok remove 0 'written: false' $W remove cave.wpj MAIN
ok declination 0 'declination: 6.0' $W declination 41.8413 27.5561 2026-12-13
ok utm 0 'east: 546169.216' $W utm 41.8413 27.5561
ok json-error 4 '"ok":false' $W station cave.wpj nope --json
ok option 2 'does not apply' $W stations cave.wpj --page 3
# From the notebook to the sheet and the model
printf 'From,To,Uzak,Klino,Pusula,L,R,U,D,Not\n-,0,,,,40,90,10,120,end room\n0,1,520,+20,310,110,180,260,30,\n1,1a,300,-10,230,20,60,450,610,narrow\n1a,ws,500,-60,280,,,,,ws\n1,2,700,+50,330,90,250,inf,400,anchor\n2,3,350,40,300?,60,10,150,200,\n' > page.csv
ok new-notebook 0 'n.wpj' $W new n.wpj Notebook
ok enter-units 2 '--units cm' $W enter n.wpj PAGE1 page.csv
ok enter-doubtful 0 'Doubtful reading: compass' $W enter n.wpj PAGE1 page.csv --units cm
ok enter-junction 0 '<1.10,1.80,2.60,0.30,320.0>' $W enter n.wpj PAGE1 page.csv --units cm --date 2026-01-31 --write
ok enter-again 3 'already has data' $W enter n.wpj PAGE1 page.csv --units cm
ok enter-lrud 0 '4.50  6.10' $W lrud n.wpj
printf '#UNITS Meters Order=DVA LRUD=TB:LRUD\n1	2	5	0	0	<1,1,1,1>\n2	-	3	0	90\n2	3	5	0	0\n' > lost.srv
ok lost-lrud-project 0 'written: true' $W add n.wpj survey LOST --write --no-check
ok lost-lrud 0 'line 2 (lost)' $W check n.wpj
ok kept-lrud 0 '2,1.00,1.00,1.00,1.00,0.00,lrud,LOST,2' $W lrud n.wpj --branch LOST --csv
printf '#UNITS Meters Order=DVA LRUD=TB Decl=10\n0	1	5	0	0	<1,1,1,1>\n1	1a	5	0	270	<0,0,3,1>\n1	2	5	0	90	<1,1,1,1,90>\n' > lost.srv
ok lrud-junction 0 '1,1.00,1.00,1.00,1.00,55.00' $W lrud n.wpj --branch LOST --csv
ok lrud-branch-end 0 '1a,0.00,0.00,3.00,1.00,280.00' $W lrud n.wpj --branch LOST --csv
ok lrud-explicit 0 '2,1.00,1.00,1.00,1.00,100.00' $W lrud n.wpj --branch LOST --csv
ok drop 0 'written: true' $W remove n.wpj LOST --write
printf 'view plan\nstation 0 100,300\nstation 3 20,100\nwall 90,300 30,200 10,100\nstep 2:-1,0 2:1,0\nsymbol stalactite 1:0,0.5\nsymbol mine 2:0,0\ntext 60,50 Entrance\n' > sketch.txt
ok map-symbol 4 'no symbol mine' $W map n.wpj n.svg --sketch sketch.txt
mkdir sym; echo '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 10 10"><circle id="c" cx="5" cy="5" r="4"/></svg>' > sym/mine.svg
ok map-georeferenced 0 'plan: ' $W map cave.wpj far.svg
ok map-georeferenced-walls 0 'id="plan-outline"' cat far.svg
ok map-georeferenced-grid 0 '>46323' cat far.svg
ok map 0 'plan_sketch_misfit_m' $W map n.wpj n.svg --sketch sketch.txt --symbols sym
ok map-own-symbol 0 'id="mine-c"' cat n.svg
ok map-unrolled 0 'Unrolled section from 0' $W map n.wpj u.svg --views section --section unrolled --start 0 --scale 1:250 --page A4
ok map-too-large 2 'largest scale that fits' $W map n.wpj x.svg --scale 1:10 --page A4
ok model 0 'closed_surface: true' $W model n.wpj n.glb
ok model-stl 0 'printed_size_mm' $W model n.wpj n.stl --scale 1:200
printf 'room 1 0,0 3,3 2\n' > bad.txt; printf 'room 1 0,0 3 3 2\ncolumn 1 1,0 0.4\n' > good.txt
ok model-bad-feature 2 'line 1' $W model n.wpj f.obj --features bad.txt
ok model-feature 0 'features: 2' $W model n.wpj f.obj --features good.txt
# Profile views, colors, GPS and the other drawing formats
ok profile 0 'center_up' $W export n.wpj svg side.svg --profile --view 30 --gradient depth --adjustable
ok profile-ref 0 'Profile: 30' cat side.svg
ok profile-merge 0 'center_up' $W export n.wpj svg side2.svg --profile --view 30 --merge side.svg
ok profile-merge-other 3 'w2d_Ref' $W export n.wpj svg side3.svg --profile --view 60 --merge side.svg
ok profile-lruds 0 'center_up' $W export n.wpj svg bars.svg --profile --view 30 --layers +lruds
ok profile-lruds-drawn 0 'w2d_Lruds' cat bars.svg
ok gradient-date 0 'gradient_from: 2026-01-31' $W export n.wpj svg date.svg --gradient date
ok gradient-bad 2 'depth, date or error' $W export n.wpj svg bad.svg --gradient size
printf '<gpx xmlns="http://www.topografix.com/GPX/1/1"><wpt lat="38.5" lon="27.25"><ele>512</ele><name>CAVE</name></wpt><trk><name>T</name><trkseg><trkpt lat="38.5001" lon="27.25"><ele>510</ele><time>2026-05-01T08:00:00Z</time></trkpt><trkpt lat="38.5002" lon="27.25"><ele>511</ele><time>2026-05-01T08:00:10Z</time></trkpt></trkseg></trk></gpx>' > a.gpx
ok gps 0 'track_points_read: 2' $W import a.gpx gps/g.wpj
ok gps-position 0 '38.5000000  27.2500000' $W stations gps/g.wpj CAVE --latlon
ok gps-track 0 '26-05-01:08.00.10' $W stations gps/g.wpj
sed 's/lat="38/lat="-38/g' a.gpx > s.gpx
ok gps-south 0 'waypoints_read: 1' $W import s.gpx south/g.wpj
ok gps-south-position 0 '-38.5000000  27.2500000' $W stations south/g.wpj CAVE --latlon
if command -v rsvg-convert > /dev/null; then
  for f in pdf png eps emf; do ok map-$f 0 'size_mm' $W map n.wpj sheet.$f; done
  ok export-pdf 0 'size_mm: 241.3x190.5' $W export n.wpj pdf side.pdf --profile
  ok tile 0 'sheets: ' $W render n.svg tiles.pdf --tile A5
  ok tile-png 2 'pages of a .pdf' $W render n.svg tiles.png --tile A5
else echo "rsvg-convert is not installed: PDF, PNG, EPS and EMF not tested"; fi
# Models that look like rock, the page for the browser, and Survex files
printf 'From,To,Distance,Clino,Compass,L,R,U,D,Note\nR1,R2,8,0,90,2,2,3,1,\nR2,ws,9,0,0,,,,,\nR2,ws,7,0,60,,,,,\nR2,ws,8,10,130,,,,,\nR2,ws,6,0,200,,,,,\n' > room.csv
ok room-new 0 'room.wpj' $W new room.wpj 'Room </script> & Co'
ok room-enter 0 '' $W enter room.wpj ROOM room.csv --units m --write
ok natural 0 'points_missed: 0' $W model room.wpj room.html --cell 0.2 --natural
ok natural-chamber 0 'chambers_from_wall_shots: 1' $W model room.wpj room.html --cell 0.2 --natural --formations none --force
ok natural-says-so 0 '"natural":true' cat room.html
ok page-is-whole 1 '0' grep -cE 'src=|https?://' room.html
ok page-title 0 '\u003c/script>' cat room.html
ok natural-closed 0 'closed_surface: true' $W model room.wpj room.stl --natural --formations many --cell 0.2 --scale 1:100
$W model room.wpj a.glb --natural --cell 0.25 --seed 5 > /dev/null 2>&1; $W model room.wpj b.glb --natural --cell 0.25 --seed 5 > /dev/null 2>&1; $W model room.wpj c.glb --natural --cell 0.25 --seed 6 > /dev/null 2>&1
ok natural-same-seed 0 'same' sh -c 'cmp a.glb b.glb && echo same'
ok natural-other-seed 1 'differ' cmp a.glb c.glb
ok natural-needed 2 'needs --natural' $W model room.wpj x.glb --formations many
# A chimney or a pit measured with one steep shot does not raise the whole chamber with it
chamber() {   # name, up of the passage, the shots beside those to the walls
    printf 'From,To,Distance,Clino,Compass,L,R,U,D,Note\nC1,C2,8,0,90,2,2,%s,1,\nC2,ws,12,0,0,,,,,\nC2,ws,12,0,60,,,,,\nC2,ws,11,0,130,,,,,\nC2,ws,12,0,200,,,,,\nC2,ws,11,0,290,,,,,\n%b' "$2" "$3" > "$1.csv"
    mkdir "$1" && (cd "$1" && $W new c.wpj C && $W enter c.wpj C "../$1.csv" --units m --write && $W model c.wpj c.obj --natural --formations none --cell 0.4 > ../"$1.out" 2>&1) > /dev/null 2>&1
}
volume() { sed -n 's/^volume_m3_estimate: //p' "$1.out"; }
grew() { awk -v a="$(volume "$2")" -v b="$(volume "$1")" -v most="$3" 'BEGIN { exit !(b > 0 && a <= most * b) }' && echo small || echo "$(volume "$1") became $(volume "$2")"; }
chamber low 2 ''
chamber chimney 2 'C2,ws,59,86,45,,,,,\n'
chamber pit 2 'C2,ws,59,-86,45,,,,,\n'
chamber slant 2 'C2,ws,30,55,45,,,,,\n'
chamber dome 2 'C2,ws,8,86,45,,,,,\n'
chamber hall 20 'C2,ws,20,86,45,,,,,\n'
ok chimney-small 0 'small' grew low chimney 1.3
ok chimney-reached 0 'points_missed: 0' cat chimney.out
ok chimney-height 0 'x 60.' grep size_m chimney.out
ok chimney-said 0 'C2 59 m up' cat chimney.out
ok pit-small 0 'small' grew low pit 1.3
ok pit-said 0 'C2 59 m down' cat pit.out
ok slant-small 0 'small' grew low slant 1.3
no_shaft() { ! grep -q 'm up' "$1.out" && echo none; }
ok dome-raises 0 'became' grew low dome 1.3
ok dome-silent 0 'none' no_shaft dome
ok hall-silent 0 'none' no_shaft hall
xyz() { printf "\\$(printf %03o $(($1 & 255)))\\$(printf %03o $(($1 >> 8)))\\000\\000"; }
at() { xyz $1; xyz $2; xyz $3; }
{ printf 'Survex 3D Image File\nv8\nTEST CAVE\n@0\n\000\000\017'; at 0 0 0; printf '\140'; at 1000 0 100; printf '\140'; at 1000 800 100
  printf '\200\001A'; at 0 0 0; printf '\200\021B'; at 1000 0 100; printf '\200\021C'; at 1000 800 100; } > line.3d
{ cat line.3d; for s in '\060\021A' '\060\021B' '\061\021C'; do printf "$s"; printf '\226\000\226\000\310\000\144\000'; done; printf '\000'; } > lrud.3d
printf '\000' >> line.3d
ok survex 0 'measured_wall_points: 12' $W model lrud.3d lrud.glb
ok survex-line 0 'only the survey line' $W model line.3d line.html
ok survex-no-walls 3 'no passage to model' $W model line.3d line.stl
head -c 90 line.3d > cut.3d
ok survex-cut 0 'cut short' $W model cut.3d cut.html
cp room.csv other.3d
ok survex-other 3 'not a Survex' $W model other.3d x.html
[ $fails -eq 0 ] && echo "all tests passed" || { echo "$fails failed"; exit 1; }
