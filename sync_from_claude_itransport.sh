#!/bin/sh
# Copies the Claude-iTransport modules these examples build on into
# lib/Claude-iTransport/, in the same folder layout, and records the commit
# in lib/Claude-iTransport/SOURCE.txt.
#
#   sh sync_from_claude_itransport.sh /path/to/Claude-iTransport
#
# Run it from this repository's root. Files are copied unchanged: fix bugs in
# Claude-iTransport, then sync again. Tests, examples and build output are
# left out, except the L432 bring-up's test services (services.cpp/.h), which
# the L475 bring-up serves its echo port with.
set -eu

SRC=${1:?usage: sh sync_from_claude_itransport.sh /path/to/Claude-iTransport}
HERE=$(cd "$(dirname "$0")" && pwd)
DST="$HERE/lib/Claude-iTransport"
MODULES="iTransport iNetTransport isensor iDisplay iAuth iRadio iWeather"
L432="iNetTransport/examples/stm32l432kc_atwin1500c_bringup"

test -d "$SRC/iTransport/itransport" || { echo "no $SRC/iTransport/itransport: is $SRC a Claude-iTransport checkout?" >&2; exit 1; }
for m in $MODULES; do test -d "$SRC/$m" || { echo "no $SRC/$m: Claude-iTransport is too old" >&2; exit 1; }; done

rm -rf "$DST"
mkdir -p "$DST"
# Only files git tracks (never a git-ignored secrets header), as they are in
# the working tree.
(cd "$SRC" && git ls-files -z -- $MODULES | tr '\0' '\n' \
    | grep -Ev '(^|/)(test|tests|examples|lib)/' | tr '\n' '\0' \
    | xargs -0 tar cf -) | (cd "$DST" && tar xf -)
mkdir -p "$DST/$L432/Core/Src" "$DST/$L432/Core/Inc"
cp "$SRC/$L432/Core/Src/services.cpp" "$DST/$L432/Core/Src/"
cp "$SRC/$L432/Core/Inc/services.h" "$DST/$L432/Core/Inc/"
cp "$SRC/LICENSE" "$DST/LICENSE"

COMMIT=$(git -C "$SRC" rev-parse --short HEAD)
BRANCH=$(git -C "$SRC" rev-parse --abbrev-ref HEAD)
DATE=$(git -C "$SRC" log -1 --format=%cs)
DIRTY=$(git -C "$SRC" status --porcelain -- $MODULES "$L432" | head -1)
cat > "$DST/SOURCE.txt" <<EOT
Copied by sync_from_claude_itransport.sh from cgriffis46/Claude-iTransport
commit $COMMIT ($BRANCH, $DATE)${DIRTY:+ with uncommitted changes}
modules: $MODULES (tests, examples and build output left out)
also: $L432/Core/Src/services.cpp, Core/Inc/services.h
Change these files there, not here, then sync again.
EOT
echo "synced Claude-iTransport $COMMIT into $DST ($(du -sh "$DST" | cut -f1))"
