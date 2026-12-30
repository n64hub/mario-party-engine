#!/bin/bash
# pc_seat.py's Linux side, in a container with Wine, vkd3d-proton, Xorg on NVIDIA's driver, xdotool and ImageMagick:
# the X server it draws into, then the seat. two_pc.py starts it. What it leaves belongs to the mounted folder's owner.
export DISPLAY=:7 HOME=/root
mkdir -p /tmp/.X11-unix
/usr/lib/xorg/Xorg :7 -config frame-dump.conf -logfile /tmp/xorg.log -noreset -nolisten tcp -novtswitch -sharevts &
X=$!
command -v python3 >/dev/null || { apt-get update -qq && apt-get install -y -qq python3; } >/dev/null 2>&1
for _ in $(seq 60); do xwininfo -root >/dev/null 2>&1 && break; sleep 0.5; done
python3 -I "$(dirname "$0")/pc_seat.py" "$@" &
P=$!
trap 'touch "$OUT/stop.txt"' TERM
for a in "$@"; do [ "$last" = --out ] && OUT=$a; last=$a; done
wait $P
R=$?
kill $X
chown -R --reference=/work/tools "$OUT"
exit $R
