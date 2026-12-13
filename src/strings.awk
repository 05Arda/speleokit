# resource.h followed by Walls.rc -> { ID, "text" }, for every IDS_ string of the STRINGTABLEs.
$1 == "#define" && $2 ~ /^(IDS|PRJ)_/ { known[$2] = 1; next }
/^STRINGTABLE/ { on = 1; next }
/^END/ { on = 0; next }
!on || /^BEGIN/ || /^$/ { next }
{
    line = $0
    sub(/^[ \t]+/, "", line)
    if (line !~ /^"/) { id = line; sub(/[ \t].*/, "", id); sub(/^[A-Za-z0-9_]+[ \t]*/, "", line) }
    if (line !~ /^"/ || !(id in known)) next
    text = substr(line, 2)
    sub(/"[ \t]*$/, "", text)
    gsub(/""/, "\\\"", text)
    printf "{%s, \"%s\"},\n", id, text
}
