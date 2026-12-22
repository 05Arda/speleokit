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
# Characters that Walls does not allow in names are replaced, all others stay
printf '#ctsurvey names\r\n#units meters\r\n#data type,from,to,dist,fazi,finc\r\n *,a#1,3,10,45,-5\r\n *,3,b:2,10,45,-5\r\n#endctsurvey\r\n' > names.sef
$W import names.sef names/names.wpj >/dev/null
ok import-names 0 'a~1 3 b|2' sh -c "awk '!/^[;#]/ { printf \"%s %s \", \$1, \$2 }' names/*.SRV | sed 's/3 3/3/'"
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
ok natural-chamber 0 'halls_from_wall_shots: 1' $W model room.wpj room.html --cell 0.2 --natural --formations none --force
ok natural-says-so 0 '"natural":true' cat room.html
ok page-is-whole 1 '0' grep -cE 'src=|https?://' room.html
ok page-title 0 '\u003c/script>' cat room.html
ok natural-closed 0 'closed_surface: true' $W model room.wpj room.stl --natural --formations many --cell 0.2 --scale 1:100
$W model room.wpj a.glb --natural --cell 0.25 --seed 5 > /dev/null 2>&1; $W model room.wpj b.glb --natural --cell 0.25 --seed 5 > /dev/null 2>&1; $W model room.wpj c.glb --natural --cell 0.25 --seed 6 > /dev/null 2>&1
ok natural-same-seed 0 'same' sh -c 'cmp a.glb b.glb && echo same'
ok natural-other-seed 1 'differ' cmp a.glb c.glb
ok natural-needed 2 'needs --natural' $W model room.wpj x.glb --formations many
# A chimney or a pit measured with one steep shot does not raise the whole chamber with it (once it made 19 times as much of it). The limits allow for
# a chimney that is up to a fifth as wide at its base as it is high; they were 1.3 when such shots became narrow rods.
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
ok chimney-small 0 'small' grew low chimney 2.3
ok chimney-reached 0 'points_missed: 0' cat chimney.out
ok chimney-height 0 'x 60.' grep size_m chimney.out
ok chimney-said 0 'its width is a guess: C2 59 m up' cat chimney.out
ok pit-small 0 'small' grew low pit 2.3
ok pit-said 0 'its width is a guess: C2 59 m down' cat pit.out
ok slant-small 0 'small' grew low slant 1.3
no_shaft() { ! grep -q 'm up' "$1.out" && echo none; }
ok dome-raises 0 'became' grew low dome 1.3
ok dome-silent 0 'none' no_shaft dome
ok hall-silent 0 'none' no_shaft hall
# Halls, galleries, floors and ledges: one shape for maps and models
if command -v python3 > /dev/null; then
cat > look.py <<'EOF'
# look.py MODEL.obj X,Y ... : the heights at which the surface crosses the upright line there, from below
import sys
v, t = [], []
for l in open(sys.argv[1]):
    if l.startswith('o Centerline'): break
    if l.startswith('v '): v.append([float(x) for x in l.split()[1:4]])
    if l.startswith('f '): t.append([int(x.split('/')[0]) - 1 for x in l.split()[1:4]])
for a in sys.argv[2:]:
    x, y = [float(q) + d for q, d in zip(a.split(','), (0.0013, 0.0027))]
    out = []
    for i, j, k in t:
        a, b, c = v[i], v[j], v[k]
        if max(a[0], b[0], c[0]) < x or min(a[0], b[0], c[0]) > x or max(a[1], b[1], c[1]) < y or min(a[1], b[1], c[1]) > y: continue
        d = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
        if not d: continue
        u = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / d
        w = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / d
        if u >= 0 and w >= 0 and u + w <= 1: out.append(u * a[2] + w * b[2] + (1 - u - w) * c[2])
    print(' '.join('%.1f' % z for z in sorted(out)))
EOF
cave() {   # name, facts, rows of the notebook: a project NAME/c.wpj and its model NAME.obj, output in NAME.out; station names start at the origin
    printf 'From,To,Distance,Clino,Compass,L,R,U,D,Note\n%b' "$3" > "$1.csv"
    mkdir "$1" && (cd "$1" && $W new c.wpj C && $W enter c.wpj C "../$1.csv" --units m --write && { [ -z "$2" ] || $W fact c.wpj "station $2" hanging; } &&
        $W model c.wpj "../$1.obj" --formations none --cell 0.25 > "../$1.out" 2>&1) > /dev/null 2>&1
}
within() {   # name, X,Y, which height counted from below (0: the last), least, most
    python3 look.py "$1.obj" "$2" | awk -v n="$3" -v a="$4" -v b="$5" '{ z = n ? $n : $NF; print (NF >= n && z >= a && z <= b ? "yes" : "no: " $0) }'
}
walls() { for a in 0 45 90 135 180 225 270 315; do printf '%s,ws,%s,0,%s,,,,,\\n' "$1" "$2" "$a"; done; }   # a ring of wall shots
# Three stations with two high shots each see one high gallery, with one roof from end to end; the hall beside it stays low
cave gallery '' "-,G1,,,,6,6,3,1,\nG1,G2,6,0,90,6,6,3,1,\nG2,G3,6,0,90,6,6,3,1,\n$(walls G1 6)$(walls G2 6)$(walls G3 6)G1,ws,30,86,0,,,,,\nG1,ws,30,86,180,,,,,\nG2,ws,31,86,0,,,,,\nG2,ws,31,86,180,,,,,\nG3,ws,30,86,0,,,,,\nG3,ws,30,86,180,,,,,\n"
ok gallery-one 0 'share one gallery: G1 G2 G3 31 m up' cat gallery.out
for x in 0 3 6 9 12; do ok gallery-roof-$x 0 'yes' within gallery $x,0 2 26 33; done
ok gallery-beside 0 'yes' within gallery 6,-4.8 2 1.5 8
ok gallery-floor 0 'yes' within gallery 6,0 1 -1.5 -0.5
ok gallery-hall 0 'halls_from_wall_shots: 1' cat gallery.out
ok gallery-points 0 'points_missed: 0' cat gallery.out
# A chimney is wide at its base and gets narrower
cave stack '' "-,S1,,,,5,5,3,1,\nS1,S2,6,0,90,5,5,3,1,\n$(walls S1 5)S1,ws,25,90,0,,,,,\n"
ok stack-base 0 'yes' within stack 0,1.6 2 7 18
ok stack-top 0 'yes' within stack 0,0 2 23 26
ok stack-low 0 'yes' within stack 0,-3.5 2 1.5 5
# Deep D: a ledge under the station and the measured depth beside it, unless it was measured from the rope
deep="-,P1,,,,4,4,2,9,\nP1,P2,5,0,90,4,4,2,9,\n$(walls P1 4)"
cave ledge '' "$deep"
cave rope P1 "$deep"
ok ledge-said 0 'Estimated: a ledge or a block of rock under these stations' cat ledge.out
under() { python3 look.py "$1.obj" 0,0 | awk '{ g = "none"; for (i = 1; i <= NF; i++) if ($i < 0) g = $i; print (g != "none" && g >= '"$2"' && g <= '"$3"' ? "yes" : "no: " $0) }'; }
ok ledge-under 0 'yes' under ledge -1.9 -0.8
ok ledge-depth 0 'points_missed: 0' cat ledge.out
ok ledge-ground 0 'stations_with_ground_over_1_m_off: 0' cat ledge.out
ok rope-open 0 'yes' under rope -9.6 -8.4
ok rope-fact 0 'station P1' $W facts rope/c.wpj
ok rope-assumed 0 'Assumed, nobody confirmed it: station P1' sh -c "$W fact rope/c.wpj 'station P1' hanging --assumed > /dev/null; $W model rope/c.wpj r.obj"
ok rope-forget 0 'now: null' $W fact rope/c.wpj 'station P1' --remove
ok rope-value 2 'hanging' $W fact rope/c.wpj 'station P1' standing
ok rope-unknown 4 'no station P9' $W fact rope/c.wpj 'station P9' hanging
# A passage above a hall keeps its floor, and is no part of the hall
cave levels '' "-,H1,,,,6,6,9,1,\nH1,H2,6,0,90,6,6,9,1,\nH2,H3,12,0,90,6,6,9,1,\nH3,H4,12,60,270,1,1,2,0,\nH4,H5,12,0,270,1,1,2,0,\n$(walls H1 6)$(walls H2 6)"
ok levels-between 0 'yes' within levels 4,0 3 9.8 10.8   # floor and roof of the hall, then the floor of the passage
ok levels-ground 0 'stations_with_ground_over_1_m_off: 0' cat levels.out
# No rock closes a shot, not even the ledge at the top of a pitch: the upright line through the pitch is open from end to end
cave pitch '' "-,V1,,,,.5,.5,.5,.5,\nV1,ws,6,0,90,,,,,\nV1,V2,4,0,90,.5,.5,.5,.5,\nV2,V3,4,90,0,.5,.5,.5,.5,\nV3,V4,4,0,270,.5,.5,.5,.5,\nV4,V1,4,-90,0,,,,,\n"
ok pitch-open 0 'shots_through_rock: 0' cat pitch.out
ok pitch-one 0 'yes' within pitch 4,0 2 4 5
ok pitch-other 0 'yes' within pitch 0,0 2 4 5
ok pitch-said 0 'because a shot goes down right there: V3; V4' cat pitch.out
# A ledge grows out of a wall or stands on the floor. Rock in the air would be a piece of surface of its own that is turned inside out.
cat > loose.py <<'EOF'
import sys
v, t = [], []
for l in open(sys.argv[1]):
    if l.startswith('o Centerline'): break
    if l.startswith('v '): v.append([float(x) for x in l.split()[1:4]])
    if l.startswith('f '): t.append([int(x.split('/')[0]) - 1 for x in l.split()[1:4]])
up = list(range(len(v)))
def root(i):
    while up[i] != i: up[i] = up[up[i]]; i = up[i]
    return i
for a, b, c in t: up[root(a)] = root(b); up[root(b)] = root(c)
volume = {}
for i, j, k in t:
    a, b, c = v[i], v[j], v[k]
    volume[root(i)] = volume.get(root(i), 0) + (a[0] * (b[1] * c[2] - b[2] * c[1]) - a[1] * (b[0] * c[2] - b[2] * c[0]) + a[2] * (b[0] * c[1] - b[1] * c[0])) / 6
print(len(volume), 'piece,', sum(x < 0 for x in volume.values()), 'loose')
EOF
wide() { cave "$1" '' "-,W1,,,,$2,$2,4,6,\nW1,W2,5,0,90,$2,$2,4,6,\n$(walls W1 "$2")$(walls W2 "$2")"; }
for n in 6 10 18; do wide wide$n $n; ok loose-$n 0 '1 piece, 0 loose' python3 loose.py wide$n.obj; ok loose-ground-$n 0 'stations_with_ground_over_1_m_off: 0' cat wide$n.out; done
# Cut upright through a station far from every wall, in any direction, its ground stands on the floor: no stone floats in the section
cat > cut.py <<'EOF'
# cut.py MODEL.obj X,Y DIRECTION... : closed lines of rock that lie inside the passage in an upright section through X,Y
import math, sys
v, t = [], []
for l in open(sys.argv[1]):
    if l.startswith('o Centerline'): break
    if l.startswith('v '): v.append([float(x) for x in l.split()[1:4]])
    if l.startswith('f '): t.append([int(x.split('/')[0]) - 1 for x in l.split()[1:4]])
x, y = [float(q) + 0.0017 for q in sys.argv[2].split(',')]
out = []
for az in sys.argv[3:]:
    s, c = math.sin(math.radians(float(az))), math.cos(math.radians(float(az)))
    side = [(p[0] - x) * c - (p[1] - y) * s for p in v]
    point, near = {}, {}
    for f in t:
        e = [tuple(sorted((f[i], f[j]))) for i, j in ((0, 1), (1, 2), (2, 0)) if (side[f[i]] < 0) != (side[f[j]] < 0)]
        if len(e) != 2: continue
        for a, b in e:
            u = side[a] / (side[a] - side[b]); q = [v[a][k] + u * (v[b][k] - v[a][k]) for k in range(3)]
            point[a, b] = ((q[0] - x) * s + (q[1] - y) * c, q[2])
        near.setdefault(e[0], []).append(e[1]); near.setdefault(e[1], []).append(e[0])
    loops, seen = [], set()
    for start in near:
        if start in seen: continue
        line, todo = [], start
        while todo is not None:
            seen.add(todo); line.append(point[todo])
            todo = next((n for n in near[todo] if n not in seen), None)
        area = abs(sum(p[0] * q[1] - q[0] * p[1] for p, q in zip(line, line[1:] + line[:1]))) / 2
        if area > 0.05: loops.append(line)
    def inside(p, line): return sum((a[1] > p[1]) != (b[1] > p[1]) and p[0] < a[0] + (p[1] - a[1]) * (b[0] - a[0]) / (b[1] - a[1]) for a, b in zip(line, line[1:] + line[:1])) % 2
    out.append(sum(sum(inside(l[0], o) for o in loops if o is not l) % 2 for l in loops))
print('floating:', *out)
EOF
cave block '' "-,B1,,,,12,12,5,12,\nB1,B2,5,0,90,12,12,5,12,\n$(walls B1 12)$(walls B2 12)"
ok block-cut 0 'floating: 0 0 0 0' python3 cut.py block.obj 0,0 0 90 45 135
ok block-other 0 'floating: 0 0 0 0' python3 cut.py block.obj 5,0 0 90 45 135
ok block-ground 0 'stations_with_ground_over_1_m_off: 0' cat block.out
ok block-depth 0 'open' sh -c "python3 look.py block.obj 3,0 -3,0 0,3 0,-3 2,2 -2,2 2,-2 -2,-2 | awk '\$1 < -11.6 { print \"open\"; exit }'"   # the measured depth, close beside it
ok block-loose 0 '1 piece, 0 loose' python3 loose.py block.obj
ok block-steep 0 'yes' within block 0,-6 1 -12.5 -11
# Blocks do not bury points measured low beside the station (one of the level wall shots is just over the tolerance here, with or without blocks)
low=''; for a in 80 200 320; do low="${low}Q1,ws,3.5,-79,$a,,,,,\n"; done
cave beside '' "-,Q1,,,,6,6,4,4.5,\nQ1,Q2,5,0,90,6,6,4,4.5,\n$(walls Q1 6)$(walls Q2 6)$low"
ok block-points 0 'open' awk '/^points_missed:/ { print ($2 <= 1 ? "open" : $0) }' beside.out
# A lone chimney is still at its full width where it leaves a high room
cave tall '' "-,S1,,,,5,5,9,1,\nS1,S2,6,0,90,5,5,9,1,\n$(walls S1 5)S1,ws,30,90,0,,,,,\n"
ok chimney-wide 0 'yes' within tall 0,2.5 0 12 20
# A hall that narrows to a wedge thinner than the grid ends in a round edge, not in shreds, with and without --natural. A narrow crawl stays as wide as measured
cat > rough.py <<'EOF'
# rough.py MODEL.obj : share of the edges with more than 60 and more than 90 degrees between their two faces, in percent; smooth: under 0.3 and 0.03
import sys
v, t, of = [], [], {}
for l in open(sys.argv[1]):
    if l.startswith('o Centerline'): break
    if l.startswith('v '): v.append([float(x) for x in l.split()[1:4]])
    if l.startswith('f '): t.append([int(x.split('/')[0]) - 1 for x in l.split()[1:4]])
total = a = b = 0
for f in t:
    p, q, r = [v[i] for i in f]
    d, e = [q[i] - p[i] for i in (0, 1, 2)], [r[i] - p[i] for i in (0, 1, 2)]
    n = [d[1] * e[2] - d[2] * e[1], d[2] * e[0] - d[0] * e[2], d[0] * e[1] - d[1] * e[0]]
    l = sum(x * x for x in n) ** 0.5 or 1
    n = [x / l for x in n]
    for i, j in ((0, 1), (1, 2), (2, 0)):
        m = of.pop((f[j], f[i]), None)
        if m is None: of[f[i], f[j]] = n; continue
        c = sum(x * y for x, y in zip(n, m)); total += 1; a += c < 0.5; b += c < 0
a, b = 100.0 * a / total, 100.0 * b / total
print('smooth' if a < 0.3 and b < 0.03 else 'rough', 'over 60: %.2f over 90: %.3f' % (a, b))
EOF
fin=''; for s in 1,0,0 1,0,180 2,0,60 2,0,120 8,0,86 8,0,94 16,0,89 16,0,91 22,0,90 14,40,90 18,25,90 12,-35,90 16,-20,90; do fin="${fin}F1,ws,$s,,,,,\n"; done
cave wedge '' "-,F1,,,,3,3,5,1.5,\nF1,F2,6,0,270,4,4,5,1.5,\nF2,F3,5,0,270,.3,.3,.3,.3,\nF3,F4,6,0,270,.3,.3,.3,.3,\n$(walls F2 4)$fin"
$W model wedge/c.wpj wedge.obj --formations none --cell 0.4 --force > wedge.out 2>&1
$W model wedge/c.wpj shreds.obj --natural --formations none --cell 0.4 --force > shreds.out 2>&1
for m in wedge shreds; do
    ok $m-smooth 0 'smooth' python3 rough.py $m.obj
    ok $m-closed 0 'closed_surface: true' cat $m.out
    ok $m-points 0 'points_missed: 0' cat $m.out
    ok $m-loose 0 '1 piece, 0 loose' python3 loose.py $m.obj
done
for x in -13 -14 -15; do echo $(python3 look.py wedge.obj $x,0); done > crawl.txt   # floor and roof of the crawl, 0.6 m high
ok crawl-open 0 'as measured' awk 'NF != 2 || $2 - $1 < 0.45 || $2 - $1 > 0.8 { print "closed or too wide: " $0; bad = 1 } END { if (!bad) print "as measured" }' crawl.txt
$W model wedge/c.wpj again.obj --natural --formations none --cell 0.4 --force > /dev/null 2>&1
ok shreds-same 0 'same' sh -c 'cmp shreds.obj again.obj && echo same'
# High shots that cover an area have one gallery over it, no fins along the lines between them
cave cover '' "-,K1,,,,9,9,3,1,\nK1,K2,6,0,90,9,9,3,1,\n$(walls K1 9)$(walls K2 9)K1,ws,40,83,315,,,,,\nK1,ws,40,83,225,,,,,\nK1,ws,40,80,90,,,,,\nK2,ws,40,83,45,,,,,\nK2,ws,40,83,135,,,,,\n"
for x in 0,0 3,0 6,0 3,3 3,-3 7,2; do ok cover-$x 0 'yes' within cover $x 0 30 42; done
# Without wall shots there is no ledge, and the top of a pitch is no mistake
cave plain '' "-,L1,,,,1,1,2,1,\nL1,L2,6,0,90,1,1,2,1,\nL2,L3,9,-90,0,1,1,2,1,\n"
ok plain-ground 0 'stations_with_ground_over_1_m_off: 0' cat plain.out
ok plain-ledges 1 '0' grep -c 'ledge' plain.out
# The same shape on the map: wall shots from two stations of one hall give no saw-tooth outline
ok hall-map 0 'plan: ' $W map gallery/c.wpj hall.svg --views plan --formations none
else echo "python3 is not installed: the shape of halls not tested"; fi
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
