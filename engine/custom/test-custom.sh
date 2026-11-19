#!/usr/bin/env bash
# Checks the fork additions on made-up subtitles: a cold open and a preview
# that need their own offset get one, and a plain shift is left alone.
# Usage: test-custom.sh <path to lapse>
set -euo pipefail

LAPSE=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
cd "$WORK"

# make_pair <name> <seed> <gap from s> <gap to s> <cut s> <shift before ms> <shift after ms>
# The reference talks from 5s to 24min with no dialogue in the gap. The
# candidate drops some lines, jitters the rest and moves lines before and
# after the cut by their own shift.
make_pair() {
    awk -v name="$1" -v seed="$2" -v gap_from="$(($3 * 1000))" -v gap_to="$(($4 * 1000))" \
        -v cut="$(($5 * 1000))" -v before="$6" -v after="$7" '
    function ts(ms) {
        if (ms < 0) ms = 0
        return sprintf("%02d:%02d:%02d,%03d", int(ms / 3600000), int(ms / 60000) % 60, int(ms / 1000) % 60, ms % 1000)
    }
    BEGIN {
        srand(seed)
        t = 5000
        n = 0
        m = 0
        while (t < 1440000) {
            if (t >= gap_from && t < gap_to) { t = gap_to; continue }
            d = 900 + int(rand() * 2600)
            n++
            printf "%d\n%s --> %s\nline %d\n\n", n, ts(t), ts(t + d), n > (name ".ref.srt")
            if (rand() < 0.85) {
                shift = (t < cut) ? before : after
                j = int(rand() * 121) - 60
                m++
                printf "%d\n%s --> %s\nline %d\n\n", m, ts(t + shift + j), ts(t + d + shift + j), m > (name ".cand.srt")
            }
            t += d + 200 + int(rand() * 4300)
        }
    }'
}

offsets_of() {
    sed -n 's/.*"offsets":\[\([^]]*\)\].*/\1/p' | tr ',' ' '
}

expect_offsets() {
    local name="$1"
    shift
    local got
    got=$("$LAPSE" "$name.ref.srt" "$name.cand.srt" --json --dry-run 2> /dev/null | offsets_of)
    read -r -a have <<< "$got"
    if [ "${#have[@]}" -ne "$#" ]; then
        echo "FAIL $name: offsets [$got], expected $*"
        exit 1
    fi
    local i=0
    for want in "$@"; do
        local diff=$((have[i] - want))
        if [ "${diff#-}" -gt 300 ]; then
            echo "FAIL $name: offsets [$got], expected $*"
            exit 1
        fi
        i=$((i + 1))
    done
    echo "ok   $name: offsets [$got]"
}

make_pair cold_open 3 60 150 60 0 -90000
make_pair preview 7 1320 1410 1320 0 -60000
make_pair plain 11 90 180 0 1500 1500

expect_offsets cold_open 0 90000
expect_offsets preview 0 60000
expect_offsets plain -1500

# Without the additions lapse should still miss the cold open. If this fails,
# upstream may have fixed it and the edge fix can go.
(export LAPSE_CUSTOM=0; expect_offsets cold_open 90000)
echo "custom looks good"
