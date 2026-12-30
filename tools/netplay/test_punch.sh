#!/usr/bin/env bash
# The hole punch (src/netplay/punch.h) between players behind emulated home routers: real Linux NAT (iptables
# MASQUERADE and conntrack) in network namespaces, so a router takes in only answers to what went out from behind it,
# the way a home router does. Two STUN servers (stun_server.py) stand on the emulated internet; each player is
# tools/netplay/punch_cli, swapping its line through a file in place of the room's mailbox.
#
#   internet 203.0.113.0/24: STUN 203.0.113.1 and .2, router A at .10, router B at .20
#   behind each router its own LAN, both 10.0.0.0/24 (as two homes' LANs often are), the router at 10.0.0.1
#
# Cases:
#   unasked     one player sends, the other only listens: nothing gets in (the routers really block)
#   cone        both routers keep one port per socket (most home routers): the punch gets through, and 100
#               datagrams each way after it over the connected socket
#   samelan     two players behind router A (no hairpin): through their LAN addresses
#   roomcode    the Online menu's way (room_code.h): a host behind router B opens a room by room code, and two guests
#               behind router A join with the code alone, their lines swapped through a stand-in mailbox
#               (mailbox_server.py) on the internet; the host punches both from its room's one socket, and all three
#               play a match in step (netplay_emu)
#   symmetric   router A gives every destination its own port: the punch fails, and says it was A's router
#   roomcode-symmetric   a guest behind it joining by code is refused with that sentence
#
# Needs root in a Linux box with network namespaces (a container: --cap-add NET_ADMIN --cap-add SYS_ADMIN
# --security-opt apparmor=unconfined, as Docker's AppArmor profile refuses ip netns's mount), ip, iptables, python3,
# libcurl (the mailbox's HTTP) and a C++20 compiler (CXX, c++ by default). From the engine's root:
#   sudo tools/netplay/test_punch.sh
set -euo pipefail
cd "$(dirname "$0")/../.."
work=$(mktemp -d)
CXX=${CXX:-c++}

cleanup() {
    for p in $(jobs -p); do kill "$p" 2>/dev/null || true; done
    for ns in wan ra rb a1 a2 b1; do ip netns del "$ns" 2>/dev/null || true; done
    rm -rf "$work"
}
trap cleanup EXIT

$CXX -std=c++17 -O1 -Wall -Wextra -Werror -Isrc/netplay src/netplay/udp.cpp src/netplay/stun.cpp \
    src/netplay/punch.cpp tools/netplay/punch_cli.cpp -o "$work/punch_cli"
"$work/punch_cli" selftest
# The netplay core as CMake builds it (src/netplay/sources.cmake, its core list) and the emulated player, for the room code cases.
core=$(sed -n '/MP_NETPLAY_CORE_SOURCES$/,/^)/s|^ *\([a-z_0-9]*\.cpp\)$|src/netplay/\1|p' src/netplay/sources.cmake)
$CXX -std=c++20 -O1 -Wall -Wextra -Isrc/netplay $core \
    src/netplay/test/emu_player.cpp -o "$work/netplay_emu" -pthread -ldl

# /proc/sys is read-only in a container; each namespace's ip_forward lives under it.
mount -o remount,rw /proc/sys 2>/dev/null || true

ip netns add wan
ip -n wan link set lo up
ip -n wan link add br0 type bridge
ip -n wan addr add 203.0.113.1/24 dev br0
ip -n wan addr add 203.0.113.2/24 dev br0
ip -n wan link set br0 up

# router <ns> <its internet address> [symmetric]
router() {
    local ns=$1 wan_ip=$2 mode=${3:-cone}
    ip netns add "$ns"
    ip -n "$ns" link set lo up
    ip link add "$ns-w" netns "$ns" type veth peer name "$ns-wp" netns wan
    ip -n wan link set "$ns-wp" master br0 up
    ip -n "$ns" addr add "$wan_ip/24" dev "$ns-w"
    ip -n "$ns" link set "$ns-w" up
    ip -n "$ns" link add lan type bridge
    ip -n "$ns" addr add 10.0.0.1/24 dev lan
    ip -n "$ns" link set lan up
    ip netns exec "$ns" sysctl -qw net.ipv4.ip_forward=1
    local random=()
    [ "$mode" = symmetric ] && random=(--random-fully)
    ip netns exec "$ns" iptables -t nat -A POSTROUTING -o "$ns-w" -j MASQUERADE "${random[@]}"
    ip netns exec "$ns" iptables -A FORWARD -i "$ns-w" -m conntrack --ctstate ESTABLISHED,RELATED -j ACCEPT
    ip netns exec "$ns" iptables -A FORWARD -i "$ns-w" -j DROP
    ip netns exec "$ns" iptables -A INPUT -i "$ns-w" -m conntrack --ctstate ESTABLISHED,RELATED -j ACCEPT
    ip netns exec "$ns" iptables -A INPUT -i "$ns-w" -j DROP
}

# player <ns> <router ns> <LAN address>
player() {
    local ns=$1 r=$2 ip=$3
    ip netns add "$ns"
    ip -n "$ns" link set lo up
    ip link add "$ns-e" netns "$ns" type veth peer name "$ns-p" netns "$r"
    ip -n "$r" link set "$ns-p" master lan up
    ip -n "$ns" addr add "$ip/24" dev "$ns-e"
    ip -n "$ns" link set "$ns-e" up
    ip -n "$ns" route add default via 10.0.0.1
}

ip netns exec wan python3 -I tools/netplay/stun_server.py 203.0.113.1 > "$work/stun1.log" 2>&1 &
ip netns exec wan python3 -I tools/netplay/stun_server.py 203.0.113.2 > "$work/stun2.log" 2>&1 &

router ra 203.0.113.10
router rb 203.0.113.20
player a1 ra 10.0.0.2
player a2 ra 10.0.0.3
player b1 rb 10.0.0.2
for _ in $(seq 50); do grep -q stun_server "$work/stun1.log" && grep -q stun_server "$work/stun2.log" && break; sleep 0.1; done

STUN=203.0.113.1:3478,203.0.113.2:3478
failed=0

# pair <case> <ns x> <ns y> <want x's exit> <want y's exit> [args for x]
pair() {
    local name=$1 x=$2 y=$3 want_x=$4 want_y=$5
    shift 5
    local d="$work/$name"
    mkdir -p "$d"
    ip netns exec "$x" "$work/punch_cli" run --stun "$STUN" --out "$d/x.line" --in "$d/y.line" --timeout 4000 "$@" \
        > "$d/x.log" 2>&1 &
    local px=$!
    ip netns exec "$y" "$work/punch_cli" run --stun "$STUN" --out "$d/y.line" --in "$d/x.line" --timeout 4000 \
        > "$d/y.log" 2>&1 &
    local py=$!
    local ex=0 ey=0
    wait "$px" || ex=$?
    wait "$py" || ey=$?
    echo "== $name: $x exit $ex, $y exit $ey"
    sed "s/^/   $x | /" "$d/x.log"
    sed "s/^/   $y | /" "$d/y.log"
    if [ "$ex" != "$want_x" ] || [ "$ey" != "$want_y" ]; then
        echo "   FAIL: wanted exits $want_x and $want_y"
        failed=1
    fi
}

# expect <case> <file> <pattern>: a line the case must have printed
expect() {
    if grep -q -- "$3" "$work/$1/$2"; then echo "   ok: $1 $2 has \"$3\""; else
        echo "   FAIL: $1 $2 lacks \"$3\""
        failed=1
    fi
}

# Nothing gets in unasked: b1 only listens (--no-probe on x), a1 probes b1's public address.
pair unasked b1 a1 1 1 --no-probe
expect unasked x.log "gather: mpp1 [0-9a-f]* cone 203.0.113.20:"
expect unasked y.log "gather: mpp1 [0-9a-f]* cone 203.0.113.10:"
expect unasked x.log "punch: failed No reply got through"

pair cone a1 b1 0 0
expect cone x.log "punch: ok 203.0.113.20:"
expect cone y.log "punch: ok 203.0.113.10:"
expect cone x.log "data: sent 100 got 100"
expect cone y.log "data: sent 100 got 100"

pair samelan a1 a2 0 0
expect samelan x.log "punch: ok 10.0.0.3:"
expect samelan y.log "punch: ok 10.0.0.2:"

ip netns exec wan python3 -I tools/netplay/mailbox_server.py --host 203.0.113.1 --port 8080 > "$work/mailbox.log" 2>&1 &
for _ in $(seq 50); do grep -q mailbox_server "$work/mailbox.log" && break; sleep 0.1; done
export MPNET_MAILBOX=http://203.0.113.1:8080 MPNET_STUN=$STUN

# room <case> <host ns> <players>: hosts a room by code in the background, its pid in $room_pid and its code in $code
room() {
    local d="$work/$1"
    mkdir -p "$d"
    ip netns exec "$2" "$work/netplay_emu" --host-code --room-players "$3" --name Host --room-seconds 40 --frames 300 \
        > "$d/host.out" 2> "$d/host.log" &
    room_pid=$!
    for _ in $(seq 100); do grep -q '"code"' "$d/host.out" && break; sleep 0.1; done
    code=$(sed -n 's/.*"code": "\([^"]*\)".*/\1/p' "$d/host.out")
    echo "== $1: room $code"
}

# guest <case> <ns> <n>: joins the case's room by code in the background, its pid in $guest_pid
guest() {
    local d="$work/$1"
    ip netns exec "$2" "$work/netplay_emu" --join-code "$code" --name "Guest $3" --room-seconds 40 --frames 300 \
        > "$d/guest$3.out" 2> "$d/guest$3.log" &
    guest_pid=$!
}

# show <case> <name> <exit> <want exit>
show() {
    echo "== $1 $2: exit $3"
    sed "s/^/   $2 | /" "$work/$1/$2.log" "$work/$1/$2.out"
    if [ "$3" != "$4" ]; then echo "   FAIL: wanted exit $4"; failed=1; fi
}

room roomcode b1 3
host_pid=$room_pid
guest roomcode a1 1
g1=$guest_pid
guest roomcode a2 2
g2=$guest_pid
eh=0 e1=0 e2=0
wait "$host_pid" || eh=$?
wait "$g1" || e1=$?
wait "$g2" || e2=$?
show roomcode host $eh 0
show roomcode guest1 $e1 0
show roomcode guest2 $e2 0
expect roomcode host.out '"played": 300,'
expect roomcode host.out '"mismatches": 0,'
expect roomcode guest1.out '"played": 300,'
expect roomcode guest1.out '"mismatches": 0,'
expect roomcode guest2.out '"played": 300,'
expect roomcode guest2.out '"mismatches": 0,'
# No latency on the emulated internet: a ping of 100 ms or more is the room's start holding up the match's first pings.
expect roomcode guest1.out '"ping_ms": [0-9][0-9]\?,'
expect roomcode guest1.log "joining 203.0.113.20:"
expect roomcode guest2.log "joining 203.0.113.20:"

# Router A turns symmetric: a fresh port for every destination.
ip netns exec ra iptables -t nat -F POSTROUTING
ip netns exec ra iptables -t nat -A POSTROUTING -o ra-w -j MASQUERADE --random-fully
ip netns exec ra conntrack -F 2>/dev/null || true
pair symmetric a1 b1 1 1
expect symmetric x.log "gather: mpp1 [0-9a-f]* symmetric "
expect symmetric x.log "punch: failed Your router gives each connection its own port"
expect symmetric y.log "punch: failed The other player's router gives each connection its own port"

room roomcode-symmetric b1 2
host_pid=$room_pid
guest roomcode-symmetric a1 1
e1=0
wait "$guest_pid" || e1=$?
kill "$host_pid" 2>/dev/null || true
wait "$host_pid" 2>/dev/null || true
show roomcode-symmetric guest1 $e1 1
expect roomcode-symmetric guest1.out '"room": "Your router gives each connection its own port'

if [ "$failed" = 0 ]; then echo "test_punch: all cases passed"; else echo "test_punch: FAILED"; fi
exit "$failed"
