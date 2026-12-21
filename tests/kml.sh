#!/bin/sh
# Tests of "export kml" on small invented caves; positions are compared with an independent calculation. Run by "make test".
W=$(realpath "${1:-build/speleokit}")
T=$(mktemp -d) || exit 1
trap 'rm -rf "$T"' EXIT
cd "$T" || exit 1
export LC_ALL=C.UTF-8   # printf reads 1.5
fails=0
ok() {   # name, expected exit code, text expected in the output, command...
    name=$1 code=$2 want=$3; shift 3
    out=$("$@" 2>&1); got=$?
    if [ $got -ne $code ] || ! printf '%s' "$out" | grep -qF -- "$want"; then
        echo "FAIL: $name (exit $got, expected $code and \"$want\")"; printf '%s\n' "$out" | head -5; fails=$((fails + 1))
    fi
}
cat > check.py <<'PY'
# usage: check.py FILE.kml utm ELLIPSOID DX,DY,DZ ZONE STATIONS.csv   or   check.py FILE.kml plane STATION LAT LON H TURN STATIONS.csv
import csv, math, sys, xml.etree.ElementTree as ET
K = '{http://www.opengis.net/kml/2.2}'
doc = ET.parse(sys.argv[1]).getroot().find(K + 'Document')
def pairs(e): return [tuple(float(x) for x in p.split(',')) for p in e.text.split()]
folders = {f.find(K + 'name').text: f for f in doc.findall(K + 'Folder')}
st = {p.find(K + 'name').text: pairs(p.find('.//' + K + 'coordinates'))[0] for p in next(folders[n] for n in ('Stations', 'İstasyonlar') if n in folders).findall(K + 'Placemark')}
for r in doc.iter(K + 'LinearRing'):
    c = pairs(r[0])
    assert c[0] == c[-1] and len(c) > 3, 'a ring is not closed'
WGS = (6378137.0, 298.257223563)
def ecef(lat, lon, h, el):
    a, f = el[0], 1 / el[1]; e2 = f * (2 - f); p, l = math.radians(lat), math.radians(lon); n = a / math.sqrt(1 - e2 * math.sin(p) ** 2)
    return (n + h) * math.cos(p) * math.cos(l), (n + h) * math.cos(p) * math.sin(l), (n * (1 - e2) + h) * math.sin(p)
def geodetic(x, y, z, el):
    a, f = el[0], 1 / el[1]; e2 = f * (2 - f); r = math.hypot(x, y); lat = math.atan2(z, r)
    for _ in range(30): n = a / math.sqrt(1 - e2 * math.sin(lat) ** 2); lat = math.atan2(z + e2 * n * math.sin(lat), r)
    return math.degrees(lat), math.degrees(math.atan2(y, x))
def utm(lat, lon, zone, el):   # Krueger's series
    f = 1 / el[1]; n = f / (2 - f); A = el[0] / (1 + n) * (1 + n * n / 4 + n ** 4 / 64); e = math.sqrt(f * (2 - f))
    al = [n / 2 - 2 * n * n / 3 + 5 * n ** 3 / 16, 13 * n * n / 48 - 3 * n ** 3 / 5, 61 * n ** 3 / 240]
    p, l = math.radians(lat), math.radians((lon - (abs(zone) * 6 - 183) + 540) % 360 - 180)
    t = math.sinh(math.atanh(math.sin(p)) - e * math.atanh(e * math.sin(p)))
    xi, eta = math.atan2(t, math.cos(l)), math.atanh(math.sin(l) / math.sqrt(1 + t * t))
    E = 0.9996 * A * (eta + sum(a * math.cos(2 * j * xi) * math.sinh(2 * j * eta) for j, a in enumerate(al, 1)))
    N = 0.9996 * A * (xi + sum(a * math.sin(2 * j * xi) * math.cosh(2 * j * eta) for j, a in enumerate(al, 1)))
    return 500000 + E, N + (1e7 if zone < 0 else 0)
worst, limit = 0, 0.1
if sys.argv[2] == 'utm':
    if sys.argv[3] != 'wgs': limit = 0.3   # Walls leaves the height out of a datum shift; the shift itself is good to some metres
    el, d, zone = {'wgs': WGS, 'intl': (6378388.0, 297.0), 'clarke': (6378206.4, 294.9786982)}[sys.argv[3]], [float(x) for x in sys.argv[4].split(',')], int(sys.argv[5])
    for r in csv.DictReader(open(sys.argv[6], encoding='utf-8')):
        if r['fixed'] == 'no': continue
        lon, lat = st[r['name']]
        if el != WGS: lat, lon = geodetic(*(a - b for a, b in zip(ecef(lat, lon, 0, WGS), d)), el)
        E, N = utm(lat, lon, zone, el)
        worst = max(worst, math.hypot(E - float(r['east']), N - float(r['north'])))
else:   # the survey's own east and north, turned clockwise by TURN, on the tangent plane
    at, lat, lon, h, turn = sys.argv[3], *map(float, sys.argv[4:8])
    rows = {r['name']: [float(r[k]) for k in ('east', 'north', 'up')] for r in csv.DictReader(open(sys.argv[8], encoding='utf-8'))}
    o, (p, l), t = ecef(lat, lon, h, WGS), (math.radians(lat), math.radians(lon)), math.radians(turn)
    for n, v in rows.items():
        if n not in st: continue
        e, m, u = (a - b for a, b in zip(v, rows[at]))
        d = [a - b for a, b in zip(ecef(st[n][1], st[n][0], h + u, WGS), o)]
        E = -math.sin(l) * d[0] + math.cos(l) * d[1]
        N = -math.sin(p) * math.cos(l) * d[0] - math.sin(p) * math.sin(l) * d[1] + math.cos(p) * d[2]
        worst = max(worst, math.hypot(E - (e * math.cos(t) + m * math.sin(t)), N - (m * math.cos(t) - e * math.sin(t))))
print(f'{len(st)} stations, worst {worst:.3f} m', 'agree' if worst < limit else 'DIFFER')
PY
cave() {   # name, first station, lines before the shots, lines after them
    printf '%s\n' "#UNITS Meters Order=DAV LRUD=F:LRUD" "$3" "$2	1	30	45	-10	<2,3,2,1>" '1	2	40	90	-5	<2,2,2,1>' '2	3	40	180	0	<2,2,2,1>' '3	4	40	270	0	<2,2,2,1>' \
        '4	1	39.5	2	8	<2,2,2,1>' '3	5	250	100	-20	<3,4,2,1>' '5	-	6	10	0' "$4" > "$1.txt"
    $W new $1.wpj "$1" >/dev/null && $W add $1.wpj survey $1 "Kol $1" --create --write >/dev/null && $W insert-lines $1.wpj $1 end - --write < "$1.txt" >/dev/null || echo "cannot make $1"
}
same() { name=$1; k=$2; shift 2; $W stations $k.wpj --csv > $k.csv; ok $name 0 agree python3 check.py $k.kml "$@" $k.csv; }
TAB=$(printf '\t')

# The project has real coordinates
cave WG 0 "#FIX${TAB}0${TAB}546169${TAB}4632305${TAB}350" "#FLAG${TAB}0${TAB}/Entrance"
$W set WG.wpj PROJECT reference=41.8413,27.5561,350 grid=on --write > /dev/null
ok wgs 0 'position: coordinates of the project, WGS 1984, UTM zone 35' $W export WG.wpj kml WG.kml
ok wgs-decl 0 'not corrected for declination' $W export WG.wpj kml WG.kml --force
same wgs-place WG utm wgs 0,0,0 35
ok kml-exists 3 '--force' $W export WG.wpj kml WG.kml
ok kml-at 2 'the project has coordinates of its own' $W export WG.wpj kml WG1.kml --at '0 41 27.5'
ok kml-hole 0 'innerBoundaryIs' cat WG.kml
$W fact WG.wpj coordinates '0 41.85 27.5561' > /dev/null
ok kml-disagree 0 'disagree by 9' $W export WG.wpj kml WG.kml --force
cave ED 0 "#FIX${TAB}0${TAB}372110${TAB}4105230${TAB}812" ""
$W set ED.wpj PROJECT reference=37.0846,31.5613,812 grid=on --datum 'European 1950' --write > /dev/null
ok ed50 0 'European 1950, UTM zone 36' $W export ED.wpj kml ED.kml --lang tr
ok ed50-entrance 0 'The entrance is not known' $W export ED.wpj kml ED.kml --force
same ed50-place ED utm intl -87,-98,-121 36
set -- $($W latlon 372110 4105230 36 --from-datum 'European 1950' --datum 'WGS 1984' | sed -n 's/^latitude: //p;s/^longitude: //p')
ok ed50-geo 0 "$(printf %.6f "$1"), $(printf %.6f "$2")" sh -c "$W fact ED.wpj entrance 0 >/dev/null; $W export ED.wpj kml ED.kml --force >/dev/null 2>&1; cat ED.kml"
cave NA 0 "#FIX${TAB}0${TAB}620000${TAB}3300000${TAB}200" ""
$W set NA.wpj PROJECT reference=29.8,-97.7,200 grid=on --datum 'NAD27 CONUS' --write > /dev/null
ok nad27 0 'NAD27 CONUS, UTM zone 14' $W export NA.wpj kml NA.kml
same nad27-place NA utm clarke -8,160,176 14
cave SO 0 "#FIX${TAB}0${TAB}258625.9${TAB}8285103.5${TAB}700" ""
$W set SO.wpj PROJECT reference=-15.5,-47.25,700 grid=on --write > /dev/null
ok south 0 'UTM zone -23' $W export SO.wpj kml SO.kml
same south-place SO utm wgs 0,0,0 -23
# a cave that crosses the border of its zone stays in one piece
cave ZO 0 "#FIX${TAB}0${TAB}766700${TAB}4099900${TAB}900" ""
$W set ZO.wpj PROJECT reference=37.01,29.99,900 grid=on --write > /dev/null
ok zone 0 'stations: 6' $W export ZO.wpj kml ZO.kml
same zone-place ZO utm wgs 0,0,0 35
ok zone-crossed 0 'both' sh -c "grep -q '>29.99' ZO.kml && grep -q '>30.00' ZO.kml && echo both"

# parts without a #FIX point are left out and named, two entrances are both marked
printf '#UNITS Meters Order=DAV LRUD=F:LRUD\n#PREFIX b\n#FIX\t0\t546400\t4632305\t360\n0\t1\t20\t45\t0\t<1,1,1,1>\n#FLAG\t0\t/Entrance\n' > P2.SRV
printf '#UNITS Meters Order=DAV\n#PREFIX c\n0\t1\t20\t45\t0\n' > P3.SRV
$W add WG.wpj survey P2 'Second' --write > /dev/null; $W add WG.wpj survey P3 'Third' --write > /dev/null
ok parts 0 'no #FIX point says where they are: component 2 (with station c:0, 20 m)' $W export WG.wpj kml WG.kml --force
ok entrances 0 'entrance: 0, b:0' $W export WG.wpj kml WG.kml --force
same parts-place WG utm wgs 0,0,0 35

# Placed by one station
cave UN g1 "" ""
ok nowhere 4 'speleokit fact "UN.wpj" coordinates "STATION LAT LON ELEV"' $W export UN.wpj kml UN.kml
ok no-file 0 'none' sh -c 'test -e UN.kml || echo none'
ok undated 0 'by the unknown declination' $W export UN.wpj kml UN.kml --at 'g1 -37.123456 145.25 812'
same undated-place UN plane g1 -37.123456 145.25 812 0
ok undated-heights 0 'Elevation: 812.0 m' cat UN.kml
ok decl 0 'declination: 11.50' $W export UN.wpj kml UN.kml --at 'g1 37.123456 31.25' --decl 11.5 --force
same decl-place UN plane g1 37.123456 31.25 0 11.5
ok decl-0 0 'count from true north' $W export UN.wpj kml UN.kml --at 'g1 37.123456 31.25' --decl 0 --force
same decl-0-place UN plane g1 37.123456 31.25 0 0
ok at-bad 2 '--at is' $W export UN.wpj kml UN.kml --at 'g1 here' --force
ok at-station 4 'station z9, whose position --at gives, is not in the project' $W export UN.wpj kml UN.kml --at 'z9 37.1 31.2' --force
ok at-nobody 4 'the entrance is not known' $W export UN.wpj kml UN.kml --at '37.1 31.2' --force
$W fact UN.wpj entrance g1 --assumed > /dev/null
$W fact UN.wpj coordinates '37.123456 31.25 1240' > /dev/null
ok entrance 0 'Assumed, nobody confirmed it: entrance = g1' $W export UN.wpj kml UN.kml --force
ok entrance-mark 0 'entrance: g1' $W export UN.wpj kml UN.kml --force
# dates: the declination of that day; a DECL= of the survey stays, before the date or without one
cave DA 0 "#DATE 2016-05-07" ""
D=$($W declination 37.123456 31.25 2016-05-07 --elev 900 | sed -n 's/^declination: //p')
$W fact DA.wpj coordinates '0 37.123456 31.25 900' > /dev/null
ok dated 0 'declination (IGRF)' $W export DA.wpj kml DA.kml
same dated-place DA plane 0 37.123456 31.25 900 $D
cave DB 0 "#UNITS Decl=4.25
#DATE 2016-05-07" ""
ok own-decl 0 'correct the compass themselves' $W export DB.wpj kml DB.kml --at '0 37.123456 31.25 900'
same own-decl-place DB plane 0 37.123456 31.25 900 0
cave DZ 0 "#UNITS Decl=0
#DATE 2016-05-07" ""
ok zero-decl 0 'DECL=0' $W export DZ.wpj kml DZ.kml --at '0 37.123456 31.25 900'
same zero-decl-place DZ plane 0 37.123456 31.25 900 0
# grid north without a #FIX point is turned back to true north: the same places as without a reference
cave GR 0 "#DATE 2016-05-07" ""
$W set GR.wpj PROJECT reference=37.123456,31.25,900 grid=on --write > /dev/null
ok grid 0 'declination (IGRF)' $W export GR.wpj kml GR.kml --at '0 37.123456 31.25 900'
$W stations DA.wpj --csv > GR.csv
ok grid-place 0 agree python3 check.py GR.kml plane 0 37.123456 31.25 900 $D GR.csv
$W set GR.wpj PROJECT dates=on --write > /dev/null
ok grid-dates 0 'correct the compass themselves' $W export GR.wpj kml GR.kml --at '0 37.123456 31.25 900' --force
ok grid-dates-place 0 agree python3 check.py GR.kml plane 0 37.123456 31.25 900 $D GR.csv
# a second survey without a date takes the declination of the others; a third one hangs nowhere
printf '#UNITS Meters Order=DAV\n5	6	100	0	0\n' > U2.SRV; printf '#UNITS Meters Order=DAV\nx1	x2	100	0	0\n' > U3.SRV
$W add DA.wpj survey U2 'Kol & <Şelale>' --write --encoding cp1254 > /dev/null; $W add DA.wpj survey U3 'Loose' --write > /dev/null
ok mixed 0 'without a usable date were turned by the mean declination' $W export DA.wpj kml DA.kml --force --encoding cp1254
same mixed-place DA plane 0 37.123456 31.25 900 $D
ok loose 0 'nothing connects them to station 0: component 2 (with station x1' $W export DA.wpj kml DA.kml --force
ok component 4 'is in component 1, not in 2' $W export DA.wpj kml DA1.kml --component 2
ok component-at 0 'surveys: 1' $W export DA.wpj kml DA1.kml --component 2 --at 'x1 37.1 31.2'
ok branch 4 'is not in the branch Loose' $W export DA.wpj kml DA2.kml --branch U3
ok names 0 'Kol & <Şelale>' python3 - "$W" <<'PY'
import subprocess, sys, xml.etree.ElementTree as ET
subprocess.run([sys.argv[1], 'export', 'DA.wpj', 'kml', 'n.kml', '--encoding', 'cp1254', '--lang', 'tr', '--title', 'Ağ & <Çukur> "İn"'], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
t = ET.parse('n.kml')
names = [e.text for e in t.iter('{http://www.opengis.net/kml/2.2}name')]
assert 'Ağ & <Çukur> "İn"' in names and 'İstasyonlar' in names and 'Ölçüm hattı' in names, names
print(names)
PY
ok format-option 2 '--view does not apply to kml' $W export DA.wpj kml DA3.kml --view 3
ok only-kml 2 '--at is for kml' $W export DA.wpj svg DA3.svg --at '1 2 3'
ok extension 2 'must end in .kml' $W export DA.wpj kml DA3.kmz

# The title block takes the place from the same fact, only if that is the entrance
$W fact DA.wpj entrance 0 > /dev/null
set -- $($W utm 37.123456 31.25 | sed -n 's/^east: //p;s/^north: //p')
sheet() { out=$1; shift; rm -f $out; $W map DA.wpj $out "$@" 2>&1; }
ok sheet 0 'X, Y and the datum in the title block come from the fact coordinates' sheet s.svg --format plain
ok sheet-xyz 0 "X: $(printf %.0f $2), Y: $(printf %.0f $1), Z: 900 m" cat s.svg
ok sheet-framed 0 'KOORDİNATLAR (WGS 1984, UTM 36N)' sh -c "$W map DA.wpj m.svg --format framed >/dev/null 2>&1; cat m.svg"
ok sheet-other 0 'none' sh -c "$W map DA.wpj o.svg --format plain --zero 3 >/dev/null 2>&1; grep -q 'UTM 36N' o.svg || echo none"
printf 'Datum = ED50\n' > ed.txt
ok sheet-datum 0 'X and Y stay blank' sheet d.svg --format plain --antet ed.txt
printf 'X = 1\nY = 2\n' > xy.txt
ok sheet-given 0 'X: 1, Y: 2' sh -c "$W map DA.wpj g.svg --format plain --antet xy.txt >/dev/null 2>&1; cat g.svg"
[ $fails -eq 0 ] && echo "all KML tests passed" || { echo "$fails failed"; exit 1; }
