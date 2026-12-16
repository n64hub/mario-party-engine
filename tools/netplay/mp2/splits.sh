#!/bin/sh
# The first frames the host found different, and the repairs whose differing 32 KB areas include MP2 game memory
# (0x80100000-0x802E0000, or from 0x80400000; the rest is known noise), from a run's seat0/netplay-seat0.txt.
# usage: splits.sh RUN_DIR [N=3]
#
# From drwienerful's mario-party-netplay-handover (tools/mp2/splits.sh), Copyright (C) 2026 drwienerful,
# GPL-3.0-or-later. Adapted: the engine core's log has no bucket list on its "DIFFERENT" lines; the areas come from
# the host's repair lines ("repair N: K areas of 32 KB differ: 0x... 0x..."), which list up to 12.
log="$1/seat0/netplay-seat0.txt"
n="${2:-3}"
grep "DIFFERENT" "$log" | head -n "$n"
grep "areas of 32 KB differ" "$log" | awk '{for(i=1;i<=NF;i++){ if ($i ~ /^0x[0-9A-Fa-f]+$/) { v=strtonum($i); if ((v>=0x80100000 && v<0x802E0000) || v>=0x80400000) {print; next} } }}' | head -n "$n"
echo "last: $(grep DIFFERENT "$log" | tail -1 | cut -c1-160)"
