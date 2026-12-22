#!/bin/sh
# Tests of the cross sections on the map, on small invented caves. Run by "make test".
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
# Caves with 4, 12 and 35 stations with complete LRUDs; station 1a has none, 1b only left and right.
python3 - <<'PY'
import random
for n in (4, 12, 35):
    r = random.Random(n)
    d = lambda: ','.join('%.1f' % r.uniform(*x) for x in ((.5, 3), (.5, 3), (.6, 4.5), (.4, 1.6)))
    rows, az = ['From,To,Uzak,Klino,Pusula,L,R,U,D,Not', '-,0,,,,' + d() + ','], 80
    for i in range(1, n):
        az = (az + r.uniform(-30, 30)) % 360
        rows.append('%d,%d,%.1f,%d,%d,%s,' % (i - 1, i, r.uniform(5, 11), r.uniform(-20, 12), az, d()))
        if i == 1: rows += ['1,1a,6,0,%d,,,,,' % ((az + 90) % 360), '1a,1b,6,0,%d,1,2,,,' % ((az + 90) % 360)]
    open('c%d.csv' % n, 'w').write('\n'.join(rows) + '\n')
PY
for n in 4 12 35; do
    ok new$n 0 "c$n.wpj" $W new c$n.wpj "Deneme $n"
    ok enter$n 0 "c$n.wpj" $W enter c$n.wpj S$n c$n.csv --units m --write
done
# Nothing on the sheet may cover the sections or their names: checks the boxes of the sections, the marks and the panels.
cat > check.py <<'PY'
import re, sys
def group(s, name):   # the content of a layer
    i = s.find('<g id="%s"' % name)
    if i < 0: return ''
    j, depth = i, 0
    for m in re.finditer(r'<g\b|</g>', s[i:]):
        depth += 1 if m.group(0) != '</g>' else -1
        if not depth: return s[i:i + m.start()]
def texts(g, bold=1.1):
    out = []
    for x, y, z, t in re.findall(r'<text x="([-\d.]+)" y="([-\d.]+)" font-size="([\d.]+)"[^>]*text-anchor="middle"[^>]*>([^<]*)<', g):
        x, y, z = float(x), float(y), float(z); w = len(t) * z * 0.5
        out.append((x - w / 2, y - 0.75 * z, x + w / 2, y, t))
    return out
def shapes(g):
    out = []
    for d in re.findall(r'<path d="([^"]*)"', g):
        v = [float(q) for q in re.findall(r'-?\d+\.?\d*', d)]
        if 'a' not in d and len(v) > 6: out.append((min(v[0::2]), min(v[1::2]), max(v[0::2]), max(v[1::2]), 'path'))
    return out
def clash(a, b): return a[0] < b[2] and b[0] < a[2] and a[1] < b[3] and b[1] < a[3]
s = open(sys.argv[1], encoding='utf-8').read()
want = int(sys.argv[2])
W, H = [float(q) for q in re.search(r'viewBox="0 0 ([\d.]+) ([\d.]+)"', s).groups()]
cuts, marks = group(s, 'cross-sections'), group(s, 'cut-marks')
t, p, m = [q for q in texts(cuts) if len(q[4]) < 6], shapes(cuts), texts(marks)
bad = []
if len(p) != want: bad.append('%d sections' % len(p))
if len(t) != 2 * want: bad.append('%d names' % len(t))
for i, a in enumerate(t + p):
    if a[0] < 0 or a[1] < 0 or a[2] > W or a[3] > H: bad.append('outside %s' % (a,))
    for b in (t + p)[i + 1:]:
        if clash(a, b): bad.append('%s covers %s' % (a, b))
for i, a in enumerate(m):
    for b in m[i + 1:]:
        if clash(a, b): bad.append('mark %s covers %s' % (a, b))
if not {q[4] for q in m} <= {q[4] for q in t}: bad.append('marks without a section')
band = (min(q[0] for q in t + p), min(q[1] for q in t + p), max(q[2] for q in t + p), max(q[3] for q in t + p))
for layer in ('plan', 'section', 'legend', 'title-block', 'title', 'archive'):   # all the rest stays out
    g = group(s, layer)
    for a in texts(g):
        if clash(a, band): bad.append('%s in the sections: %s' % (layer, a))
    for n in ('plan-walls', 'section-walls', 'plan-outline', 'section-outline'):
        for a in shapes(group(g, n)):
            if clash(a, band): bad.append('%s in the sections' % n)
print('\n'.join(bad[:5]) if bad else 'clean')
PY
for f in speleokit framed plain; do for n in 4 12 35; do
    ok all-$f-$n 0 'cross_sections: 0, 1, 2, 3' $W map c$n.wpj $f$n.svg --format $f --cuts all
    ok all-$f-$n-clean 0 'clean' python3 check.py $f$n.svg $n
done; done
ok all-legend-framed 0 'Kesit noktası (istasyon adıyla)' cat framed12.svg
ok all-legend 0 'Section, by station' cat speleokit12.svg
ok all-estimated 0 'Enine kesit (LRUD ölçülerinden tahmin)' cat plain12.svg
ok list-letters 0 'cross_sections: A=2, B=5, C=1, D=3, E=7, F=4, G=6, H=8, I=9, J=10' $W map c12.wpj l.svg --format plain --cuts 2,5,1,3,7,4,6,8,9,10
ok list-clean 0 'clean' python3 check.py l.svg 10
list=$(seq -s, 0 29)
ok list-names 0 'cross_sections: 0, 1, 2' $W map c35.wpj l30.svg --views plan --cuts $list
ok list-names-clean 0 'clean' python3 check.py l30.svg 30
# The default format
ok default-same 0 'same' sh -c "$W map c12.wpj d1.svg >/dev/null 2>&1; $W map c12.wpj d2.svg --cuts none >/dev/null 2>&1; cmp d1.svg d2.svg && ! grep -q 'cut-marks\|cross-sections' d1.svg && echo same"
ok default-list 0 'cross_sections: A=3, B=7' $W map c12.wpj d3.svg --cuts 3,7
ok default-list-clean 0 'clean' python3 check.py d3.svg 2
ok default-auto 0 'cross_sections: A=' $W map c12.wpj d4.svg --cuts auto
ok default-page 0 'page_mm: 297x210' $W map c12.wpj d5.svg --cuts all --page A4
ok default-page-clean 0 'clean' python3 check.py d5.svg 12
ok default-scale 0 'scale: 1:200' $W map c12.wpj d6.svg --cuts all --scale 1:200
ok default-scale-clean 0 'clean' python3 check.py d6.svg 12
ok no-room 2 'fewer cross sections' $W map c12.wpj d7.svg --cuts all --views plan --scale 1:200 --page 600x400
ok no-station 4 'no station 99' $W map c12.wpj d8.svg --cuts 99
ok no-lrud 2 'station 1a has no complete LRUD' $W map c12.wpj d8.svg --cuts 1a
ok no-plan 0 'they need the plan' $W map c12.wpj d9.svg --cuts all --views section
# The same choice as ever without the option: auto is the default of framed and plain
ok framed-auto 0 'same' sh -c "$W map c12.wpj m1.svg --format framed >/dev/null 2>&1; $W map c12.wpj m2.svg --format framed --cuts auto >/dev/null 2>&1; cmp m1.svg m2.svg && grep -c 'text-anchor' m1.svg >/dev/null && echo same"
# Sections of the notebook
cat > s.txt <<'END'
view cut 3
wall 3:-2,0 3:-1,1.5 3:0,2 3:1.5,1 3:2,-0.8 3:0,-1 3:-1.8,-0.8
water 3:-1.5,-0.6 3:1.5,-0.6 3:1,-0.9
symbol stalactite 3:0,1.5
text 3:0,0.3 su
view cut 1a
wall 1a:-1,0 1a:0,1 1a:1,-1
presumed 1a:1,-1 1a:0,-1.4 1a:-1,0
view cut 5
line 5:-1,0 5:1,0
view plan
symbol column 2:0,0
END
ok drawn 0 'cross_sections_from_sketch: 1a, 3' $W map c12.wpj s1.svg --sketch s.txt
ok drawn-only 0 'cross_sections: A=1a, B=3' $W map c12.wpj s2.svg --views plan --sketch s.txt
ok drawn-way 0 'station 1a has no LRUD to say which way' $W map c12.wpj s3.svg --views plan --sketch s.txt
ok drawn-left-out 0 'the view cut of 5' $W map c12.wpj s4.svg --views plan --sketch s.txt
ok drawn-mixed 0 'cross_sections_estimated_from_lrud: 7' $W map c12.wpj s5.svg --sketch s.txt --cuts 7 --lang tr
ok drawn-legend 0 'Kesit (krokiden)' cat s5.svg
ok drawn-legend-estimate 0 'Kesit (LRUD tahmini)' cat s5.svg
ok drawn-plain 0 'cross_sections_from_sketch: 1a, 3' $W map c12.wpj s6.svg --format plain --sketch s.txt
ok drawn-plain-legend 0 'Enine kesit (krokiden)' cat s6.svg
ok drawn-listed 0 'cross_sections: A=1a, B=3' $W map c12.wpj s7.svg --format framed --sketch s.txt --cuts 1a
ok drawn-none 0 'none' sh -c "$W map c12.wpj s8.svg --format framed --sketch s.txt --cuts none | grep cross_sections || echo none"
ok drawn-all 0 'cross_sections: 0, 1, 1a, 2, 3' $W map c12.wpj s9.svg --format plain --sketch s.txt --cuts all
# x to the right means to the right as seen along the survey: the wall far right of 0 lies south of a shot to the east
printf 'From,To,Uzak,Klino,Pusula,L,R,U,D,Not\n-,0,,,,1,5,2,1,\n0,1,10,0,90,1,5,2,1,\n1,2,10,0,90,1,5,2,1,\n' > e.csv
ok east-new 0 'e.wpj' $W new e.wpj Dogu
ok east-enter 0 'e.wpj' $W enter e.wpj E e.csv --units m --write
printf 'view cut 1\nwall 1:-1,0 1:0,2 1:5,0 1:0,-1\n' > e.txt
cat > side.py <<'PY'
import re, sys
s = open(sys.argv[1], encoding='utf-8').read()
def ys(layer):
    g = s[s.index('<g id="%s"' % layer):]
    g = g[:g.index('</g>')]
    return {t: (float(x), float(y)) for x, y, t in re.findall(r'<text x="([\d.]+)" y="([\d.]+)"[^>]*>([^<]*)<', g)}
m, c = ys('cut-marks'), ys('cross-sections')
print('right' if m["A'"][1] > m['A'][1] and c["A'"][0] > c['A'][0] else (m, c))
PY
for f in speleokit framed; do for o in '--cuts 1' '--sketch e.txt'; do
    ok "side $f $o" 0 'right' sh -c "$W map e.wpj e.svg --force --format $f $o >/dev/null 2>&1; python3 side.py e.svg"
done; done
ok agrees 0 'none' sh -c "$W map e.wpj e1.svg --sketch e.txt 2>&1 | grep 'measured distance' || echo none"
printf 'view cut 1\nwall 1:-1,0 1:0,2 1:1.5,0 1:0,-1\n' > e2.txt
ok disagrees 0 'at station 1 reaches 1.5 m to the right, but the measured distance is 5.0 m' $W map e.wpj e2.svg --sketch e2.txt
# Mistakes in the sketch file
bad() { printf "$2\n" > bad.txt; ok "$1" 2 "$3" $W map c12.wpj b.svg --views plan --sketch bad.txt; }
bad cut-station 'view cut 77' 'line 1: no station 77'
bad cut-name 'view cut' 'view is plan, section or cut STATION'
bad cut-pixels 'view cut 3\nwall 10,20 30,40 50,60' 'line 2: "10,20" is not 3:dx,dy'
bad cut-other 'view cut 3\nwall 2:0,1 2:1,0 2:0,-1' '"2:0,1" is not 3:dx,dy'
bad cut-word 'view cut 3\nfloor soil' 'a cut has only wall presumed'
printf 'view cut 3\nwall 3:0,1 3:1,0 3:0,-1\nsymbol unicorn 3:0,0\n' > bad.txt
ok cut-symbol 4 'no symbol unicorn' $W map c12.wpj b.svg --views plan --sketch bad.txt
# Walls as two open lines: the marks stand at the walls, not on a line between their ends that nobody drew
ok op-new 0 'op.wpj' $W new op.wpj Acik
printf 'From,To,Uzak,Klino,Pusula,L,R,U,D\n-,0,,,,1,1,2,1\n0,1,10,0,0,1,1,2,1\n1,2,10,0,0,5,5,2,1\n2,3,10,0,0,1,1,2,1\n' > op.csv
ok op-enter 0 'op.wpj' $W enter op.wpj O op.csv --units m --write
printf 'view plan\nwall 0:-1,0 1:-1,0 2:-5,0 3:-1,0\nwall 0:1,0 1:1,0 2:5,0 3:1,0\n' > op.txt
ok op-map 0 'cross_sections: A=2' $W map op.wpj op.svg --sketch op.txt --cuts 2 --scale 1:100 --views plan
ok op-marks 0 'at the walls' python3 - op.svg <<'PY'
import re, sys
g = re.search(r'id="cut-marks".*?</g>', open(sys.argv[1], encoding='utf-8').read(), re.S).group(0)
x = [float(v) for v in re.findall(r'<text x="([^"]*)"', g)]
print('at the walls' if len(x) == 2 and 95 < abs(x[1] - x[0]) < 135 else x)
PY
# Two surveys meet at 1 and measured its sides looking opposite ways: a drawn section goes with the one it is like
ok jo-new 0 'jo.wpj' $W new jo.wpj Iki
printf 'From,To,Uzak,Klino,Pusula,L,R,U,D\n0,1,10,0,0,1,4,2,1\n' > jo1.csv
printf 'From,To,Uzak,Klino,Pusula,L,R,U,D\n-,1,,,,4,1,2,1\n1,2,10,0,180,4,1,2,1\n' > jo2.csv
ok jo-1 0 'jo.wpj' $W enter jo.wpj J1 jo1.csv --units m --write
ok jo-2 0 'jo.wpj' $W enter jo.wpj J2 jo2.csv --units m --write
printf 'view cut 1\nwall 1:-1,-1 1:4,-1 1:4,2 1:-1,2\n' > jo.txt
ok jo-map 0 'goes with the one towards 0 degrees' $W map jo.wpj jo.svg --sketch jo.txt
# A long shot does not make a section slow
ok lo-new 0 'lo.wpj' $W new lo.wpj Uzun
printf 'From,To,Uzak,Klino,Pusula,L,R,U,D\n0,1,90,0,20,.5,.5,.6,.5\n1,2,90,0,30,.5,.5,.6,.5\n2,3,90,0,20,.5,.5,.6,.5\n3,4,90,0,30,.5,.5,.6,.5\n' > lo.csv
ok lo-enter 0 'lo.wpj' $W enter lo.wpj L lo.csv --units m --write
ok lo-map 0 'cross_sections: 1, 2, 3, 4' timeout 10 $W map lo.wpj lo.svg --cuts all
ok lo-kml 0 'passage_polygons: 1' $W export lo.wpj kml lo.kml --at '0 37.1 31.1' --decl 5
# What is known near a station stands in its estimated section. A passage to the north, 6 m wide and 3 m high: right is east.
cat > fi.csv <<'END'
From,To,Uzak,Klino,Pusula,L,R,U,D,Not
-,0,,,,3,3,2,1,
0,1,10,0,0,3,3,2,1,sarkit ve kil
1,2,10,0,0,3,3,2,1,
2,3,10,0,0,3,3,2,1,burada kesit
3,4,10,0,0,3,3,2,1,a muddy section of the cave
4,5,10,0,0,1,1,1,1,buyuk kaya
5,6,10,0,0,20,20,12,3,balkon ve su
6,7,10,0,0,3,3,2,1,kesit yok
7,8,10,0,0,3,3,2,,cross section
8,9,10,0,0,3,3,2,1,dikit su kaya cakil
9,10,10,0,0,3,3,2,1,
END
ok fi-new 0 'fi.wpj' $W new fi.wpj Dolu
ok fi-enter 0 'fi.wpj' $W enter fi.wpj F fi.csv --units m --write
cat > inside.py <<'PY'
# The signs in the sections of a sheet, in metres from the left end and from the floor of the outline, and whether they are inside.
import re, sys
s = open(sys.argv[1], encoding='utf-8').read()
g = s[s.index('<g id="cross-sections"'):]
depth = 0
for m in re.finditer(r'<g\b|</g>', g):
    depth += 1 if m.group(0) != '</g>' else -1
    if not depth: g = g[:m.start()]; break
scale = [float(q) for q in re.findall(r'\(1:(\d+)\)|(?:kesitler|Ölçek) 1:(\d+)', g) for q in q if q]
scale = scale[-1] if scale else float(sys.argv[2])
d = re.search(r'<path d="(M[^"]*C[^"]*)"', g).group(1)
v = [float(q) for q in re.findall(r'-?\d+\.?\d*', d)]
p = [(v[0], v[1])]
for i in range(2, len(v) - 5, 6):   # the curve itself, not its handles
    a, b, c, e = p[-1], v[i:i + 2], v[i + 2:i + 4], v[i + 4:i + 6]
    for t in [k / 8 for k in range(1, 9)]: p.append(tuple(a[n] * (1 - t) ** 3 + 3 * b[n] * t * (1 - t) ** 2 + 3 * c[n] * t * t * (1 - t) + e[n] * t ** 3 for n in (0, 1)))
def inside(x, y):
    r = False
    for (ax, ay), (bx, by) in zip(p, p[1:] + p[:1]):
        if (ay > y) != (by > y) and x < (bx - ax) * (y - ay) / (by - ay) + ax: r = not r
    return r
left, low, top = min(q[0] for q in p), max(q[1] for q in p), min(q[1] for q in p)
k, all_in, out = scale / 1000, True, []
for x, y, z in re.findall(r'<g transform="translate\(([-\d.]+) ([-\d.]+)\) scale\(([\d.]+)\)', g):
    x, y, z = float(x), float(y), float(z)
    all_in &= all(inside(x + a * z, y + b * z) for a in (-.34, .34) for b in (-.45, .45))
    out.append('at %.1f from %.1f to %.1f' % ((x - left) * k, (low - y - z / 2) * k, (low - y + z / 2) * k))
print('inside' if all_in and out else 'OUTSIDE', 'high %.1f' % ((low - top) * k), '; '.join(out))
PY
ok fill-notes 0 "cross_section_content: A-A': stalactite (note), clay (note)" $W map fi.wpj f1.svg --format plain --cuts 1 --scale 1:200
ok fill-says-assumed 0 "their place in the section is assumed: A-A': stalactite, clay" $W map fi.wpj f1.svg --format plain --cuts 1 --scale 1:200 --force
ok fill-inside 0 'inside high 3.' python3 inside.py f1.svg 200
ok fill-hangs 0 'from 2.' python3 inside.py f1.svg 200
printf 'From,To,Uzak,Klino,Pusula,L,R,U,D,Not\n-,0,,,,3,3,2,1,\n0,1,10,0,0,3,3,2,1,cakil\n1,2,10,0,0,3,3,2,1,\n' > gr.csv
ok fill-ground-new 0 'gr.wpj' $W new gr.wpj Zemin
ok fill-ground-enter 0 'gr.wpj' $W enter gr.wpj G gr.csv --units m --write
printf 'view cut 1\nwall 1:-3,-1 1:3,-1 1:3,2 1:-3,2\n' > own.txt
ok fill-legend 0 '>Gravel<' sh -c "$W map gr.wpj g1.svg --cuts 1 --formations notes >/dev/null 2>&1; cat g1.svg"
ok fill-drawn-stays 0 'none' sh -c "$W map gr.wpj g2.svg --format plain --cuts 1 --sketch own.txt 2>&1 | grep cross_section_content || echo none"
ok fill-off 0 'none' sh -c "$W map fi.wpj f2.svg --format plain --cuts 1 --cut-content none 2>&1 | grep 'cross_section_content\|speleokit:' || echo none"
ok fill-no-formations 0 'none' sh -c "$W map fi.wpj f2.svg --force --format plain --cuts 1 --formations none 2>&1 | grep cross_section_content || echo none"
ok fill-default-format 0 'none' sh -c "$W map fi.wpj f2.svg --force --cuts 1 2>&1 | grep cross_section_content || echo none"
ok fill-bad 2 '--cut-content is known or none' $W map fi.wpj f2.svg --force --cuts 1 --cut-content all
ok fill-many 0 "A-A': water (note, depth not known), stalagmite (note), boulders (note), gravel (note)" $W map fi.wpj f3.svg --format framed --cuts 9 --scale 1:200
ok fill-many-inside 0 'inside high 3.' python3 inside.py f3.svg 200
# From the plan of the sketch: at its side, if it is at most 2 m before or behind the section
printf 'view plan\nsymbol stalagmite 2:2,0.5\nsymbol column 2:-1.5,0\nsymbol crystal 2:0,5\nboulder 2:0.2,-0.5 2:1,-0.5 2:1,0.5 2:0.2,0.5\nstream 0:-2,0 1:-2.4,0 2:-2.4,0 3:-2,0\n' > side.txt
ok side-content 0 "A-A': stream (sketch, depth not known), boulder 1.1 m wide, height not known (sketch), stalagmite (sketch), column (sketch)" $W map fi.wpj h1.svg --format plain --cuts 2 --sketch side.txt --scale 1:200
ok side-far 0 'none' sh -c "$W map fi.wpj h1.svg --force --format plain --cuts 2 --sketch side.txt 2>&1 | grep 'content.*crystal' || echo none"
printf 'view plan\nsymbol stalagmite 2:2,0.5\n' > one.txt
ok side-right-map 0 'cross_sections: A=2' $W map fi.wpj h2.svg --format plain --cuts 2 --sketch one.txt --scale 1:200
ok side-right 0 'inside high 3.1 at 5.' python3 inside.py h2.svg 200
printf 'view section\nboulder 2:-0.6,-1 2:0.6,-1 2:0.6,0.1 2:-0.6,0.1\nwater 1:0,-0.4 2:1,-0.4 2:1,-1 1:0,-1\n' > long.txt
ok long-section 0 "A-A': water (long section), boulder 1.5 m high (long section)" $W map fi.wpj h3.svg --format plain --cuts 2 --sketch long.txt --section 0
ok turned-off-by-fact 0 'none' sh -c "$W fact fi.wpj 'map cut-content' none >/dev/null 2>&1; $W map fi.wpj h4.svg --format plain --cuts 1 2>&1 | grep cross_section_content || echo none; $W fact fi.wpj 'map cut-content' --remove >/dev/null 2>&1"
# Known sizes at the scale of the section
ok size-fact 0 'formation 2 stalagmite' $W fact fi.wpj 'formation 2 stalagmite' 'height 1.5 at 1,0'
ok size-map 0 "A-A': stalagmite 1.5 m high (fact)" $W map fi.wpj z1.svg --format plain --cuts 2 --scale 1:200
ok size 0 'inside high 3.1 at 4.0 from 0.' python3 inside.py z1.svg 200
ok size-top 0 'from 0.1 to 1.6' python3 inside.py z1.svg 200
ok size-too-high 0 'stalagmite 9.0 m high, drawn smaller to fit (fact)' sh -c "$W fact fi.wpj 'formation 2 stalagmite' 'height 9' >/dev/null; $W map fi.wpj z2.svg --format plain --cuts 2 --scale 1:200 2>&1"
ok size-too-high-inside 0 'inside' python3 inside.py z2.svg 200
$W fact fi.wpj 'formation 2 stalagmite' --remove > /dev/null
# Wall shots all around in one plane are the outline; it is no egg through the LRUDs
python3 - <<'PY'
import math
def shot(x, y): return '1,ws,%.3f,%.2f,%d,,,,' % (math.hypot(x, y), math.degrees(math.atan2(y, abs(x))), 90 if x >= 0 else 270)
pts = [(2, -.9), (3, -.8), (3, .1), (1.2, .3), (1, 1.8), (-.4, 2), (-.6, .6), (-2, .5), (-2.5, -.2), (-2, -1), (.8, -1)]
head = ['From,To,Uzak,Klino,Pusula,L,R,U,D', '-,0,,,,3,3,2,1']
def write(name, rows): open(name, 'w').write('\n'.join(rows) + '\n')
write('ri.csv', head + ['0,1,10,0,0,2.5,3,2,1'] + [shot(*p) for p in pts] + ['1,2,10,0,0,3,3,2,1'])
# Left, right and up at 1, shots down to both sides: enough. At 2 only left and right.
write('in.csv', head + ['0,1,10,0,0,2,2,2,', '1,ws,2,-45,90,,,,', '1,ws,2,-45,270,,,,', '1,2,10,0,0,2,2,,', '2,3,10,0,0,2,2,2,1'])
# A passage that leaves to the east in the plane of the section, and a loop in that plane around a pillar
write('jn.csv', head[:1] + ['-,0,,,,1,1,1,1', '0,1,10,0,0,1,1,1,1', '1,2,10,0,0,1,1,1,1', '1,1a,12,0,90,.5,.5,.6,.5'])
write('lp.csv', head[:1] + ['-,0,,,,.5,.5,.5,.5', '0,1,10,0,0,.5,.5,.5,.5', '1,ws,6,0,90,,,,', '1,ws,6,85,90,,,,', '1,2,10,0,0,.5,.5,.5,.5', '1,a,4,0,90,.5,.5,.5,.5', 'a,b,4,90,0,.5,.5,.5,.5', 'b,c,4,0,270,.5,.5,.5,.5', 'c,1,4,-90,0,,,,'])
PY
for n in ri in jn lp; do
    ok $n-new 0 "$n.wpj" $W new $n.wpj Deneme
    ok $n-enter 0 "$n.wpj" $W enter $n.wpj S$n $n.csv --units m --write
done
ok ring 0 'cross_sections_outlined_by_wall_shots: 1 (11)' $W map ri.wpj ri.svg --format plain --cuts 1 --scale 1:100
ok ring-shape 0 'through the shots' python3 - ri.svg <<'PY'
import re, sys
s = open(sys.argv[1], encoding='utf-8').read()
g = s[s.index('<g id="cross-sections"'):]
scale = [q for q in re.findall(r'\(1:(\d+)\)|kesitler 1:(\d+)', g) for q in q if q]
k = float(scale[-1] if scale else 100) / 1000
d = re.search(r'<path d="(M[^"]*C[^"]*)"', g).group(1)
v = [float(q) for q in re.findall(r'-?\d+\.?\d*', d)]
p = [(v[0], v[1])] + [(v[i + 4], v[i + 5]) for i in range(2, len(v) - 5, 6)]
left, low = min(q[0] for q in p), max(q[1] for q in p)
m = [((x - left) * k - 2.5, (low - y) * k - 1) for x, y in p]
near = lambda x, y: any(abs(a - x) < .06 and abs(b - y) < .06 for a, b in m)
print('through the shots' if near(1.2, .3) and near(1, 1.8) and near(-.6, .6) and not near(2.1, 1.4) else m)
PY
ok incomplete 0 'cross_sections: A=1' $W map in.wpj in.svg --format plain --cuts 1
ok incomplete-too-little 2 'station 2 has no complete LRUD' $W map in.wpj in2.svg --format plain --cuts 2
cat > lines.py <<'PY'
import re, sys
s = open(sys.argv[1], encoding='utf-8').read()
d = re.search(r'<path d="(M[^"]*C[^"]*)"', s[s.index('<g id="cross-sections"'):]).group(1)
print('closed' if d[-1] == 'Z' else 'open', d.count('M'))
PY
ok side-passage-map 0 'A=1' $W map jn.wpj jn.svg --format plain --cuts 1
ok side-passage 0 'open 1' python3 lines.py jn.svg
ok pillar-map 0 'A=1' $W map lp.wpj lp.svg --format plain --cuts 1
ok pillar 0 'closed 2' python3 lines.py lp.svg
# Places: those that the notes ask for first
ok cuts 0 'asked_for_in_notes: 3' $W cuts fi.wpj
ok cuts-impossible 0 'asked_for_but_not_possible: 8' $W cuts fi.wpj
ok cuts-first 0 '1,3,yes,LRUD' $W cuts fi.wpj --csv
ok cuts-note 0 'burada kesit' $W cuts fi.wpj --limit 1
ok cuts-json 0 '"possible":"no"' $W cuts fi.wpj --json
ok cuts-reason 0 'its note tells of a ledge or balcony, water' $W cuts fi.wpj
ok cuts-largest 0 'the largest section of all (40.0 m wide, 15.0 m high)' $W cuts fi.wpj
ok cuts-auto 0 'auto: 3,' $W cuts fi.wpj
ok cuts-same 0 'same' sh -c "$W cuts fi.wpj 2>/dev/null | sed -n 's/^auto: //p' | tr , '\n' | sort > x1; $W map fi.wpj a2.svg --format plain 2>/dev/null | sed -n 's/^cross_sections: //p' | sed 's/, /\n/g' | sed 's/.*=//' | sort > x2; grep -q 3 x1 && cmp x1 x2 && echo same"
ok cuts-missed 0 'Notes ask for a cross section that is not on the sheet: 3 "burada kesit", 8 "cross section"' $W map fi.wpj a3.svg --format plain --cuts 1
ok cuts-missed-details 0 'only 8' sh -c "$W map fi.wpj de.svg --format plain --cuts 3 --page A3 --detail 1:100 > de.out 2>&1 || exit 1; grep -q 'detail_sheets: [2-9]' de.out && ! grep 'Notes ask.*burada' de.out && grep -q 'Notes ask.*: 8' de.out && echo only 8"
ok cuts-rings 0 'the surveyors measured its outline (11 wall shots in one plane)' $W cuts ri.wpj
# A hall beside small passages: each at a scale at which something can be seen, and it says so
ok own-scale 0 'cross_sections_at_another_scale' $W map fi.wpj o1.svg --format plain --cuts 1,6,9 --page A3 --scale 1:750
ok own-scale-names 0 '(1:' grep -A400 'id="cross-sections"' o1.svg
[ $fails -eq 0 ] && echo "all tests of cross sections passed" || { echo "$fails failed"; exit 1; }
