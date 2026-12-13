#!/bin/sh
# Smoke test: builds a small project with wallsc, then exports, imports and edits it. Run by "make test".
W=$(realpath "${1:-build/wallsc}")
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
[ $fails -eq 0 ] && echo "all tests passed" || { echo "$fails failed"; exit 1; }
