#!/bin/sh
# Tests of the facts that a user tells (PROJECT.kit) and of formations, on small invented caves. Run by "make test".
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
no() {   # name, text that must not be in the output, command...
    name=$1 bad=$2; shift 2
    out=$("$@" 2>&1); got=$?
    if [ $got -ne 0 ] || printf '%s' "$out" | grep -qF -- "$bad"; then echo "FAIL: $name (exit $got, must not say \"$bad\")"; fails=$((fails + 1)); fi
}
# The bodies among the formations of an .obj, sorted by east: closed, east, north, bottom, top, width, west end, east end
cat > bodies.py <<'PY'
import sys, collections
v, faces, on = [], [], False
for l in open(sys.argv[1], encoding='utf-8'):
    w = l.split()
    if not w: continue
    if w[0] == 'o': on = w[1].startswith('Formations')
    elif w[0] == 'v': v.append([float(x) for x in w[1:4]])
    elif w[0] == 'f' and on: faces.append([int(x.split('/')[0]) - 1 for x in w[1:]])
up = {}
def top(a):
    up.setdefault(a, a)
    while up[a] != a: a = up[a]
    return a
for t in faces:
    for k in t[1:]: up[top(k)] = top(t[0])
sets = collections.defaultdict(list)
for t in faces: sets[top(t[0])].append(t)
out = []
for s in sets.values():
    e = collections.Counter((t[i], t[(i + 1) % 3]) for t in s for i in range(3))
    p = [v[i] for t in s for i in t]
    lo = [min(q[k] for q in p) for k in range(3)]; hi = [max(q[k] for q in p) for k in range(3)]
    out.append(['closed' if all(n == 1 and e.get((b, a)) == 1 for (a, b), n in e.items()) else 'OPEN', (lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, lo[2], hi[2], (hi[0] - lo[0] + hi[1] - lo[1]) / 2, lo[0], hi[0]])
out.sort(key=lambda b: b[1])
def close(a, b, by): return abs(a - b) <= by
sys.exit(0 if eval(sys.argv[2]) else print('closed %d' % sum(b[0] == 'closed' for b in out), out))
PY
body() { name=$1; shift; out=$(python3 bodies.py "$@" 2>&1); if [ $? -ne 0 ] || [ -n "$out" ]; then echo "FAIL: $name: $2"; printf '%s\n' "$out" | head -5; fails=$((fails + 1)); fi; }

# One project with two surveys; the second has stations with a prefix and odd names
ok new 0 'c.wpj' $W new c.wpj Deneme
printf 'From,To,Uzak,Klino,Pusula,L,R,U,D,Not\n-,0,,,,4,4,4,1,\n0,1,10,0,90,4,4,4,1,Dikit ve guano\n1,2,10,0,90,4,4,4,1,Kristal baba 2\n2,3,10,0,90,4,4,4,1,Su başlangıcı\n3,4,10,0,90,4,4,4,1,geniş taş yaninda 3 m\n4,5,10,0,90,4,4,4,1,\n' > a.csv
ok enter 0 'c.wpj' $W enter c.wpj A a.csv --units m --write --encoding cp1254
ok add-b 0 'written: true' $W add c.wpj survey B 'Second' --create --write
ok lines-b 0 'written: true' $W insert-lines c.wpj B end '#UNITS Meters Order=DAV' '#PREFIX K1' 'k-1	ş2	6	0	0	<2,2,2,1>' 'ş2	q*3?	6	0	0	<2,2,2,1>' 'q*3?	z=4	6	0	0	<2,2,2,1>' --write --encoding cp1254
ok facts-none 0 'file: c.kit' $W facts c.wpj
ls c.kit >/dev/null 2>&1 && { echo 'FAIL: facts only reads'; fails=$((fails + 1)); }

# The general facts
ok entrance 0 'now: entrance = 1' $W fact c.wpj entrance 1
ok entrance-map 0 'id="plan"' sh -c "$W map c.wpj e.svg --format framed --branch A >/dev/null; cat e.svg"
ok entrance-depth 0 'Girişe göre' cat e.svg
ok entrance-missing 4 'no station 77 in the project' $W fact c.wpj entrance 77
ok entrance-force 0 'now: entrance = 77' $W fact c.wpj entrance 77 --force
ok entrance-change 0 'before: entrance = 77' $W fact c.wpj entrance 0
ok entrance-two 2 'expected entrance = STATION' $W fact c.wpj entrance '0 1'
ok coordinates 0 'now: coordinates = 0 37.6381 31.4022 812' $W fact c.wpj coordinates '0 37.6381 31.4022 812'
ok coordinates-plain 0 'coordinates = 37.6381,31.4022' $W fact c.wpj coordinates '37.6381,31.4022'
ok coordinates-bad 2 'LATITUDE LONGITUDE' $W fact c.wpj coordinates 'north 5'
ok coordinates-station 4 'no station 99' $W fact c.wpj coordinates '99 37.6381 31.4022'
ok word 0 'now: word beyaz baba = stalagmite' $W fact c.wpj 'word Beyaz  BABA' stalagmite
ok word-bad 2 'expected WORDS = one of' $W fact c.wpj 'word baba' lava
ok word-remove 0 'now: null' $W fact c.wpj 'word BEYAZ baba' --remove
ok sheet 0 'now: sheet il = Antalya' $W fact c.wpj 'sheet İli' Antalya
ok sheet-branch 0 'now: ? @B sheet il = Burdur' $W fact c.wpj 'sheet il' Burdur --branch B --assumed
ok sheet-key 2 'unknown key of the sheet; choose from ad il' $W fact c.wpj 'sheet renk' mavi
ok sheet-a 0 'Antalya</text>' sh -c "$W map c.wpj sa.svg --format framed --branch A >/dev/null; cat sa.svg"
no sheet-a-sure 'Assumed' $W map c.wpj sa.svg --format framed --branch A --force
ok sheet-b 0 'Assumed, nobody confirmed it: @B sheet il = Burdur (c.kit)' $W map c.wpj sb.svg --format framed --branch B
ok sheet-b-text 0 'Burdur</text>' cat sb.svg
printf 'il = Konya\n' > antet.txt
no sheet-overruled 'Assumed' $W map c.wpj sb.svg --format framed --branch B --antet antet.txt --force
ok sheet-certain 0 'now: @B sheet il = Burdur' $W fact c.wpj 'sheet il' Burdur --branch B
ok branch-missing 4 'no book or survey named C' $W fact c.wpj 'sheet il' X --branch C
ok key-unknown 2 'unknown fact weather; choose from entrance, coordinates' $W fact c.wpj weather good
ok value-missing 2 'a value is missing' $W fact c.wpj entrance
ok remove-missing 4 'there is no fact sheet koy' $W fact c.wpj 'sheet koy' --remove
ok facts 0 'sheet il' $W facts c.wpj
ok facts-json 0 '"status":"confirmed"' sh -c "$W facts c.wpj --json | tr -d ' '"
# The file belongs to the user: comments, order and blank lines stay; a line that is there twice counts once
printf '# ours\n\nentrance = 0\n  # why: see page 3\nentrance = 2\nsheet il = Antalya' > c.kit
ok keep 0 'before: entrance = 2' $W fact c.wpj entrance 1
printf '# ours\n\n  # why: see page 3\nentrance = 1\nsheet il = Antalya\n' > want.kit
ok keep-lines 0 'same' sh -c 'cmp c.kit want.kit && echo same'
printf 'entrance = 0\nentrance = 2\n' > c.kit
ok remove-both 0 'now: null' $W fact c.wpj entrance --remove
ok remove-both-gone 0 'none' sh -c 'grep -q entrance c.kit || echo none'
printf 'entrance\n' > c.kit
ok file-bad 2 'c.kit line 1: expected KEY = VALUE' $W facts c.wpj
printf 'formation 1 lava = yes\n' > c.kit
ok file-bad-map 2 'c.kit line 1: unknown sign lava' $W map c.wpj x.svg --format plain --branch A
printf '# ours\n' > c.kit

# Words of notes
ok words 0 '1=stalagmite, 1=guano, 2=crystal, 3=spring, 4=boulders' $W map c.wpj w.svg --format plain --branch A
ok words-unknown 0 'Words not understood in notes with a sign: baba (2); genis (4). If' $W map c.wpj w1.svg --format framed --branch A
ok words-legend 0 'Su başlangıcı, kaynak' cat w.svg
ok words-legend-crystal 0 'Kristal</text>' cat w1.svg
ok words-default 0 'Crystals</text>' sh -c "$W map c.wpj w2.svg --formations notes --branch A >/dev/null 2>&1; cat w2.svg"
no words-no-water '=water' $W map c.wpj w3.svg --format plain --branch A
printf 'view plan\nstream 3:-2,0 3:2,0\nsymbol crystal 5:0,0\n' > stream.txt
ok words-stream 0 'Su başlangıcı, kaynak' sh -c "$W map c.wpj w4.svg --format plain --branch A --sketch stream.txt >/dev/null; cat w4.svg"
$W model c.wpj small.obj --formations notes --branch A >/dev/null 2>&1
ok word-big 0 'word baba = big' $W fact c.wpj 'word baba' big
ok word-big-map 0 '2=crystal (big)' $W map c.wpj w5.svg --format plain --branch A
no word-big-known 'baba (2)' $W map c.wpj w6.svg --format plain --branch A
printf 'baba = nothing\n' > nw.txt
no words-option-first '(big)' $W map c.wpj w7.svg --format plain --branch A --note-words nw.txt
$W model c.wpj large.obj --formations notes --branch A >/dev/null 2>&1
body crystal-small small.obj 'len(out) == 9 and all(b[0] == "closed" for b in out) and close(max(b[4] for b in out[1:8]), -0.65, 0.2)'
body crystal-big large.obj 'len(out) == 9 and close(max(b[4] for b in out[1:8]), -0.1, 0.25)'
ok crystal-stl 0 'closed_surface: true' $W model c.wpj s.stl --formations notes --branch A --cell 0.07
ok crystal-feature-size 2 'crystal needs 2 positive sizes' sh -c "echo 'crystal 5 0,1 2' > ft.txt; $W model c.wpj ft.obj --branch A --features ft.txt"
ok crystal-feature 0 'features: 1' sh -c "echo 'crystal 5 -2,1 1.5 1' > ft.txt; $W model c.wpj ft.obj --branch A --features ft.txt"

# Formation facts: what is wrong
F="$W fact c.wpj"
ok f-sign 2 'unknown sign dikit (stalagmite?); choose from stalagmite' $F 'formation 1 dikit' yes
ok f-order 2 'the station comes first' $F 'formation stalagmite 1' yes
ok f-short 2 'expected formation STATION SIGN' $F 'formation 1' yes
ok f-blank 2 'a station name has no blanks' $F 'formation 1 2 guano' yes
ok f-station 4 'no station 1x' $F 'formation 1x guano' yes
ok f-station-case 4 '(K1:k-1?)' $F 'formation K-1 guano' yes
ok f-value 2 'unknown word tall; a formation is yes' $F 'formation 1 guano' 'tall 3'
ok f-number 2 'height needs a number of metres' $F 'formation 1 stalagmite' 'height big'
ok f-cm 2 'it is in metres' $F 'formation 1 stalagmite' 'height 300'
ok f-hide 2 'hide stands alone' $F 'formation 1 stalagmite' 'hide big'
ok f-at 2 'at needs metres east and north' $F 'formation 1 stalagmite' 'at 1 2'
ok f-twice 2 'radius or width is there twice' $F 'formation 1 stalagmite' 'radius 1 width 2'
ok f-bolt 2 'a bolt has no size' $F 'formation 1 bolt' big

# Formation facts: what they do
ok f-set 0 'now: formation 1 stalagmite = at 0.5,-1 height 3' $F 'formation 1 STALAGMITE' 'at 0.5,-1 height 3'
ok f-hide-guano 0 'now: formation 1 guano = hide' $F 'formation 1 guano' hide
ok f-stone 0 'height 1.5 width 2.4' $F 'formation 4 boulders' 'height 1.5 width 2.4' --assumed
ok f-crystal 0 'crystal' $F 'formation 2 crystal' 'radius 0.6 height 1.2'
ok f-other-branch 0 'K1:k-1' $F 'formation K1:k-1 stalagmite' 'height 1.5'
ok f-map 0 'formations_from_notes: 1=stalagmite (fact: at 0.5,-1 height 3), 2=crystal (fact: radius 0.6 height 1.2), 3=spring, 4=boulders (fact: height 1.5 width 2.4), 1=guano (hidden by a fact)' $W map c.wpj f.svg --format plain --branch A
no f-map-hidden 'gübresi' cat f.svg
no f-skip 'k-1' $W map c.wpj f1.svg --format framed --branch A
ok f-assumed 0 'Assumed, nobody confirmed it: formation 4 boulders = height 1.5 width 2.4' $W map c.wpj f2.svg --format framed --branch A
ok f-default-map 0 'Stalagmites</text>' sh -c "$W map c.wpj f3.svg --branch A >/dev/null 2>&1; cat f3.svg"
no f-default-off 'Stalagmites' sh -c "$W map c.wpj f4.svg --branch A --formations none 2>&1; cat f4.svg"
ok f-model 0 'Sizes from facts: 1=stalagmite height 3 m; 2=crystal height 1.2 m, radius 0.6 m; 4=boulders height 1.5 m, radius 1.2 m' $W model c.wpj f.obj --formations notes --branch A
no f-model-known 'are assumed' $W model c.wpj f5.obj --formations notes --branch A
body f-model-stalagmite f.obj 'len(out) == 9 and close(out[0][1], 10.5, .05) and close(out[0][2], -1, .05) and close(out[0][4], 2, .15)'
body f-model-stone f.obj 'close(out[8][5], 2.4, .3) and close(out[8][4], .5, .2) and abs(out[8][1] - 40) < 3'
body f-model-crystal f.obj 'close(max(b[4] for b in out[1:8]), .2, .2) and close(max(b[7] for b in out[1:8]) - min(b[6] for b in out[1:8]), 1.1, .15)'
ok f-cut-set 0 'height 9' $F 'formation 1 stalagmite' 'height 9 radius 0.5'
ok f-cut 0 'Cut down, because the passage is lower there: 1=stalagmite to' $W model c.wpj f6.obj --formations notes --branch A
ok f-out-set 0 'at 1,30' $F 'formation 1 stalagmite' 'height 2 at 1,30'
ok f-out 0 'Left out, because the place given is outside the modelled passage: 1=stalagmite' $W model c.wpj f7.obj --formations notes --branch A
ok f-out-map 0 'The place given for stalagmite at station 1 is outside' $W map c.wpj f8.svg --format framed --branch A
# With a sketch that shows the same: once, with the size of the fact and the place of the drawing
$F 'formation 1 stalagmite' 'height 3' >/dev/null 2>&1
printf 'view plan\nsymbol stalagmite 1:1,1.5 5:0,0\nsymbol guano 1:0,0\nboulder 4:-1,1 4:1,1 4:1,3 4:-1,3\n' > sk.txt
ok f-sketch 0 'A fact says there is no guano at station 1' $W model c.wpj g.obj --formations notes --branch A --sketch sk.txt
body f-sketch-once g.obj 'len(out) == 10 and close(out[0][1], 11, .05) and close(out[0][2], 1.5, .05) and close(out[0][4], 2, .15) and close(out[8][2], 2, .2) and close(out[8][5], 2.4, .3) and out[9][4] < 1'
ok f-sketch-map 0 '3 stalagmites' sh -c "$W map c.wpj g.svg --format framed --branch A --views plan --cuts none --sketch sk.txt >/dev/null; echo \$(grep -c 'M0 -.5V.05L-.35 .5' g.svg) stalagmites"
$F 'formation 1 stalagmite' 'height 3 at 0,-1' >/dev/null 2>&1
$W model c.wpj g2.obj --formations notes --branch A --sketch sk.txt >/dev/null 2>&1
body f-sketch-moved g2.obj 'len(out) == 10 and close(out[0][1], 10, .05) and close(out[0][2], -1, .05)'
ok f-sketch-map-moved 0 '3 stalagmites moved' sh -c "$W map c.wpj g2.svg --format framed --branch A --views plan --cuts none --sketch sk.txt >/dev/null; echo \$(grep -c 'M0 -.5V.05L-.35 .5' g2.svg) stalagmites \$(cmp -s g.svg g2.svg || echo moved)"
$F 'formation 1 stalagmite' 'height 3' >/dev/null 2>&1
# --features go before facts, those before notes
echo 'stalagmite 1 0,0 1 0.4' > one.txt
ok f-features 0 'Taken from --features instead: 1=stalagmite' $W model c.wpj h.obj --formations notes --branch A --features one.txt
body f-features-once h.obj 'len(out) == 8'
# A fact of the branch goes before a general one; the note yes brings back what a note denies
$F 'formation 1 stalagmite' hide --branch A >/dev/null 2>&1
ok f-branch 0 '1=stalagmite (hidden by a fact)' $W map c.wpj i.svg --format plain --branch A
ok f-remove 0 'now: null' $F 'formation 1 Stalagmite' --remove --branch A
ok f-removed 0 '1=stalagmite (fact: height 3)' $W map c.wpj i1.svg --format plain --branch A
# Prefixes and odd names, in a section unrolled along the cave too
for s in 'K1:ş2' 'K1:q*3?' 'K1:z=4'; do ok "f-odd $s" 0 "now: formation $s column = radius 0.3 at 1,0" $F "formation $s column" 'radius 0.3 at 1,0' --encoding cp1254; done
ok f-odd-map 0 'K1:ş2=column (fact: radius 0.3 at 1,0)' $W map c.wpj j.svg --format plain --branch B --section unrolled
ok f-odd-map-2 0 'K1:z=4=column (fact: radius 0.3 at 1,0)' $W map c.wpj j1.svg --format plain --branch B
ok f-odd-model 0 'formations_from_notes_and_sketch: 4' $W model c.wpj j.obj --branch B
ok f-odd-remove 0 'now: null' $F 'formation K1:z=4 column' --remove
# Options of the map that a project remembers
ok mf-new 0 'mf.wpj' $W new mf.wpj Hatirla
printf 'From,To,Uzak,Klino,Pusula,L,R,U,D,Not\n-,0,,,,2,2,2,1,\n0,1,8,-5,75,3,3,3,1.2,kristal\n1,2,9,-4,92,3,3,3,1.4,dev blok\n2,3,9,2,80,3,3,3,1,\n' > mf.csv
ok mf-enter 0 'mf.wpj' $W enter mf.wpj M mf.csv --units m --date 2025-06-14 --write
printf 'view cut 1\nwall 1:-2,-1.2 1:4,-1.2 1:4,3 1:-2,3\n' > mf.txt
ok mf-cuts 0 'map cuts = all' $W fact mf.wpj 'map cuts' all
ok mf-format 0 'map format = plain' $W fact mf.wpj 'map format' plain
ok mf-sketch 0 '@M map sketch = mf.txt' $W fact mf.wpj 'map sketch' mf.txt --branch M
ok mf-bad 2 'expected map OPTION, one of format cuts' $W fact mf.wpj 'map color' red
ok mf-used 0 'options_from_facts: format=plain, cuts=all' $W map mf.wpj mf1.svg
ok mf-branch 0 'cross_sections_from_sketch: 1' $W map mf.wpj mf2.svg --branch M
ok mf-side 0 'to the right, but the measured distance is 3.0 m' $W map mf.wpj mf3.svg --branch M
ok mf-over 0 'cross_sections: A=1' $W map mf.wpj mf4.svg --cuts 1
ok mf-date 0 'Ölçüm: 14.06.2025' cat mf1.svg
ok mf-estimate 0 'Enine kesit (LRUD ölçülerinden tahmin)' cat mf1.svg
ok mf-position 0 '36.500000 N, 31.500000 E, elevation unknown' $W fact mf.wpj coordinates '0 36.5 31.5'
# The model reads the notes by itself, and a size that cannot be right does not leave the cave
ok mf-model 0 'formations_from_notes: 1=crystal, 2=boulders (big)' $W model mf.wpj mf.obj
ok mf-typo 0 'formation 1 crystal = height 40' $W fact mf.wpj 'formation 1 crystal' 'height 40'
ok mf-cut 0 'Cut down' $W model mf.wpj mf5.obj
ok mf-inside 0 'inside' awk '/^o /{f=/Formations/} /^v / && f && ($4 > 6 || $2 < -6 || $2 > 34){bad=1} END{print bad ? "outside" : "inside"}' mf5.obj
# A place that can be read in two ways is refused; one that cannot is taken
ok two-ways 2 '37.0, not 37' $W fact mf.wpj coordinates '1 37.5 31'
ok one-way 0 '37.500000 N, 31.000000 E, elevation unknown' $W fact mf.wpj coordinates '1 37.5 31.0'
# hide is the only fact: the sketch still draws it, and a warning says so, in the default format too
printf 'view plan\nsymbol stalagmite 1:0.5,0\nboulder 2:-0.5,-0.5 2:0.5,-0.5 2:0.5,0.5 2:-0.5,0.5\nview cut 1\nwall 1:-3,-1.2 1:3,-1.2 1:3,3 1:-3,3   # all around\n' > hs.txt
ok hs-new 0 'hs.wpj' $W new hs.wpj Gizle
ok hs-enter 0 'hs.wpj' $W enter hs.wpj H mf.csv --units m --write
ok hs-hide 0 'hide' $W fact hs.wpj 'formation 1 stalagmite' hide
ok hs-warn 0 'this line draws one there; take it out' $W map hs.wpj hs1.svg --sketch hs.txt
# the outline of a stone follows its fact; a place beyond the section stays in the panel
$W map hs.wpj hs2.svg --sketch hs.txt --views plan >/dev/null 2>&1
ok hs-stone 0 'width 4' $W fact hs.wpj 'formation 2 boulders' 'width 4 at 1,0'
$W map hs.wpj hs3.svg --sketch hs.txt --views plan >/dev/null 2>&1
ok hs-moved 1 'differ' cmp hs2.svg hs3.svg
ok hs-far 0 'at 60,0' $W fact hs.wpj 'formation 3 column' 'at 60,0'
ok hs-edge 0 'lies beyond the end of the section' $W map hs.wpj hs4.svg --sketch hs.txt
[ $fails -eq 0 ] && echo "all tests of facts passed" || { echo "$fails failed"; exit 1; }
