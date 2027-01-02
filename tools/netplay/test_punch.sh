#!/usr/bin/env bash
# The hole punch (src/netplay/punch.h) between players behind emulated home routers: real Linux NAT (iptables
# MASQUERADE and conntrack) in network namespaces, so a router takes in only answers to what went out from behind it,
# the way a home router does. Two STUN servers (stun_server.py) stand on the emulated internet; each player is
# tools/netplay/punch_cli, swapping its line through a file in place of the room's mailbox.
#
#   internet 203.0.113.0/24: STUN 203.0.113.1 and .2, router A at .10, router B at .20
#   behind each router its own LAN, both 10.0.0.0/24 (as two homes' LANs often are), the router at 10.0.0.1
#   an internet provider's shared address (CGNAT) at .30, routers C and D behind it at 100.64.0.10 and .11, a home each
#   IPv6, for the cases that name it: 2001:db8:<home>::/64 in each home, no NAT, a router that lets in only answers
#
# Cases:
#   vpn         a PC with a VPN's 100.64 network card takes no probe from there as a provider's neighbour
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
#   Two homes behind the provider's address, a room by code between them, each time a match in step:
#   cgnat             no hairpin (the provider doesn't turn round what is sent to its own address), both routers say
#                     their 100.64 address (UPnP, upnp_router.py): through it
#   cgnat-one-named   only the host's router says its own, and it lets anyone in to a port in use: the guest's probe
#                     comes from a 100.64 address no line names
#   cgnat-hairpin     neither says it, and the provider turns packets round: through the shared address
#   cgnat-none        neither says it, no hairpin: refused, with the ways tried
#   With IPv6, router A symmetric still:
#   ipv6-unasked      one player sends, the other only listens: nothing gets in over IPv6 either
#   ipv6              the punch gets through over IPv6
#   ipv6-room         a room by code: a host behind B, guests behind A (to the host over IPv6) and C (over IPv4), and
#                     the two guests' own link over IPv6
#
# Needs root in a Linux box with network namespaces (a container: --cap-add NET_ADMIN --cap-add SYS_ADMIN
# --security-opt apparmor=unconfined, as Docker's AppArmor profile refuses ip netns's mount), ip, iptables, python3,
# ip6tables, sysctl, libcurl (the mailbox's HTTP) and a C++20 compiler (CXX, c++ by default). From the engine's root:
#   sudo tools/netplay/test_punch.sh
set -euo pipefail
cd "$(dirname "$0")/../.."
work=$(mktemp -d)
CXX=${CXX:-c++}

cleanup() {
    for p in $(jobs -p); do kill "$p" 2>/dev/null || true; done
    for ns in wan ra rb a1 a2 b1 cg rc rd c1 d1; do ip netns del "$ns" 2>/dev/null || true; done
    rm -rf "$work"
}
trap cleanup EXIT

$CXX -std=c++17 -O1 -Wall -Wextra -Werror -Isrc/netplay src/netplay/udp.cpp src/netplay/seal.cpp src/netplay/stun.cpp \
    src/netplay/punch.cpp tools/netplay/punch_cli.cpp -o "$work/punch_cli" -pthread
"$work/punch_cli" selftest
# The netplay core as CMake builds it (src/netplay/sources.cmake, its core list) and the emulated player, for the room code cases.
core=$(sed -n '/MP_NETPLAY_CORE_SOURCES$/,/^)/s|^ *\([a-z_0-9]*\.cpp\)$|src/netplay/\1|p' src/netplay/sources.cmake)
printf '%s\n' $core src/netplay/test/emu_player.cpp | xargs -P 4 -I{} sh -c \
    '"$0" -std=c++20 -O1 -Wall -Wextra -Isrc/netplay -c "$2" -o "$1/$(basename "$2" .cpp).o"' "$CXX" "$work" {}
$CXX "$work"/*.o -o "$work/netplay_emu" -pthread -ldl

# /proc/sys is read-only in a container; each namespace's ip_forward lives under it.
mount -o remount,rw /proc/sys 2>/dev/null || true

ip netns add wan
ip -n wan link set lo up
ip -n wan link add br0 type bridge
# An address of its own: a bridge otherwise takes its lowest port's, which changes as lines are added below, and the
# routers would go on sending the STUN servers' packets to the one they remember.
ip -n wan link set br0 address 02:00:00:00:00:01
ip -n wan addr add 203.0.113.1/24 dev br0
ip -n wan addr add 203.0.113.2/24 dev br0
ip -n wan link set br0 up

# router <ns> <its internet address> [symmetric|cone] [<the ns it is plugged into> <the bridge there> <its own LAN address>]
router() {
    local ns=$1 wan_ip=$2 mode=${3:-cone} up=${4:-wan} bridge=${5:-br0} lan_ip=${6:-10.0.0.1}
    ip netns add "$ns"
    ip -n "$ns" link set lo up
    ip link add "$ns-w" netns "$ns" type veth peer name "$ns-wp" netns "$up"
    ip -n "$up" link set "$ns-wp" master "$bridge" up
    ip -n "$ns" addr add "$wan_ip/24" dev "$ns-w"
    ip -n "$ns" link set "$ns-w" up
    ip -n "$ns" link add lan type bridge
    ip -n "$ns" addr add "$lan_ip/24" dev lan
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

# A PC on a VPN that numbers its PCs from 100.64: a probe from there is no neighbour's behind the same provider.
ip -n a1 link add vpn type dummy
ip -n a1 addr add 100.64.1.1/10 dev vpn
ip -n a1 link set vpn up
mkdir -p "$work/vpn"
ip netns exec a1 "$work/punch_cli" selftest > "$work/vpn/selftest.log" 2>&1 || failed=1
ip -n a1 link del vpn
expect vpn selftest.log "100.64 is a VPN's here, refused"
expect vpn selftest.log "selftest: ok"

# Nothing gets in unasked: b1 only listens (--no-probe on x), a1 probes b1's public address.
pair unasked b1 a1 1 1 --no-probe
expect unasked x.log "gather: mpp3 [0-9a-f]* cone - 203.0.113.20:"
expect unasked y.log "gather: mpp3 [0-9a-f]* cone - 203.0.113.10:"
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
expect symmetric x.log "gather: mpp3 [0-9a-f]* symmetric - "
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

# Two homes behind one provider's shared address. The provider's router has no hairpin at first: what is sent to its own
# internet address from behind it stops there.
router cg 203.0.113.30 cone wan br0 100.64.0.1
ip netns exec cg iptables -A INPUT -i lan -d 203.0.113.30 -j DROP
router rc 100.64.0.10 cone cg lan
router rd 100.64.0.11 cone cg lan
ip -n rc route add default via 100.64.0.1
ip -n rd route add default via 100.64.0.1
player c1 rc 10.0.0.2
player d1 rd 10.0.0.2
# A port range each, so the provider's router can tell in the hairpin case whose port is whose.
ip netns exec c1 sysctl -qw net.ipv4.ip_local_port_range="20000 29999"
ip netns exec d1 sysctl -qw net.ipv4.ip_local_port_range="30000 39999"
ip netns exec rc python3 -I tools/netplay/upnp_router.py 10.0.0.1 100.64.0.10 > "$work/upnp_c.log" 2>&1 &
ip netns exec rd python3 -I tools/netplay/upnp_router.py 10.0.0.1 100.64.0.11 > "$work/upnp_d.log" 2>&1 &
for _ in $(seq 50); do grep -q upnp_router "$work/upnp_c.log" && grep -q upnp_router "$work/upnp_d.log" && break; sleep 0.1; done
export MPNET_UPNP_SSDP=10.0.0.1:1900

# two <case> <host's UPnP> <guest's UPnP> <guest's exit> <what the guest's log or output says>: a room by code of c1's, d1 its
# guest, UPnP on (1) or off (0) for each
two() {
    local eh=0 eg=0
    MPNET_UPNP=$2 room "$1" c1 2
    MPNET_UPNP=$3 guest "$1" d1 1
    wait "$guest_pid" || eg=$?
    if [ "$4" = 0 ]; then wait "$room_pid" || eh=$?; else
        kill "$room_pid" 2>/dev/null || true
        wait "$room_pid" 2>/dev/null || true
    fi
    show "$1" host $eh 0
    show "$1" guest1 $eg "$4"
    cat "$work/$1/guest1.log" "$work/$1/guest1.out" > "$work/$1/guest1.all"
    expect "$1" guest1.all "$5"
    if [ "$4" = 0 ]; then
        for f in host.out guest1.out; do
            expect "$1" $f '"played": 300,'
            expect "$1" $f '"mismatches": 0,'
        done
    fi
}

two cgnat 1 1 0 "joining 100.64.0.10:"
two cgnat-none 0 0 1 "Tried: the internet (IPv4) and the home network; neither PC has IPv6."
# Router C lets anyone in to its player's ports, as many a router does once a port is in use.
ip netns exec rc iptables -t nat -A PREROUTING -i rc-w -p udp --dport 20000:29999 -j DNAT --to-destination 10.0.0.2
ip netns exec rc iptables -I FORWARD -i rc-w -p udp -d 10.0.0.2 --dport 20000:29999 -j ACCEPT
two cgnat-one-named 1 0 0 "joining 100.64.0.10:"
ip netns exec rc iptables -t nat -F PREROUTING
ip netns exec rc iptables -D FORWARD 1
# The provider's router turns round what is sent to its internet address from behind it, from that address.
ip netns exec cg iptables -t nat -A PREROUTING -i lan -d 203.0.113.30 -p udp --dport 20000:29999 -j DNAT --to-destination 100.64.0.10
ip netns exec cg iptables -t nat -A PREROUTING -i lan -d 203.0.113.30 -p udp --dport 30000:39999 -j DNAT --to-destination 100.64.0.11
ip netns exec cg iptables -t nat -A POSTROUTING -o lan -s 100.64.0.0/24 -m conntrack --ctstate DNAT -j SNAT --to-source 203.0.113.30
two cgnat-hairpin 0 0 0 "joining 203.0.113.30:"
export MPNET_UPNP=0

# six <router ns> <player ns> <n>: IPv6 for a home, 2001:db8:<n>::/64, over a line of its own to the internet
six() {
    local r=$1 p=$2 n=$3
    for ns in "$r" "$p"; do ip netns exec "$ns" sysctl -qw net.ipv6.conf.all.disable_ipv6=0 net.ipv6.conf.default.disable_ipv6=0; done
    ip netns exec "$r" sysctl -qw net.ipv6.conf.all.forwarding=1
    ip link add "$r-6" netns "$r" type veth peer name "$r-6p" netns wan
    ip -n wan link set "$r-6p" master br0 up
    ip -n "$r" link set "$r-6" up
    ip -n "$r" -6 addr add "2001:db8::$n/64" dev "$r-6" nodad
    ip -n "$r" -6 addr add "2001:db8:$n::1/64" dev lan nodad
    ip -n "$r" -6 route add default via 2001:db8::1
    ip -n wan -6 route add "2001:db8:$n::/64" via "2001:db8::$n"
    ip -n "$p" -6 addr add "2001:db8:$n::2/64" dev "$p-e" nodad
    ip -n "$p" -6 route add default via "2001:db8:$n::1"
    ip netns exec "$r" ip6tables -A FORWARD -i "$r-6" -m conntrack --ctstate ESTABLISHED,RELATED -j ACCEPT
    ip netns exec "$r" ip6tables -A FORWARD -i "$r-6" -j DROP
}
ip netns exec wan sysctl -qw net.ipv6.conf.all.disable_ipv6=0 net.ipv6.conf.default.disable_ipv6=0 net.ipv6.conf.all.forwarding=1
ip -n wan -6 addr add 2001:db8::1/64 dev br0 nodad
six ra a1 a
six rb b1 b
six rc c1 c

pair ipv6-unasked b1 a1 1 1 --no-probe
expect ipv6-unasked x.log "gather: mpp3 [0-9a-f]* cone - 203.0.113.20:.* \[2001:db8:b::2\]:"
expect ipv6-unasked y.log "punch: failed .*Tried: the internet (IPv4), the home network and IPv6."

pair ipv6 a1 b1 0 0
expect ipv6 x.log "punch: ok \[2001:db8:b::2\]:"
expect ipv6 y.log "punch: ok \[2001:db8:a::2\]:"
expect ipv6 x.log "data: sent 100 got 100"
expect ipv6 y.log "data: sent 100 got 100"

room ipv6-room b1 3
host_pid=$room_pid
guest ipv6-room a1 1
g1=$guest_pid
# Guest 1 takes seat 1 first.
for _ in $(seq 100); do grep -q "seat 1: Guest 1" "$work/ipv6-room/host.log" && break; sleep 0.1; done
guest ipv6-room c1 2
g2=$guest_pid
eh=0 e1=0 e2=0
wait "$host_pid" || eh=$?
wait "$g1" || e1=$?
wait "$g2" || e2=$?
show ipv6-room host $eh 0
show ipv6-room guest1 $e1 0
show ipv6-room guest2 $e2 0
expect ipv6-room guest1.log "joining \[2001:db8:b::2\]:"
for f in host.out guest1.out guest2.out; do
    expect ipv6-room $f '"played": 300,'
    expect ipv6-room $f '"mismatches": 0,'
done
expect ipv6-room guest1.log "linked straight, at \\[2001:db8:c::2\\]:"
expect ipv6-room guest2.log "linked straight, at \\[2001:db8:a::2\\]:"
# The other guest's bit, by seat.
expect ipv6-room guest1.out '"linked": 4,'
expect ipv6-room guest2.out '"linked": 2,'

if [ "$failed" = 0 ]; then echo "test_punch: all cases passed"; else echo "test_punch: FAILED"; fi
exit "$failed"
