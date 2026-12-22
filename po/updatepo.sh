#!/bin/bash

set -o pipefail
echo "Update gettext translation files."

if [ "$#" -gt 1 ] || { [ "$#" -eq 1 ] && [ "$1" != "--pot-only" ]; }; then
    echo "Usage: ./updatepo.sh [--pot-only]" >&2
    exit 1
fi

if [ ! -e "updatepo.sh" ]
then
    echo "Error: Run from po/, the location of hardinfo2.pot and XX.po files."
    exit 1
fi

# Count singular and plural messages, excluding the header.
message_count() {
    local count
    count=$(grep -c '^msgid ' "$1") || return 1
    echo "$((count-1))"
}

MSGTOTALOLD=$(message_count hardinfo2.pot) || MSGTOTALOLD=0
echo "hardinfo2.pot has $MSGTOTALOLD strings"

tmpdir=$(mktemp -d "$PWD/.updatepo.XXXXXXXX") || exit 1
trap 'rm -rf "$tmpdir"' EXIT
pot="$tmpdir/hardinfo2.pot"

# x86_flag_meaning() looks up these descriptions with the x86-flag context.
PYTHONIOENCODING=utf-8 python3 - > "$tmpdir/cpuflags.c" <<'PY' || exit 1
import json

with open("../data/cpuflags.json", encoding="utf-8") as flags:
    meanings = json.load(flags)["x86"]
    if not meanings or not all(isinstance(v, str) and v for v in meanings.values()):
        raise ValueError("Expected non-empty x86 CPU flag descriptions")
    # The bundled JSON has one flag per line, starting on line 3.
    print('#line 3 "data/cpuflags.json"')
    for meaning in meanings.values():
        print('C_("x86-flag", %s);' % json.dumps(meaning, ensure_ascii=False))
PY

# Extract from the project root so references are relative to the source tree.
(
    cd .. || exit 1
    for d in hardinfo2/ shell/ modules/ includes/ deps/sysobj_early/; do
        find "$d" -type f -name "*.[hc]" -print | LC_ALL=C sort || exit 1
    done > "$tmpdir/sources" || exit 1
    xgettext -d hardinfo2 -o "$pot" -k_ -kN_ -kC_:1c,2 -kNC_:1c,2 -c!/ --from-code=UTF-8 \
        -f "$tmpdir/sources" "$tmpdir/cpuflags.c"
) || exit 1
MSGTOTAL=$(message_count "$pot") || exit 1
mv "$pot" hardinfo2.pot || exit 1
if [ "$1" = "--pot-only" ]; then
    exit 0
fi

GITVER=$(git describe --always --dirty)
GITHASH=$(git rev-parse HEAD)
CMSG=$(grep -c '^#,.*c-format' hardinfo2.pot)

TDIFF=$((MSGTOTAL - MSGTOTALOLD))
CHANGE="$TDIFF"
if [ $TDIFF -gt 0 ]; then CHANGE="+$TDIFF"; fi
if [ $TDIFF -eq 0 ]; then CHANGE="no change"; fi
echo "hardinfo2.pot now has $MSGTOTAL strings ($CHANGE), with $CMSG c-format strings"
echo "(as of $GITVER $GITHASH)"

for f in *.po
do
#   remove "--no-location" below to add translation locations in files
    msgmerge --no-location -q -N "$f" hardinfo2.pot > "$tmpdir/merged.po" || exit 1

    # set/reset the X-Poedit-Basepath header
    grep -v '"X-Poedit-Basepath:[^"]*"' "$tmpdir/merged.po" | sed 's|\("Language:[^"]*"\)|\1\n"X-Poedit-Basepath: ../\\n"|' >"$tmpdir/$f" || exit 1
    mv "$tmpdir/$f" "$f" || exit 1

    # stats
    UNMSG=$(msgattrib --untranslated --force-po "$f" | message_count -) || exit 1
    FUZMSG=$(msgattrib --only-fuzzy --force-po "$f" | message_count -) || exit 1
    DONE=" "; if [ "$UNMSG" -eq 0 ] && [ "$FUZMSG" -eq 0 ]; then DONE="x"; fi
    echo "- [$DONE] $f : ($UNMSG / $MSGTOTAL remain untranslated, needs work/fuzzy: $FUZMSG)"
done
