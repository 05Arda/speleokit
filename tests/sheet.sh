#!/bin/sh
# Tests of the map in the framed format, on a small invented cave. Run by "make test".
W=$(realpath "${1:-build/speleokit}")
R=$(realpath "$(dirname "$0")/..")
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
# The framed format: every part has its place, whatever the cave
ok new 0 'm.wpj' $W new m.wpj Deneme
printf 'From,To,Uzak,Klino,Pusula,L,R,U,D,Not\n-,0,,,,1,1.5,2,1,\n0,1,8,-15,75,2,2,2.4,1.2,\n1,2,9,-24,92,3.5,4,inf,1.4,\n2,3,11,-6,70,3,2,4,1.5,\n3,4,7,5,110,1,2,2,1,\n' > page.csv
ok enter 0 'm.wpj' $W enter m.wpj A page.csv --units m --write
printf 'Ad = Deneme Mağarası\nİli = Antalya\nİlçesi = İbradı\nÖlçüm yapanlar = A. B.\nGiriş = 0   # entrance\nArşiv no = 00001\n' > antet.txt
printf 'view plan\nfloor soil\narea lake 1:-1,-1 1:1,-1 1:1,1\nsymbol column 2:0,0\nclimate 1:0,2 14.5 92\n' > ground.txt
ok framed 0 'cross_sections: ' $W map m.wpj m.svg --format framed --antet antet.txt --sketch ground.txt --cuts 1,3
ok framed-title 0 'DENEME MAĞARASI  (İbradı - ANTALYA)' cat m.svg
ok framed-archive 0 'ARŞİV NO : 00001' cat m.svg
ok framed-legend 0 'Sıcaklık (°C) / nispi nem (%)' cat m.svg
ok framed-unrolled 0 'format: framed' $W map m.wpj m2.svg --format framed --antet antet.txt --section unrolled --scale 1:500
ok framed-section-title 0 'AÇILMIŞ BOYUNA KESİT' cat m2.svg
place() { grep -A2 'id="title-block"' $1 | tail -2; grep -A1 'id="legend"' $1 | tail -1; grep -A1 'id="north"' $1 | tail -1; }
place m.svg > p1; place m2.svg > p2
ok framed-fixed-places 0 'same 4' sh -c 'cmp p1 p2 && echo same $(wc -l < p1)'
ok framed-pdf 0 'size_mm: 297x210' $W map m.wpj m.pdf --format framed --page A4 --legend full
ok framed-blank 0 'Left blank in the title block: il, ilce' $W map m.wpj m3.svg --format framed
printf 'Rengi = mavi\n' > badantet.txt
ok framed-antet-key 2 'line 1: unknown key' $W map m.wpj m4.svg --format framed --antet badantet.txt
ok framed-cut-station 4 'no station 99' $W map m.wpj m4.svg --format framed --cuts 99
ok framed-only 2 'needs --format framed or plain' $W map m.wpj m4.svg --survey-line
printf 'view plan\narea lava 0,0 1,0 1,1\n' > badarea.txt
ok area-kind 2 'needs one of: soil' $W map m.wpj m4.svg --sketch badarea.txt
ok ground 0 'file: ' $W map m.wpj m5.svg --sketch ground.txt
# The plain sheet of a plain
echo '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 10 10"><circle id="round" cx="5" cy="5" r="4"/></svg>' > logo.svg
printf 'Logo = logo.svg\nFiligran = DENEME\n' > plain.txt
printf 'view section\nrope 0:0,1 1:0,1 2:0,0\nsling 0:0,1 0:1,2\nsymbol bolt 0:0,1\n' > rope.txt
ok plain 0 'format: plain' $W map m.wpj k.svg --format plain --antet plain.txt,antet.txt --sketch rope.txt
ok plain-title 0 'DENEME MAĞARASI (PLAN VE KESİT)' cat k.svg
ok plain-logo 0 'id="logo-round"' cat k.svg
ok plain-watermark 0 'id="watermark"' cat k.svg
ok plain-legend 0 'Doğal bağlantı, perlon' cat k.svg
ok plain-one-view 0 'format: plain' $W map m.wpj k1.svg --format plain --antet antet.txt --views section --page A4-portrait
ok plain-one-view-title 0 'DENEME MAĞARASI (KESİT)' cat k1.svg
ok plain-pdf 0 'size_mm: 210x297' $W map m.wpj k.pdf --format plain --antet plain.txt --page A4-portrait
printf 'Logo = none.svg\n' > nologo.txt
ok plain-no-logo 3 'cannot read none.svg' $W map m.wpj k2.svg --format plain --antet nologo.txt
# Walls of the sketch pinned to what was measured, and running water
printf 'view plan\nstation 0 100,300\nstation 1 200,280\nstation 3 420,150\nstation 1:left 190,240\nstation 1:right 215,330\nwall 100,250 190,240 300,200\nstream 200,280 100,300\n' > pins.txt
ok pins 0 'plan_sketch_misfit_m' $W map m.wpj p.svg --format plain --antet antet.txt --sketch pins.txt --views plan
ok pins-legend 0 'Su akışı' cat p.svg
sed 's/1:left/1:up/' pins.txt > badpin.txt
ok pins-view 2 'a plan has STATION:left and STATION:right' $W map m.wpj p1.svg --sketch badpin.txt
sed 's/1:left/9:left/' pins.txt > badpin.txt
ok pins-station 2 'no station 9' $W map m.wpj p1.svg --sketch badpin.txt
# a wall drawn at the pinned pixel lands on the measured point, like one given in metres from the station
printf 'view plan\nstation 0 100,300\nstation 1 200,280\nstation 3 420,150\nstation 2:left 300,150\nwall 300,150 2:0,0\n' > pin1.txt
$W map m.wpj q1.svg --sketch pin1.txt --scale 1:100 >/dev/null 2>&1
ok pins-exact 0 'on the point' python3 - q1.svg <<'PY'
import re, sys, math
s = open(sys.argv[1], encoding='utf-8').read()
g = re.search(r'id="plan-sketch".*?</g>', s, re.S).group(0)
d = [float(x) for x in re.findall(r'-?[\d.]+', re.search(r' d="([^"]*)"', g).group(1))]
length = math.hypot(d[-2] - d[0], d[-1] - d[1])
print('on the point' if abs(length - 35) < 0.1 else length)   # 3.5 m to the left at 1:100
PY
# Formations from the notes
ok note-new 0 'f.wpj' $W new f.wpj Notlar
printf 'From,To,Uzak,Klino,Pusula,L,R,U,D,Not\n-,0,,,,2,2,2,1,\n0,1,8,-5,75,3,3,3,1.2,Dikit ve guano\n1,2,9,-4,92,3,3,3,1.4,Dev taş\n2,3,9,2,80,3,3,3,1,sarkıt yok\n3,4,8,0,70,3,3,3,1,Beyaz baba\n4,5,7,0,72,3,3,3,1,kaya çıkıntısı\n' > f.csv
ok note-enter 0 'f.wpj' $W enter f.wpj N f.csv --units m --write --encoding cp1254
ok notes 0 'formations_from_notes: 1=stalagmite, 1=guano, 2=boulders' $W map f.wpj f.svg --format plain
ok notes-legend 0 'Yarasa gübresi (guano)' cat f.svg
ok notes-unread 0 '4 "Beyaz baba"' $W map f.wpj f1.svg --format plain
printf 'beyaz baba = stalagmite\ntas = nothing  # not here\n' > words.txt
ok note-words 0 'formations_from_notes: 1=stalagmite, 1=guano, 4=stalagmite' $W map f.wpj f2.svg --format plain --note-words words.txt
printf 'baba = lava\n' > badwords.txt
ok note-words-bad 2 'badwords.txt line 1: expected' $W map f.wpj f3.svg --format plain --note-words badwords.txt
printf 'view plan\nsymbol stalagmite 1:0.5,0\nboulder 2:-1,-1 2:1,-1 2:1,1 2:-1,1\n' > seen.txt
ok notes-once 0 'same 1' sh -c "$W map f.wpj f4.svg --format plain --views plan --sketch seen.txt >/dev/null; echo same \$(grep -c 'Dikit</text>' f4.svg)"
ok notes-off 0 'none' sh -c "$W map f.wpj f5.svg --format plain --formations none >/dev/null; grep -q Dikit f5.svg || echo none"
ok notes-model 0 'formations_from_notes_and_sketch: 2' $W model f.wpj f.glb --formations notes
ok notes-model-mesh 0 '1' grep -ac 'Formations (from notes and sketch)' f.glb
ok notes-model-sketch 0 'formations_from_notes_and_sketch: 2' $W model f.wpj f1.glb --formations notes --sketch seen.txt
ok notes-model-natural 0 'formations_from_notes_and_sketch: 2' $W model f.wpj f2.glb --natural
ok notes-model-few 2 'needs --natural' $W model f.wpj f3.glb --formations few
# stations nearly on one line must not stretch a sketch: two metres stay about two metres
printf 'view plan\nstation 0 0,0\nstation 1 82,-24\nstation 2 170,-20\nstation 3 262,-36\nwall 170,80 190,80\n' > line.txt
$W map f.wpj l.svg --sketch line.txt --scale 1:100 >/dev/null 2>&1
ok bend-line 0 'fine' python3 - l.svg <<'PY'
import re, sys, math
s = open(sys.argv[1], encoding='utf-8').read()
g = re.search(r'id="plan-sketch".*?</g>', s, re.S).group(0)
d = [float(x) for x in re.findall(r'-?[\d.]+', re.search(r' d="([^"]*)"', g).group(1))]
length = math.hypot(d[-2] - d[0], d[-1] - d[1])
print('fine' if 14 < length < 28 else length)
PY
# On a small upright page the cross sections that nobody asked for give way, not the scale
$W map m.wpj up0.svg --format plain --page A4-portrait --cuts none 2>&1 | grep '^scale' > up0.txt
$W map m.wpj up1.svg --format plain --page A4-portrait 2>&1 | grep '^scale' > up1.txt
ok upright 0 'scale' sh -c 'a=$(sed "s/.*://" up0.txt); b=$(sed "s/.*://" up1.txt); [ $((2 * b)) -le $((3 * a)) ] && cat up1.txt'
# The title block keys have English names too
printf 'name = Deep Cave\nprovince = Antalya\nnorth = magnetic\nentrance = 0\nwatermark = DRAFT\n' > en.txt
ok english-keys 0 'DEEP CAVE' sh -c "$W map m.wpj en.svg --format plain --antet en.txt >/dev/null 2>&1; cat en.svg"
# A template file changes one of the two layouts
printf 'base = plain   # a comment\nink = #102030\nhide = watermark, north\nnote = Deneme satiri\nrename Açıklamalar = Lejant\nrename Uzunluk = Toplam boy\nfiligran = TASLAK\nwall-width = 2\ncolumn = left\n' > my.sheet
$W map m.wpj t0.svg --format plain >/dev/null 2>&1
ok template 0 'template: ' $W map m.wpj t.svg --format my.sheet
ok template-words 0 'Toplam boy:' cat t.svg
ok template-legend 0 'Lejant:' cat t.svg
ok template-note 0 'Deneme satiri' cat t.svg
ok template-ink 0 '0' sh -c 'grep -c "#1a1a1a" t.svg; grep -q "#102030" t.svg'
ok template-hidden 0 'none' sh -c 'grep -qE "watermark|>mK<" t.svg || echo none'
ok template-side 0 'left' sh -c 'a=$(grep -o "<text x=\"[0-9.]*\"[^>]*>Lejant" t.svg | cut -d\" -f2); b=$(grep -o "<text x=\"[0-9.]*\"[^>]*>Açıklamalar" t0.svg | cut -d\" -f2); [ ${a%.*} -lt ${b%.*} ] && echo left'
ok template-fact 0 'map format' $W fact m.wpj 'map format' my.sheet
ok template-remembered 0 'Lejant' sh -c "$W map m.wpj t2.svg >/dev/null 2>&1; cat t2.svg"
ok template-overruled 0 'format: framed' $W map m.wpj t3.svg --format framed
$W fact m.wpj 'map format' --remove >/dev/null 2>&1
printf 'base = framed\nhide = north, legend\ntext-size = 1.2\n' > f.sheet
ok template-framed 0 'format: framed' $W map m.wpj t4.svg --format f.sheet
ok template-framed-hidden 0 'none' sh -c 'grep -q "AÇIKLAMALAR" t4.svg || echo none'
printf 'base = plain\ncolour = red\n' > bad.sheet
ok template-unknown 2 'bad.sheet line 2: colour is not known' $W map m.wpj t5.svg --format bad.sheet
printf 'ink = #000000\n' > nobase.sheet
ok template-nobase 2 'base = framed' $W map m.wpj t6.svg --format nobase.sheet
sed 's/^# \([a-z-]* = [^#]*\)/\1/; s/^# \(rename [^#]*\)/\1/; /^logo/d' "$R/templates/example.sheet" > all.sheet
ok template-example 0 'template: ' $W map m.wpj t7.svg --format all.sheet
[ $fails -eq 0 ] && echo "all framed tests passed" || { echo "$fails failed"; exit 1; }
