#!/usr/bin/env bash
# Whether two builds of a game, such as a release's Windows and Linux archives, play each other online: each program holds
# the code of what it was built from (src/netplay/game_code.cmake), and a room takes only players whose codes are the same
# (docs/netplay.md, The game check at connect). A game's tools/release.sh publish asks this first.
#
#   tools/netplay/same_game_code.sh <archive or program> <archive or program>
#
# An archive is a .zip or .tar.gz with one program that holds a code. Ends with 1 when the codes differ or one has none;
# game_code_files.txt in the build folder of each (mario-party-engine/src/netplay) then says which file differs.
set -euo pipefail
[ $# = 2 ] || { sed -n '2,/^set /s/^# \{0,1\}//p' "$0"; exit 1; }
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
code_of() { # <archive or program> <folder to unpack it in>
    local from=$1
    case "$1" in
    *.zip | *.tar.gz)
        mkdir "$2"
        from=$2
        local archive
        archive=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
        (cd "$2" && cmake -E tar xf "$archive")
        ;;
    esac
    { grep -raohE 'MP_GAME_CODE:[0-9a-f]{64}' "$from" || true; } | sort -u
}
a=$(code_of "$1" "$work/a") b=$(code_of "$2" "$work/b")
for one in "$1=$a" "$2=$b"; do
    [ "$(grep -c . <<< "${one#*=}")" = 1 ] || { echo "${one%%=*} has no game code, or more than one" >&2; exit 1; }
done
if [ "$a" != "$b" ]; then
    echo "these two refuse each other online, as they are not built from the same:" >&2
    printf '  %s  %s\n' "${a#*:}" "$1" "${b#*:}" "$2" >&2
    exit 1
fi
echo "the same game code: ${a#*:}"
