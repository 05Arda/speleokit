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
[ $fails -eq 0 ] && echo "all tests of cross sections passed" || { echo "$fails failed"; exit 1; }
