# Online play

## Joining without port forwarding

Two players behind home routers reach each other with a hole punch (`src/netplay/punch.h`, `stun.h`, `udp.h`), written
from scratch for this engine from the standard technique: RFC 5389 (STUN) for each side's public address, RFC 8445's
connectivity checks for the punch itself. No other project's punch code was read or copied.

1. **Gather.** Each player opens one UDP socket and asks STUN servers which public address and port it leaves its
   router from. Two servers' answers tell whether the router keeps one port for every destination (most home routers:
   the punch works) or gives each destination its own (a symmetric NAT: it cannot). Three more ways in go with it:
   - the socket's LAN address, for two players in the same home;
   - the router's own internet address, when UPnP tells it and it is one an internet provider shares out
     (100.64.0.0/10, CGNAT), with the socket's port: two homes behind one provider's NAT reach each other there even
     when that NAT does not turn round what is sent to its own public address (no hairpin). The port is a guess, as
     most routers keep it;
   - the PC's IPv6 address, where it has one. The IPv6 half is a second system socket behind the same `UdpSocket`,
     bound to that one address, since a PC has several and changes the temporary one about daily. No router changes an
     IPv6 address, so no server is asked for it.
2. **Swap.** The two exchange one line each, `mpp3 <nonce> <nat> <key> <address:port>...` (an IPv6 address in
   brackets, at most 8 in all), through the room's mailbox (room codes, below). The nonce is random per attempt; a probe
   carrying both sides' nonces is the only thing the punch takes as the peer's. The key is the one the room's packets are
   sealed under (Sealed packets, below), in the host's line; a guest's has `-` there. Older games' lines have no key:
   `mpp2`, and `mpp1`, which has IPv4 addresses alone.
3. **Punch.** Both send 22-byte probes (starting `MPHP`) to every address of the other's every 50 ms, IPv4 and IPv6 at
   once. A probe out through a router (or, over IPv6, its firewall) opens it for answers from that address, so once
   both have sent, probes get through both ways. Each probe is an ASK, answered to where it came from; an ANSWER from
   the address that was asked proves that way in both directions. The side with the higher nonce takes the first way
   proven (TAKE), and the other says so (TAKEN), so both end on the same one. The socket goes to the netplay core with
   that address. It is not `connect()`ed: in a match of 3-4 the other guests' straight links (How a match runs) come in
   on it too. The core passes each datagram to `punch_answer_late()` first, which answers a probe from the peer while
   the peer is still punching and tells the core to drop it.
4. **When it fails** (a symmetric NAT, no STUN answer, or nothing through in 10 s), `PunchResult::why` is a sentence for
   the lobby, saying why, that joining falls back to address and port (the host's port forwarded, or opened by
   UPnP), and which ways were tried: "Tried: the internet (IPv4) and the home network; the other player's PC has no
   IPv6." Online play's screen shows it in a room hosted by address.

### Room codes and the mailbox

A room hosted with a room code (`src/netplay/room_code.h`) is joined with the code alone, like `K7PM-4XQ2-HT9C`: 12
characters from an alphabet without 0, O, 1 and I, holding 56 random bits (the room's secret) and a 4-bit check, so
most typos are refused at once. Everything comes from the secret: the room's mailbox, the key its notes are sealed with,
and the room's key (`LobbyOptions::key`, the match's too). The format and the mailbox follow drwienerful's handover
(`roomcode.h`, `mailbox.c`; GPL-3.0-or-later), written anew for the engine.

The mailbox (`src/netplay/mailbox.h`) is a topic on a public [ntfy](https://ntfy.sh) server. Its name is
`mpnet-` and 24 hex digits of SHA-256(secret, `mpnet-topic`), so it says nothing about the room or the code. A note is
one POST of a base64url text: a fresh 12-byte nonce, the note sealed with AES-256-GCM under SHA-256(secret,
`mpnet-aes`), and its 16-byte tag. A note that does not open under the key (anyone else's, or damaged) is dropped.
Reading is one stream (`GET <server>/<topic>/json?since=all`) on a thread of its own. The HTTP is the system's
(WinHTTP on Windows, libcurl elsewhere, loaded only when a room code is used) and the AES-GCM is the engine's own
(NIST SP 800-38D, checked against its test vectors), so no library is added.

- **Hosting.** The host opens the room's UDP socket, gathers on it (step 1), makes the secret and posts `h <its line>`,
  then opens the room on that socket and shows the code. While the room is open it reads the mailbox: for each guest's
  `g <line>` it probes that guest from the room's socket (`PunchHost`) and answers the guest's probes, so a room of
  four is one socket on the host, one on each guest and one punch per guest. A match that starts closes the mailbox.
- **Joining.** The guest reads the code, opens a socket, gathers, posts `g <its line>`, waits up to 15 s for the host's
  line and punches to it (`punch()`, step 3); the punched socket joins the room and plays the match.
- **When it fails**, the page says why: a typo in the code; the mailbox can't be reached; no room has that code (no
  host's line came); or the punch's sentence (step 4). Each points to the host's address.
- **Another version.** Both need the same one. A guest whose host's line is `mpp1` or `mpp2` is told at once that the
  host's game is older and must be updated, and one whose host's line is newer than `mpp3` that theirs must be. An
  `mpp2` guest says the same of an `mpp3` line. An `mpp1` guest can't read one and would wait for nothing, so when its
  line comes the host posts an `mpp1` line too (its IPv4 addresses, and no key), punches the old way, and the room
  refuses it in the clear: "Your game is older than the host's: update it."

### Sealed packets

In a room with a room code, every packet of the room and of its match is encrypted and signed (`src/netplay/seal.h`;
`UdpSocket::seal`, `udp.h`). The host makes a random 256-bit key for the room and sends it in its line, inside the sealed
note, so only holders of the code get it. From then on the socket seals all it sends and drops all that isn't sealed
under the key, before the room or the match sees it. The key goes with the socket into the match (`Config::seal`), into a
new copy of the program and into the file a player's return uses (below).

A sealed packet is `MPSL`, the sender's random 6-byte number, a 6-byte count, the packet under AES-256-GCM (the number
and the count are its nonce) and the 16-byte tag: 32 bytes more than the packet. Each packet is taken once: the receiver
remembers the last 1024 counts of each sender, and drops anything older. Sealing and opening one takes about 15 µs for
a match's usual packet and 75 µs for the largest, so it adds no lag.

Two kinds of packet go in clear: the punch's probes (two nonces and no more), and, at the host of a room, an older
game's request to join with the host's answer that it must update. A room joined by address has no secret way to hand out
a key, so it is not encrypted, and the screen says so. A page's data channels are encrypted by the browser (DTLS).

`MPNET_MAILBOX` names another ntfy server (`http://` too, for a test's stand-in), or `off` for no room codes.
`MPNET_STUN` replaces the STUN servers (`host:port,host:port`). `MPNET_IPV6=0` leaves IPv6 out, and an address of this
PC's there is used in place of the one it reaches the internet from (a test's `::1`).

### Outside services it talks to

| Service | What for | What it sees |
| --- | --- | --- |
| `stun.l.google.com:19302`, `stun1.l.google.com:19302` (Google) | the public address (gather, step 1), over IPv4 only | the player's public IPv4 address and port; a 20-byte request with no other data |
| `stun.cloudflare.com:3478` (Cloudflare) | the same, when a Google server does not answer | the same |
| `ntfy.sh` | the room's mailbox (the swap, step 2), only for a room with a room code | each player's public IP address (IPv4 or IPv6), as any website does; a topic named by a hash of the room's secret (`mpnet-` and 24 hex digits); one POST per player of a sealed note (AES-256-GCM, base64url, 100 to 500 characters; the host's a second one when an older game joins), which holds the player's punch line (public, LAN and IPv6 addresses and ports, the router's address inside its internet provider's network, NAT kind, a random nonce, and in the host's the key the room's packets are sealed under) and which only someone with the code can open; the User-Agent `mario-party-engine-netplay`; and the header `X-Firebase: no`, so ntfy does not pass it on to Firebase. ntfy keeps a note 12 hours at most |
| the home router's UPnP service (on the LAN only) | opening the host's port (UPnP, Online play's screen), only when hosting by address:port; and asking the router its internet address, when hosting or joining by room code | an SSDP search sent to 239.255.255.250:1900, which every UPnP device on the home network hears; then HTTP to the router: its internet address asked, and by address:port one UDP forward of the room's port to this PC's LAN address added, renewed every 20 minutes and removed at the end. Nothing goes past the router |

Only the first two STUN servers that answer are asked. Nothing else leaves the PC before the players are connected, and
a room joined by address uses no mailbox. UPnP never leaves the home network. The players of a room get each other's
addresses, IPv6 too: a code's holders from the lines, and the guests of a room of 3-4 from the host. An IPv6 address names
one PC where an IPv4 one names a home; most systems use a temporary one that changes about daily.

A page (In a browser, below) asks the same STUN servers, through the browser's ICE (and every one listed, as browsers
do); its notes to the mailbox hold an SDP instead of a punch line (the same addresses, with the DTLS fingerprint), up
to 3000 bytes sealed; and it reads the mailbox once a second while the room is being made. It uses no UPnP.

### In a browser (WebRTC)

A page (the browser builds, N64Recomp-browser, built with Emscripten) can't send UDP, so there the room's socket is
WebRTC data channels (`src/netplay/webrtc.h`): one `RTCPeerConnection` per peer, each with one channel, negotiated
(id 0 on both sides), unordered and never resent, so the lockstep sees what it sees over UDP. `UdpSocket` keeps its
calls; a peer is a stand-in address (the peer's number, port 1) that only that socket can send to. The browser does
the gathering and the punch itself (ICE, through the same STUN servers as the desktop), so on a page:

- **Room codes only.** The mailbox carries the offer and the answer (SDP: ICE candidates, the DTLS fingerprint) where
  the desktop carries the punch lines. The guest posts `o <nonce> <offer>`; the host posts `h` when the room opens,
  then `a <nonce> <answer>` for each guest it answers; the guest waits 15 s for the answer and 10 s more for the
  channel to open. Online play's screen has no port or address there, and there is no Online
  at all without a mailbox. A note may be 3000 bytes (an SDP with its candidates is 500-1500), sealed as on the desktop.
- **The mailbox is read every second** (`GET <server>/<topic>/json?since=all&poll=1`, XMLHttpRequest from the room's
  thread): a page can't read a stream as it comes. A note is read once (by its id).
- **ntfy.sh refuses pages.** Its front end answers every publish that carries an `Origin` header (every request a
  page makes does) with 403 `blocked`; reading works. So a page has no mailbox, and no Online, until `MPNET_MAILBOX`
  names one that accepts pages: ntfy's own software, self-hosted, does (CORS), as does
  `tools/netplay/mailbox_server.py`. The browser builds have no default, by choice, until one is picked.
- **In a room of 3-4 the guests' pads go through the host.** A guest has no address another guest could reach, so the
  room never asks them to test a link (`LINK`) and says their pads go through the host, as for two guests who can't
  hear each other on the desktop.
- **Settings come from the page's address**: each `MPNET_` parameter of the URL is set in the environment before the
  game starts, so `?MPNET_ONLINE=1` shows Online, and `MPNET_MAILBOX` and `MPNET_STUN` work as above (`MPNET_STUN=off`:
  no STUN server, for pages on one machine).
- **The game check adds a page's build id** to the game's code (The game check at connect, below): the game links with
  `-Wl,--build-id`, which stamps the wasm with a hash of its code and data, and the check reads that
  (`page_build_id`, `webrtc.h`). So desktop and browser builds never share a room, and a page plays pages of the same
  build.

### What the network can and can't do

Every packet path was reviewed before online play shipped (A1's core, A3's room and menu, A5's punch, room codes and
mailbox). In short: with a room code the packets are encrypted, and someone who sees them can't read them or send their
own. In a room joined by address they are not, so anyone who can see them can do both; anyone who can't see them can't
take a seat, move one, end a match or change a frame.

- **What is sealed** (Sealed packets, above). In a room with a room code: the core's packets (`MPNP`) and the room's
  (`MPLB`), so the pads, names, pings, the game check's lines and the save. Someone on the way (the same Wi-Fi, a router,
  the internet company) sees who sends to whom, how much and when, and can drop or delay packets, but not read, change,
  forge or repeat them. A packet kept from before a match moved to a new copy of the program can be sent once to that
  copy, which remembers no counts yet; the match drops it, as it is of an earlier start.
- **What the seal doesn't do.** All of a room share one key, so it keeps strangers out and not the room's own players
  from each other: for that there are the seats' secrets, below. And it hides no address: the players of a room send
  straight to each other, so each can see the others' IP addresses. Online Play's first page says so.
- **What goes in clear.** Everything, in a room joined by address, which has no secret to seal with. Someone on the way
  can read all of it, the room's 64-bit key too, and send packets as any player: end the match, or play someone's pads.
  The rest of this list is what holds there, and among the players of a room with a code.
- **The keys.** An address room's key is `room_key(game_id)`, which anyone can work out: it keeps other programs' and
  other games' packets out, nothing more. A room code's key comes from the code's secret, so nobody can guess it, and
  it goes only in sealed packets.
- **A seat is its address and its secret.** HELLO (only ever to the host) and PONG (only ever to a guest) carry the
  room's key. In its PONG, sent to that address alone, the host gives each seat a random 64-bit secret; every other
  packet's key is the room's key XOR the seat's secret, either way. So a packet with only the room's key (from any
  guest, or anyone with the address) can't pass as another seat, move a seat (or the host) to another address, or
  answer for them. After the start no HELLO gets a seat, but for one that carries that seat's own secret: its player's
  game closed, and a new copy comes back (next). A match started from a room gives each seat only to the
  address the room had for it (`Config::seat_addr`); a match started by `MPNET_JOIN` (tests, the harness) gives a
  seat to the first HELLO with the key. `netplay_loopback takeover` sends both copies every kind of packet as the
  other seat, with and without the key, the whole match; the match plays on unharmed.
- **A seat is given back only to who had it** (A player's return, below). The new copy's HELLO carries the room's key
  XOR the seat's secret, which only the host and that seat's copy were ever sent; with the room's key alone it is
  dropped, and in a match that starts again even the first HELLO and PONG must have the secret. So a stranger, or
  another player of the room, can't take the seat of a player who dropped, or make the match start again. In a room joined by
  address, someone on the way, who can read the secret, can: they could play that seat's pads before too. The returning copy passes the
  same game check as at the first start. The secret is kept outside the program in one place, the match's file beside
  the game's settings (`src/netplay/return_match.h`): for this user alone (its permissions on Linux and macOS, the
  user's own folder on Windows), good for that one match, and removed as the match ends. Whoever can read it can read
  the player's saves and settings as well. A match goes back to the same turn at most 3 times, so nobody can hold a
  room in a loop. `netplay_loopback backeve` sends every kind of packet as the missing guest
  and as the host, with the room's key and with none, while the match waits and starts again: the seat stays its player's.
- **Two guests' own link** (`PEER`, matches of 3-4). The host makes a random 64-bit secret for every two guests and
  sends it, with each other guest's address, in each one's START, so only those two have it; a PEER's key is the
  room's XOR it. A guest takes a PEER only from a guest seat of this match other than its own, with that pair's key
  and this match's generation, and only the sender's own reports, each checked as the host's are before any is used.
  The address a PEER came from becomes where that guest's reports go. An announced address must be a public or home
  one (never 0, a port of 0, multicast or broadcast; loopback only when the host is on loopback). Until the other
  guest answers, a guest sends it at most 10 probes a second of at most 92 bytes, so a host that announces a false
  address can have each guest send under 1 KB a second there for the match. `netplay_loopback links` forges PEERs as
  every seat with the room's key, none and the wrong generation at every guest the whole match; every link opens
  and the copies agree.
- **The guests' links in the room** (`LINK`, rooms of 3-4). The host's ROOM gives each guest the other guests'
  addresses (as the host has them, from their own packets) and a random 64-bit secret for each two, made anew when
  either takes its seat. A guest of a room code may be reachable in several ways, and not every guest has them all (one
  has no IPv6, two share a provider), so the host names up to 3 addresses for each: the one it is on, then the others
  its punch proved. A guest sends each of them one 26-byte LINK every 100 ms (at most 6, under 2 KB a second in all, to
  addresses checked as the match's are), takes one only from an address the host gave for that seat, with that pair's
  secret, addressed to its own seat and exactly 26 bytes long, and tells the host in its HI which ones it heard in the
  last second. The host drops every LINK. The match starts each pair's link on the address that was heard.
  `netplay_lobby links` forges LINKs as every seat, with the room's key and guessed secrets, at the guests the whole
  test; the room's answer doesn't change.
- **The room's seats.** The host answers a new guest's HI with a COOKIE (smaller than the HI) to the address it came
  from, and gives a seat only to an HI that says the cookie back, so a made-up address gets no seat and no ROOM every
  100 ms (no amplifying). The host's ROOM and BYE carry the guest's own random id, and a guest drops one without it,
  so nobody off the way can close or rewrite a guest's room.
- **Bounds.** Every count a packet gives is checked before it is used: 2 to 4 seats; frames in a ring of 256, a delay
  of at most 60; 1400 bytes a datagram; 1 MB a blob (the save with the party beside it, the turn save); 64 KB a party; 4096 datagrams waiting for the game's
  thread; a game set of 64 KB, at most 64 items of 64 characters; a name of 24; 900 bytes of difference lines; a
  repair's pieces only inside the game's RDRAM; a mailbox note of 1 KB; 8 addresses in a line, 3 for a guest in a ROOM
  and 16 ways in a punch; 16 punches at a time and 256 for a room's life. Nothing a packet says grows memory past
  these.
- **Nothing runs as code.** No packet carries code or a file to load (the handover's `modfix.c` is not here). The
  host's save becomes `online.bin`, sized to the game's save; its options reach `apply_options` only for the keys the
  game lists, each once (the game checks their values); its turn save reaches the game's `restart` hook, which must
  check its size before using it (`engine_native.h`), and the party it goes on with reaches the game's patch only at
  exactly the size the patch asks for (`mp_netplay_go_on`).
- **The host is trusted with the game, not the PC.** The host decides every frame, sends the save, the options and
  the turn save, and a repair writes its RDRAM into the others'. So a host can play anyone's pads and change the
  game's state on every copy, as a host of a board game can. It can't reach past the game's emulated memory and
  save. A guest hears the host, and in a match of 3-4 the other guests' own reports over their pair's link; the host
  passes the others' pads on too.
- **The mailbox** (room codes). ntfy.sh sees each player's public IP, when they post and read, the topic, the sealed
  notes' sizes and the User-Agent `mario-party-engine-netplay`: so which IPs met in one room, but not the notes'
  addresses, names or anything of the game. The code's 56 random bits can't be guessed through the mailbox, but the
  topic is a SHA-256 of the secret, so whoever has it (ntfy; on the way it goes inside HTTPS) can find the code offline
  in about 2^55 SHA-256s: weeks on one graphics card, hours on many. By then the room is long closed. But the host's
  note holds the key the packets were sealed under, so someone who kept both the note and the match's packets could then
  read that match: its pads, names and save.
- **Punching.** Every holder of the code reads every line. A guest takes the host's probes only from the host's own
  addresses (its line's, whatever the port), so another holder can't answer as the host. One kind of address is taken
  that no line names: 100.64.0.0/10, because between two homes behind one provider's NAT a probe comes from the other
  router's address inside it, which its line has only when UPnP told it. It is taken only with both nonces, only when
  the two lines share a public IPv4 address, and only when it came in the way this PC reaches the internet. That lets
  nobody new in: whoever can send from 100.64.x there is behind the same NAT, leaves it by the same public address, and
  so passes as the host already. With two public addresses it is refused, and so is a VPN that numbers its PCs from
  100.64, whose people can be anywhere. What that leaves out: two homes a provider puts behind different public
  addresses, where neither router says its own (their other ways still work). `punch_cli selftest` has each case. An
  IPv6 address is taken only as the line names it. The host probes the addresses in each guest's line, at most 8, never
  0.x, multicast or broadcast, each line once and 16 at a time: someone with the code can have the host send a few
  22-byte probes a second to 8 addresses of their choosing for 10 s. That stays: it is how punching works, and it is
  too little to harm anyone.
- **UPnP.** Any device on the home network can answer the search, so one can pose as the router. Only answers from
  home (private) addresses are taken; the description, its URLBase and the controlURL are followed only to the
  address that answered; nothing that would add a line or a header to a request is used; at most 64 services are
  read. A device posing as the router can still put a false internet address on the room's line, or refuse the
  forward. A crashed game's forward lasts its hour (or, on a router that keeps only forwards with no time limit,
  until the next host on that port replaces it).
- **Randomness.** Seats' secrets, ids, cookies, nonces and room codes come from `std::random_device`, the system's
  random source with MSVC and with GCC and Clang on Linux.

### Testing it

`tools/netplay/test_punch.sh` runs players behind emulated home routers: real Linux NAT (iptables MASQUERADE and
conntrack) in network namespaces, with two STUN servers (`tools/netplay/stun_server.py`) on an emulated internet and
`tools/netplay/punch_cli` as each player, a file standing in for the mailbox. It checks that a router takes nothing in
unasked, that the punch gets through two port-keeping routers and carries 100 datagrams each way after, that two players
behind one router find each other by LAN address, and that a symmetric router fails with the lobby's sentence naming
it. Its room code cases run `netplay_emu` as a host behind one router and two guests behind the other, joining by code
through a stand-in mailbox (`tools/netplay/mailbox_server.py`) on the emulated internet and playing a match in step, and
a guest behind the symmetric router refused with that sentence. Then two homes behind one provider's NAT meet by code,
each time a match in step: with no hairpin, through the 100.64 addresses their routers tell
(`tools/netplay/upnp_router.py`), with only the host's named, and with a hairpin and neither named; and with neither and
no hairpin they are refused with the ways tried. Last, IPv6 behind routers whose firewalls let in only answers, with
IPv4 closed by the symmetric router: nothing unasked gets in, the punch gets through, and a room of three plays with
one guest and the two guests' own link over IPv6. It needs root where network namespaces work (a
container with `--cap-add NET_ADMIN --cap-add SYS_ADMIN --security-opt apparmor=unconfined`) and libcurl:

```sh
sudo tools/netplay/test_punch.sh      # from the engine's root
```

`punch_cli selftest` (the ctest `netplay_punch`) checks the STUN parsing against RFC 5769's sample response, the
candidate line and its versions, malformed input, which addresses a probe is taken from, and two sides on one machine
ending on the same way, over IPv4 and `::1`; `netplay_room_code` (a ctest) checks the AES-GCM against NIST's vectors,
the codes and their typos, reading ntfy's lines, and the seal: packets changed, repeated, late, under another key or in
clear, on their own and through sockets (`netplay_lobby sealed` and `netplay_relaunch` check that the room's key goes on
into the match and the new copy). `netplay_upnp` (a ctest) runs UPnP against a stand-in router on
127.0.0.1 (the SSDP answer, the description file, the SOAP calls with a real router's error codes): the forward added
as it should be and removed when it goes, a port another PC has, a router that keeps only permanent forwards, a router
behind another one, a forward of ours left by a crash, no router, a router without forwarding, chunked answers.

`tools/netplay/test_room_code.py` runs room codes between processes on one machine, as engine CI does: a host and two
guests by code over the stand-in mailbox and two STUN servers (`stun_server.py`), playing a match with no mismatch
on sealed sockets; that the server got only sealed notes on a topic that isn't the code; the typo and no-room refusals; a host's line of an
older and a newer version refused with which of the two must update, and an older guest answered with a line it can
read (`netplay_emu --note`); and a host and a
guest by code that each hand the match to a new copy of `netplay_emu` (`--relaunch`, Starting the game again into a
match, below), which play it on the room's ports with no mismatch. `--real` plays
a host and a guest over ntfy.sh and the public STUN servers:

```sh
python -I tools/netplay/test_room_code.py --emu build/netplay [--real]
```

`tools/netplay/test_web_link.py` runs the browser link (In a browser, above), as engine CI's `netplay-web` job does:
`netplay_web_link.html` (`src/netplay/test/web_link.cpp`, the core built with Emscripten) in headless Chrome or Edge,
where a host and one guest, then a host and two guests (their pads through the host), meet by room code through the
stand-in mailbox on another port (CORS) and play a match over real data channels with no mismatch; and a code nobody
hosts is refused saying so. The emsdk is the browser runtime's (6.0.12):

```sh
emcmake cmake -S src/netplay -B build/netplay-web -DCMAKE_BUILD_TYPE=Release
cmake --build build/netplay-web
python -I tools/netplay/test_web_link.py --build build/netplay-web [--browser PATH] [--real]
```

## The core: lockstep, the desync checker, repair and restart

`src/netplay/` (`netplay.h`, `session.cpp`, `digest.*`, `game_set.*`, `sha256.*`, `udp.*`, and `pads.*` for the
harness's emulated pads) is the engine's netplay core. A game whose build lists the engine's sources one by one lists
`src/netplay/pads.cpp` with the others. It is drwienerful's netplay for Mario Party 3 (`native/mp3_netplay`, GPL-3.0), written again as engine C++ for
Windows and Linux and for every game the engine runs. The design, the facts bits, the noise list, repair, the dead-stack
zeroing and the test tools are his; the credit lines in each file say which part came from where.

### How a match runs

- **Every two players linked; the host decides.** Seat 0 hosts (up to 4 players) and decides the match: the start,
  the delays, repair and restart. At game frame `t` a copy reports its local pads and facts for frame `t + D`, `D` its
  own input delay, to every other copy straight: a guest to the host, and in a match of 3-4 to each other guest as a
  `PEER` over the pair's own link. The host gives every guest the others' addresses (the ones their HELLOs came from,
  or their room's) and a secret for each pair in the START, and each two guests send to each other from then on;
  where routers keep each destination's port the same (the punch's own case), that opens the way both ways. The host
  also passes each guest's reports on to the other guests the moment they come (its receiving thread sends them on as
  a `RELAY`), and a guest takes whichever copy comes first: a pair whose link never opens (a symmetric NAT, a firewall)
  plays on through the host. A guest whose link to another hasn't opened 1.5 s into the match says so in the log and
  in its INPUT, and the host raises both seats' delays at once to the way through it (both ways to the host and a
  frame for its turn, from the pings); the harness's `linked` says which links opened. Every copy
  (the host too) makes frame `f` itself once every seat's report for `f` is in: each game port takes the pads of the seat
  and controller `MPNET_PORTS` maps to it (a port no one has reads as "no controller"), and the facts are OR'd. The
  frames before the first reports are the same on every copy: every fact set, no pads. A report carries its facts'
  age, `D` when it was taken, and the frame's is its oldest report's: a game that asks whether a sound started after the
  facts were taken counts back by that (`mp_netplay::facts_age`), the same on every copy. Counting back by its own `D`,
  copies whose delays differed answered differently and parted (MP3's song and sound-effect facts).
- **Never a timer between a pad and the wire.** A report goes out the moment the game's flush makes it. Every packet
  carries every report the other side has not confirmed yet (as many as fit in 1400 bytes, a report's zero words left
  out), so a lost packet costs nothing the next one does not carry; resends go every 10 ms while something is
  unconfirmed. Packets are taken in, and their arrival timed, on a thread of their own; a copy waiting for a report
  waits for the next packet, in 1 ms steps at most.
- **The input delay** is each seat's own, the least that does not stall. At connect the host works each one out from
  the pings and the game's frame rate (`Game::frame_rate`): a report must reach every other copy by the time that copy
  asks for its frame, so the host's delay covers the slowest guest's one-way time, and a guest's its own way to the
  host and its straight way to the farthest other guest, with 2 ms to spare. The guests' own links aren't timed before
  the start, so two guests are taken to be as far apart as the farther of them is from the host; a pair farther apart,
  or one that goes through the host, is caught up by the first window's timing. Every seat starts at the highest of these, so the first frames are the same
  everywhere. Then, every 30 frames, every copy sends the host how early each seat's reports came (the least, over the
  30 frames); the host moves each seat's delay to what those windows needed. A window needed the delay it had, less
  what its reports had to spare or more what the latest was late (beyond what the copy is ahead of the others, the
  pace's business). The delay goes up to what the last 20 windows needed but for a few hitches (below), half the delay again at
  most at a time (so a player who drops for a few seconds comes back to a delay that fits the network, not the drop),
  and comes down to what the last 40 needed, after 8 windows at least, or 2 with four frames or
  more to spare. Only windows after the last change took hold count. The worst one is left out because a single packet
  the network held up is a hitch that is over before the delay could change, while a longer delay is felt in every
  press after it; a second one within the 20 is the network's way, and the delay stays up for it. But the more delay a
  window asks for beyond the usual (the median of them), the more windows must ask: two for 30 ms more, three for 60,
  four for 90, and so on. A player's PC that stops for 300 ms every seven seconds had brought every press of theirs to
  9 frames (30 a second), and the stops were still felt; now it is 3. Before, it went up
  for each late packet and down again after 8 quiet windows: between two PCs on two home lines (8 ms, a packet now and
  then 50-120 ms late) that was 97 changes in 10 minutes. A seat
  moves up by repeating its last report for the frames in between, and down by leaving out a report the same as the
  one before it, so no button is lost. `MPNET_DELAY` (the room's input delay) is every player's least delay: 0, Auto,
  the least that does not stall.
- **The pace.** Each packet carries how far through its frames the sender is; a copy that runs ahead of the others
  (a guest ahead of the host, or the host ahead of every guest) slows down until it is level, a tenth of a
  frame a frame at most (`Session::pace_us`, microseconds to add to its next frame's wait). The harness's players
  take it, and a game's frames by its VI clock: the engine's `mp_netplay_flush` moves the runtime's VI clock later by it
  (`ultramodern::delay_vis`, N64ModernRuntime-web; a game whose N64Recomp-browser is older keeps its clock). A sleep
  in the flush would not do: the VIs stay on their times and the game only waits less for the next. Two Mario Party 3
  copies on Linux, one with its clock 1% fast (`MPNET_FAST_US=330` at 30 frames a second), 3 minutes each, the PC
  otherwise idle: without the pace (`MPNET_NO_PACE=1`) the fast copy waited for the other inside every frame, 17 ms of
  its 33 on average (p95 32 ms), and a pad took up to 101 ms to the last copy's screen (p95 97); with it, both copies
  waited 1.5 ms (at most 2.6), a pad at most 66 ms (p95 49). Neither missed a frame: a copy that waits inside its frame
  keeps its rate, but the wait is frame time the game no longer has, and a heavier frame on the fast copy would hitch.
- **Packets** are UDP, at most 1400 bytes, each with a header: `u32 'MPNP'`, `u8` version (8), `u8` type, `u8` seat,
  `u8` 0, `u64` the match's key (`MPNET_KEY`), `u32` the match's generation (one more after each restart, and 16 more
  each time the match starts again for a player who is back). A packet
  with another key or generation is dropped. The host takes a seat's address from its latest valid packet, and a guest
  the host's, so a router or relay that moves a port mid-match does not end it. Between two guests the lower seat stays
  on its address while the other is heard there, and the other follows it, so two that hear each other in two ways
  settle on one. Large things (the game check, the
  start, a restart) go as blobs in 1024-byte chunks, eight in flight.
- **Giving up.** With nothing from a player for 90 s (180 s in the first 60 frames) the match ends, or when the host's
  player stops waiting (A player's return, below); so does it at once with a `BYE`, when a player leaves. The game
  plays on alone. Connecting fails after 60 s with no answer (the host's room: 180 s). `MPNET_GIVE_UP` changes all of
  them.

### A player's return

A player whose game closes in the middle of a match (a crash, a power cut, the wrong window closed) can come back to it,
the host's too. What the players see:

- **The others.** The match holds, and after 2 s a box says who is missing and how long it still waits: "Waiting for
  Player 2. The match waits 88 more seconds for them to come back." The host's has Stop Waiting, which asks once and
  then ends the match for everyone. Nobody back in 90 s (`Config::wait_ms`): it ends, saying who didn't come back.
- **The player who dropped** opens the game again and is asked "Return to your match?", with how long the others still
  wait. Return to Your Match is all it takes: no room, no code. After Don't Return
  the others wait on until their time is up, or their host stops.
- **Everyone** then starts their game again in place, in the seat and with the controllers they had, and the party goes on
  from the start of its latest turn. Before its first turn (the menus, the setup) the match starts again from its beginning.
- **Leaving on purpose** (Quit, closing the window) is no drop: the others hear it at once and the match ends as before.

**How it works.** Nothing of the match is sent to the new copy to catch up with. The whole room starts the match over
instead, on the host's save from the latest turn, by the same connect, game check and first frame as the first time:

1. While a match is on, each copy keeps a small file beside its settings, `online_match_<port>.match`
   (`src/netplay/return_match.h`): the match as `restart_into_match` hands it to a new copy, with this seat's secret, and
   on the host also the save it would go on with. Its time is renewed every 3 s, so it says when the game was last there.
   The match's end removes it, and so does leaving. The next copy of the program finds a file that is less than 90 s old
   and whose port no running copy has, and offers the return. A web page keeps none: it has no port to come back on.
2. The returning copy takes the same port and sends its HELLO with the seat's secret, and a number it made for itself as it
   started. The host sees the known seat with a new number, and starts the match again: every copy's session ends with
   `Result::Again`, the host calling the others with an `AGAIN` until they are there.
3. `Session::again()` gives each copy the `Config` for its next session: the same seats, secrets, addresses and
   settings, the generation 16 higher, so that nothing of the old match is taken for the new. The game starts over in place
   (Starting the game again into a match, below), and its first flush connects the new session on the same socket.
4. The host's own return is the same from the other side: its new copy hosts the match again from its file, and calls the
   guests, who are waiting.

**The party beside the save.** What a game writes to its save at a turn's start isn't enough: a party its players don't
save is in no save file, and one they do save would have to be picked in the menus. So the game's patch hands the
engine the party itself, at each turn's start, with `mp_netplay_turn_saved(party, size)`: the structs the game would
save, packed as the patch likes, 64 KB at most. The host keeps it with its save of that moment (`netplay::join_party`:
after everything else in the save, its size and `MPXP`), and every copy of the match gets the two. At the next boot the patch
asks `mp_netplay_go_on(party, size)`, and when that says 1 it takes the party up and goes straight to its board.
A size of 0 says the party is over (back in the menus), and from then the match would start again from its beginning.
No player's own save gets the party: it lives in the match's save and its file, and goes with them.

**The same turn again and again.** A crash the turn itself brings would come back after the return. So a match starts
again at most 3 times with no new turn saved in between (`MAX_RETURNS`); then it ends, and says why. The patch doesn't
call `mp_netplay_turn_saved` for the turn it has just gone on with, or the count would start over each time.

A difference no repair could mend uses it too: a game without the `turn_save` and `restart` hooks (none has them now)
starts the match again from the latest turn's party, within the same 3 (Repair, then restart).

What the players did since the turn began is played anew.

### The game check at connect

Each copy describes itself as a list of items (`game_set.h`): the program (its version and its game code), the ROM's
SHA-256, every enabled mod in load order (its id, version and the SHA-256 of its file), and the play options. A guest whose program, ROM or mods differ from the host's is refused, and both sides are told what
differs, one line each ("Player 2 has a different ROM from the host's", "Player 2 lacks the mod ...").

A program that changes its ROM as it runs (one with other games' files added to it) calls
`mp_netplay::keep_rom_code()` just before it does, so that the check is of the ROM as it was: a copy that has played has
the changed one, and a player who comes back to the match in a program just opened has not.

The game code is one SHA-256 over what the program was built from: the sources a play depends on (the game's, with its
recompiled code and its patches; the engine's, the runtime's, the menus' and the renderer's) and the built
`patches.bin`. Every build makes it (`src/netplay/game_code.cmake`), so the Windows and the Linux build of one version
have the same one and play together, and a build with a changed source has another and is refused. Two things follow:

- `patches.bin` must come out the same byte for byte on every system, so a game's patches are built with the same clang
  in all its builds.
- What a CMakeLists.txt alone changes, a compile definition say, isn't in the code.

`tools/netplay/same_game_code.sh` reads the codes of a release's archives and fails when they differ; a build's
`game_code_files.txt` has a line for each source, to see which one it is.

Play options (`Hooks::options`) are never a reason to refuse: the host's apply for the match. They are Mario Party 3's
skips, and every setting that changes what a game computes (Board Movement, Map Scrolling, Character Models, Message
Box Text; Mario Party 1's and 2's 2D Backgrounds too), which a game lists with `setting_option(key)`. Code that reads
such a setting asks `mp_match_setting(key, own)` (`src/match_settings.h`): the host's value while a match lasts, on
the host too, so a change made in the menus mid-match waits until it is over, and the player's own otherwise. Nothing
is written to a player's settings. `Hooks::settings` still refuses, for a setting that can't follow the host's; no
game lists one. Everything else (the window's shape, frame rate, resolution, sound) is each player's own.

### Saves over the network

The host sends its save with the start. Every copy, the host too, then plays the match on `saves/<game id>/online.bin`,
a copy of the host's save, so no one's own save is touched and every copy starts from the same one. The connect, and so
the save, has to happen before the game reads its save; each game places that.

A program can send files of its own with it (`mp_netplay::set_extra_save`), for game state that lives in the program
rather than the save: a build with several games in it keeps the guest games' records in its own files, say. The
host's bytes go after its save (the game's save's size exactly, then the program's bytes, their size as 4 bytes
little-endian and `MPXS`: `netplay::join_save`), and every copy hands the program its part before the game reads its
save. The program keeps them for the match only, never over the player's own files. On a new save the part is empty.
A match that starts again for a player who is back has its party after both (A player's return, above), and the
program's bytes are then the match's as of that turn (`take_match`): what its players picked in the party's setup, not
what the host's own files still say.

### Window shapes in a match

Players keep their own window shapes: a 4:3 player, a 16:9 one and a 21:9 one can play one match, each picture filling
its own window. A game's widescreen patches read the window's shape for two different things, and a match keeps them
apart:

- **Play**: what stays in the game's memory. That covers a camera's clamp on a board's map, a stage's model made wider,
  a model hidden or loaded past 4:3, an item or a player placed out at the window's side, and the tiles a background
  reserves. These read `mp_play_aspect_ratio()` (src/netplay/engine_native.cpp). In a match it returns the one shape
  every copy agreed at connect. Out of a match it returns the window's own, as `mp_aspect_ratio()` does.
- **Picture**: what only draws. That covers a scissor, a viewport, a projection, a command in a display list, and
  the HUD's and wipes' places. These read `mp_aspect_ratio()` (src/aspect_ratio.cpp), the window's own, in a match too.

The play aspect is the widest in the room. Each guest's JOIN carries its picture's shape (`Game::window_aspect`,
`mp_display_list::picture_aspect()`: the window's, or 4:3 with Aspect Ratio Original). The host takes the widest of
its own and theirs, and sends it in the start. It goes as the float's bits, so every copy plays by the same float. It
stays for the whole match, restarts included, and a recording keeps it. A shape outside 4:3 to 4:1 reads as none (0).
`Session::play_aspect()` gives it; 0 means not in a match.

The cost of taking the widest is that a narrower player's window shows less than the game was placed for. The board
camera stops short of the map's sides by the widest window's margin, and a 4:3 player sees the map's edge spaces at the
window's edge. Players or items placed out to a 21:9 window's sides are cut off in a 4:3 one. A stage made wider shows
stretched. The game stays the same on every copy, and that is what a match needs. A game may still keep a reader on the
picture when it changes only what is drawn.

An engine patch must not call a new native (Hooking a game in, below), so `mp_play_aspect_ratio` is the game's to
list in its `syms.ld` and call. An engine helper whose result stays in memory takes the aspect from its caller:
`board_back_stage_widened_at(widest, aspect)`. `board_back_stage_widened(widest)` stays as it was, on the window's
shape, so a game that doesn't play online builds unchanged.

**The engine's readers** (src/, patches/):

| Reader | Kind | Why |
| --- | --- | --- |
| `board_back_stage_widened_at` (patches/board_back.c) | play | Its result is a stage model's scale in x, kept in the game's heap. The caller passes the play aspect. |
| `board_back_stage_widened` (patches/board_back.c) | window | The same on the window's shape (`mp_aspect_ratio`): for a game out of online play only. |
| `picture_x` (patches/board_back.c) | picture | x of a G_EX command in the background's own list. |
| camera_view.c `split_times`, `split_edge`, `split_centre_x`, `split_picture`, the viewport | picture | Scissors, viewports and projections of a split screen's pieces, written to the frame's list and to the patch's own draw buffers (`centred_viewports`, `shifted_projections`). |
| `mp_hud_sprite_left`, `mp_hud_sprite_right` (src/hud.cpp) | play | Where a game's sprite manager drops a sprite wholly off the screen, so what its frame's buffer and its sprites' places hold. By `mp_display_list::play_aspect()` (src/aspect_ratio.cpp, the match's through engine_native.cpp). On the window's, a 4:3 copy dropped Mario Party 3's title-screen sprites past 4:3 that 16:9 and 21:9 copies drew. |
| src/hud.cpp (the sides' zoom, `picture_short_half`, `zoom_to_sides`, the front pictures, a reaching sprite's move) and src/wipe.cpp | picture | The HUD's and the wipes' commands in the frame's display list, rewritten on the way to RT64. |
| `mp_aspect_ratio`, `mp_picture_widening` (src/aspect_ratio.cpp) | picture | The window's own, for a game's draw-only readers. |

**A board's tiles.** The tiles picked decide what the game's heap takes and in which order, so they follow the play
aspect, never the window's: a game's patch passes `mp_play_aspect_ratio()` to `board_back_side`, which gives
`board_back_area` a 21:9 picture's side (120 pixels past each side of 320) up to that shape and as far as the picture
goes past it, 32:9's 267 at the most. The extra slots (`board_back_archive`) are the same at every shape. Two things
still made the tiles picked follow the window:

- the board camera's clamp, which is the game's play reader (below);
- the last frame's view, which `board_back_area` adds to this one's while the map pans. It took the view the game's
  patch passed to `board_back_view`, and Mario Party 2 and 3 zoom that view by the window for a map no wider than
  320 (and by the 2D Backgrounds setting). `board_back_area` now keeps its own history of the views the game picked
  tiles for, so the picture's zoom no longer reaches the heap.

`board_back_4x3()` follows the view passed to `board_back_view` too, so a play write gated on it follows the window
wherever the game zooms that view by the window's shape. Mario Party 2 has five such gates; Mario Party's Mini-Game
Island HUD is one.

**Memory that only draws** differs between copies with different windows, and stays out of the checker through each
game's noise list:

- the frame's display lists and `gMainGfxPos`, which hud.cpp's `mp_hud_list_picture_start`/`end` and camera_view.c
  write into, as do Mario Party 3's display-list rewriters in src/game/recomp_api.cpp (the snowball sea, the pump
  flash, whose list is kept at 0x80107738, the popgun house, the fowl sky);
- the game's camera viewports per frame in flight (Mario Party 2's Camera + 0x58), which `vscale`/`vtrans` zoom, and
  Mario Party's Face Lift camera `vtrans`;
- the projection matrices `camera_view_projection` writes, if a game keeps them in its camera;
- Mario Party 3's Game Guy's Magic Boxes mask buffers and Mario's Puzzle Party cloud sprite x, and Mario Party 2's
  Dungeon Dash haze sprite and the clear colour;
- the scheduler's swap-chain message ring and `D_800BD810` (Mario Party 3's names), which follow when RT64 presents.

The ranges and their names are each game's. They go in its noise list with these reasons, on its online card.

**The games' readers** are marked play or picture on each game's online card. A game changes only its play readers
to `mp_play_aspect_ratio`:

- **Mario Party** already keeps them apart (patches/determinism.c `play_aspect_ratio()`, 23 play readers). It only
  has to return the native. Three are still on the window: `widen_object`/`widen_model` (widescreen.c), which take
  `board_back_stage_widened_at(widest, play_aspect_ratio())`; the results screen's row slide (us.toml); and the
  instructions' cloud step (src/game/instructions.cpp, `mp_picture_widening`).
- **Mario Party 2**: 19 play readers, among them the board camera's clamp (background.c), Crazy Cutters' layout, the
  stage widenings, the parade, Blooper and Honeycomb places, the Cake Factory items and the Bowser Space text box. Its
  five `board_back_stage_widened` calls (widescreen.c) become `board_back_stage_widened_at` with the play aspect. Its
  five `board_back_4x3()` gates need the view zoomed by the play aspect. The 2D Backgrounds setting
  (`recomp_bg_zoom_2d`) also chooses play writes, so it has to be one of the settings a match takes from the host.
- **Mario Party 3**: the board's and the duel board's camera clamps (`map_past_4x3` in background.c and
  duel_background.c), the backdrop model's widening (backdrops.c), Cheep Cheep Chase's water, props and braziers (its
  patch and us.toml's hooks), the Tidal Toss wall's radius, the board's hide test and the Lakitu's x in us.toml. The
  rest only draw: the 2D background's zoom, the split screens' edges (widescreen.c) and recomp_api.cpp's list
  rewriters.
- **All three**: Message Box Text (`recomp_window_text_clean`, src/window_text.cpp) hides a box's text by writing its
  sprites' attributes in RDRAM, so it is one of the settings a match takes from the host in every game.
- **All three** pick a board's tiles by `board_back_side` of the play aspect (background.c, and Mario Party 3's
  duel_background.c): see A board's tiles.

### The desync checker

Each agreed frame every copy hashes RDRAM in 256 buckets of 32 KB (8 MB; a 4 MB game uses the first 128; a game whose
patches keep state past the 8 MB, one bucket more: Hooking a game in), with the
game's noise list blanked first: the ranges that differ between copies without the game going out of step (a copy's own
pad buffers, the audio thread's state, the stack the scheduler leaves behind). Every range in a noise list has its
reason beside it. A range with `when=<bit>` is noise only on frames the game sets that bit of its noise mask (a buffer that is only
scratch in one scene). A game can also add ranges each frame (`dynamic_noise`), for things like a heap block that
moves. The
digests go to the host with the pads; a copy whose differ from the host's is out of step. It hashes whichever RDRAM is
live, so a build with several games in it needs no second checker.

On the first difference each copy writes its RDRAM to `MPNET_LOG/autopsy-f<frame>-seat<N>.bin` (with `MPNET_SNAPS=<n>`
the copy keeps the last `n` frames of RDRAM, so the dump is the very frame the difference arose in, not a few later).
`tools/netplay/` compares two dumps by area and names the noise ranges they fall in.

### Repair, then restart

A difference is repaired before anyone sees it, when it is small:

1. Host and guest pick a frame a little ahead (`agreed + min(2 * delay + 6, 120) + 15`), both stop there and snapshot
   RDRAM with the noise blanked.
2. The guest sends its area hashes (257, 128 to an RSYNC); the host answers which areas differ (more than 100: too
   many, go to step 5). The processes' registers go as one area more: they are outside RDRAM (`src/process_place.h`,
   through `Game::outside`), and a memory mended alone would differ again by them. The calls each process sleeps in are
   outside it too, on native stacks, and a repair can't bring those over: a guest with the host's memory and a process
   at another place stopped for good (Mario Party 1, a board still loading) or differed again at once (Mario Party 3).
   So the guest also says where its processes are, and where that isn't where the host's are, go to step 5 at once. Two
   copies of one build compare the native calls. Those tell nothing to another build, a Windows and a Linux player's,
   where one place can even have two (a compiler gives a loop's first pass its own code). So each copy numbers its calls
   for itself and logs every frame's (`src/netplay/places.h`). The guest says when each process was last where it is
   now, before the games went out of step. Where the host's process was then where it is now, they are at the same
   place; if not, the host asks the same the other way round. Where one copy's process is in calls it never slept in
   before the difference, the other's must be too, and as many places on. That is wrong for a moment where only one
   build has a second number for a place and first comes to it just then: the match starts again though a repair would
   have done. A web page can't tell its calls, so against one, registers that differ count as another place.
3. For those areas the guest asks the hashes of each 256-byte piece, then only the pieces that differ, and writes them
   into its RDRAM outside the noise ranges.
4. The guest checks the areas again and both play on. Three tries; the count starts over after 60 clean frames.
5. When repair fails, takes over 20 s, or the tries run out, the host starts everyone again from the last turn's save:
   `turn_save()` on the host, sent as a blob, `restart()` on every copy, and lockstep starts over at the next
   generation. At most three restarts a match; after that the match ends. A game without these hooks starts the match
   again from the latest turn's party instead (A player's return, above); with no party to go on with, it ends.

`MPNET_NO_REPAIR=1` skips straight to the restart.

### Recording and replay (a test tool)

`MPNET_RECORD=<file>` writes every agreed frame: a header (`u32 'MPNR'`, `u32` 2, seat, seats, delay, the play aspect
as an `f32`, the game's id; version 1 had no aspect),
then per frame `u32` frame, the 13 agreed input words and the `u64` digest; `u32 0xFFFFFFFF` marks a restart.
The save the match started from goes beside it as `<file>.save`. A match that starts again (A player's return) is a new
recording, `<file>.<generation>`: `inputs.rec`, then `inputs.rec.16`, `inputs.rec.32`. `MPNET_REPLAY=<file>` plays a recording back alone,
on that save, and reports the first frame whose digest is not the recorded one. The host's play options are not in the
recording: replay with the same ones.

### Running it

Nothing in a release starts netplay by itself: with no `MPNET_*` variable set the native does nothing, and a player
is online only through online play's screen (below). For a test, set these before the game starts:

| Variable | Meaning |
| --- | --- |
| `MPNET_ONLINE=0` | hide online play (a web page hides it unless this is `1`) |
| `MPNET_HOST=<port>` | host on this UDP port |
| `MPNET_JOIN=<host:port>` | join a host |
| `MPNET_REPLAY=<file>` | play a recording back |
| `MPNET_SEATS` | players the host waits for (2 to 4, default 2) |
| `MPNET_PORT` | a guest's own UDP port (default: any) |
| `MPNET_PEER_VIA=<seat>=<host>:<port>,...` | a test tool: where this guest sends to another guest, instead of the address the host gave (the harness's pair links) |
| `MPNET_SEAT` | the seat a guest asks for (default: the next free one) |
| `MPNET_PORTS` | which seat and controller each game port takes, `seat.controller` or `-`, e.g. `0.0,1.0,-,-` |
| `MPNET_DELAY` | the player's least input delay in frames, 0 (default, Auto): the least that does not stall |
| `MPNET_KEY` | the match's key; copies with another are not heard |
| `MPNET_LOG=<dir>` | `netplay-seat<N>.txt` and the RDRAM dumps go here |
| `MPNET_NOISE=<file>` | more noise ranges, a line each: `<start> <end> [when=<bit>] <reason>` (hex addresses; the reason may be a `# comment`) |
| `MPNET_RECORD=<file>` | record the match |
| `MPNET_DUMP_AT=<frame>` | dump RDRAM at that frame too |
| `MPNET_PLACES=1` | write where each process sleeps to stderr at every frame (`[place]`) |
| `MPNET_BREAK_AT=<frame>[@<addr>]` | change a byte on purpose at that frame (tests the checker and repair) |
| `MPNET_SNAPS=<n>` | keep `n` frames of RDRAM, so a dump is the frame of the difference |
| `MPNET_RESTART_AT=<n>[x<k>]` | a test: the game starts over in place n frames after its boot, k times (1), and connects on the boot after |
| `MPNET_ONLINE_AT=<n>` | a test: online play's screen opens n frames after the game's boot, wherever the game is |
| `MPNET_CLIPBOARD=0` | a test: a room's code or address neither goes to the clipboard nor comes from it |
| `MPNET_NO_REPAIR=1` | restart instead of repairing |
| `MPNET_GIVE_UP=<s>` | seconds without an answer before connecting fails (default 60) and without a player before a match ends (default 90) |
| `MPNET_CLOSE_AT=<frame>` | a test: this copy ends at that frame of the match as in a crash, with no goodbye; not again after a return |
| `MPNET_RETURN=1` | a test: the game's first flush goes back into the match its last copy was in, with nobody asked. `0`: the player isn't asked either |
| `MPNET_PADS=<source>` | test: controller 1 is an emulated player: `random:SEED[:HOLD]`, `script:FILE` or `record:FILE[@PORT]` (below) |
| `MPNET_LAG=<file>` | test: a line per frame, `<frame> <asked_us> <played_us> <delay>`, for the harness's lag numbers |
| `MPNET_FAST_US=<us>` | test: this copy's VI clock runs that many microseconds a frame fast, as a PC whose clock is a little fast |
| `MPNET_NO_PACE=1` | test: the game's clock does not take the pace (the stalls without it) |

### Hooking a game in

A game fills `mp_netplay::hooks()` (`src/netplay/engine_native.h`) before its first frame: its noise list, its play
options (the host's settings among them) and how to apply them, its turn save and restart, a held screen while waiting,
and a message box. The engine fills in the rest of `netplay::Game` itself: the game's id and RDRAM, the program, ROM
and mods for the game check, and the save every copy plays on.

A game's patches live in their own memory past the 8 MB (the runtime's `patch_rdram_start`, 0x80801000), which the
checker doesn't see: a patch's static that is game state (MP3's sound-effect stand-ins, `patches/frame_facts.c`) could
part between copies, and every repair copied the host's 8 MB and left it parted, so the difference came back. Such
statics go in a section of their own that the game's `patches.ld` puts first, at 0x80801000, padded to a size the game
names in `hooks().patch_state` (0x7000 at most): the checker then covers one 32 KB area more, 0x80800000-0x80808000,
with the runtime's PI handles below the patches and whatever follows the section left out as noise, and a repair mends
the state like any other. `MPNET_BREAK_AT=<frame>@<addr>` with an address in the section plants a difference there.

The game's own patch calls the native `mp_netplay_flush(io)` from its once-a-frame pad flush, and lists it in the
game's `syms.ld` (an engine patch must not call a new native, or every game that has not listed it fails to build):
`io` holds this frame's facts, two reads and an error word per controller; the native swaps in the agreed frame by game
port and returns 1, or 2 on the first frame after a restart, or 0 when netplay is off and `io` is unchanged. Right after
it, `mp_netplay::facts_age()` says how many frames old the agreed facts are (from the game's own native, as MP3's
`mp3_netplay_delay`).

So that a player whose game closed can come back (A player's return, above), the patch calls two natives more, both in
the game's `syms.ld`:

```c
mp_netplay_turn_saved(&party, sizeof party);   // at a turn's start, where the game itself saves: all it needs to go on
if (mp_netplay_go_on(&party, sizeof party)) {  // once, after the boot's first flush: put the party back, and go to its
    ...                                        // board past the title and the menus
}
```

A game whose turn should keep something of the try that broke (MP3's list of the minigames played last, so that the
roulette doesn't land on the same one again) writes it over the same bytes of that party with
`mp_netplay_turn_add(at, bytes, size)`, in its `syms.ld` too. It is no new turn: the 3 returns count on.

They do nothing outside a match. Each game's is its `patches/match_party.c`: the structs its own save holds of a party, the
place in its turn loop where it saves, and the scene its menus would open a saved party with. A game without them still
gets its player back, but the match starts again from its beginning.

Its play readers (Window shapes in a match, above) call `f32 mp_play_aspect_ratio(void)`. The game lists that in
its `syms.ld` too, and passes it to `board_back_stage_widened_at`.

When it returns non-zero the patch also sets `prc_zero_dead_stack = 1` (`patches/process.c`): a process that yields
then zeroes the stack below its stack pointer. The bytes left there from deeper calls differ between copies (a
different path to the same state leaves different garbage) and would read as a difference; zeroed, they cannot. It is
0 by default, so a game not in a match is unchanged.
It does not reach a hole in the frame the process sleeps in (padding, a variable not written yet), which still holds
what an earlier, deeper call left there. So a function that works with something each copy has its own of, such as
which of the sound library's real voices are free, clears the stack it used before it returns, on every way out (as
MP3's `patches/frame_facts.c` does); otherwise two copies in step can read as different until the sleeping function
returns.

A program with several games in one RDRAM (it swaps a game's memory in when that game plays) needs no second checker:
the checker hashes whichever game is live. The noise list and the patches' state, though, are each game's own, so such
a program fills `hooks()` with ones that ask which game is live each frame. Its own files that the games read go with
the save (`set_extra_save`, Saves over the network).

### Online play's screen

**On for every player, and called experimental.** The screen's heading says so: the word comes off when enough people
have played it. `MPNET_ONLINE=0` hides online play (`netplay::online_menu_on`). On a web page it is the other way
round: hidden unless the address has `?MPNET_ONLINE=1`, until it has been played between real browsers. The test knobs
under Running it (`MPNET_HOST`, `MPNET_JOIN`, ...) ask no switch: they are the testers' and the harness's.

One screen, the same in every game (`src/netplay/online_screen.h`), opened from the start menu and from
inside the game: from a place of its own among the game's modes, which the game's patches make (Online in a game's own
menus, below). It is drawn by recompui over the game's picture, in the
Mario Party 64 look clintosfan designed for these programs' menus: the heading in the four players' colours between
gold stars, a wooden sign under it, a dark see-through panel with a bronze frame, and blue, gold and green buttons
(`src/netplay/online_look.h`; the heading, star and pencil are the SVGs in `src/netplay/art`, drawn for this). The
button hints at the bottom have no bar behind them. It replaces the handover's outside launcher, portable copy, shared-memory room and pinned download.

- **The pages.** The first has everything on it: the player's name at the top, Host a Room on the left (on a UDP port,
  7100 by default, or with a room code) and Join a Room on the right (the host's `address:port`, for where a room code
  doesn't get through, or a room code). Choosing a field opens its letters; typing or pasting on it does too. Host and
  Join act at once on a filled field, and open it, saying why, when it won't do. A hosted room's code, or its address,
  is put on the clipboard, and Join starts with a code found there. The name, port and last address are kept in
  `online.txt` in the game's config folder; the first page says only that an address is saved. Letters are typed on the keyboard or
  picked on the screen with a controller.
- **The room** (`src/netplay/lobby.h`). The host sees each player with their ping, ready or not, and whether their game
  is the same (the game check before the match: program, ROM, mods in order), with each difference spelled
  out; it can remove a player, pick who plays which controller port, the least input delay (Auto, the least that
  does not stall, or at least 1-10 frames) and the save (the host's, which every player plays a copy of, or a new
  one). Start is open only when every player is ready, on the same game and has a port. In a room of 3-4 the guests
  test their own links to each other on the room's socket (`LINK`), and once two have been in the room together for
  2 s without each hearing the other, every player's room says so under the players: "Ann and Bob can't reach
  each other directly: their pads will go through the host, which adds input delay for both." The host can still
  start; the line goes when the two hear each other. Hosting by address asks STUN for the public address to show (the
  table above) and, at the same time, the home router to open the port (UPnP, below); a line in the room says what
  the router did: "Your router opened UDP port 7100 (UPnP)", or why not and that the port must be forwarded by hand.
  **No IP address is on the screen unless its player asks for it**, as the game may be on a stream: the host's is on the
  clipboard, and the room's Show Address shows it, with the one for the home network, until Hide Address.
- **UPnP** (`src/netplay/upnp.h`, after drwienerful's `upnp.c`). An SSDP search on the home network finds the router;
  its description file names its WANIPConnection (or WANPPPConnection) service, and SOAP calls to it ask for its
  internet address and add a UDP forward of the room's port to this PC (described `Mario Party online play`, for an
  hour, renewed every 20 minutes). A port another PC already has moves the forward to one of the next nine (the line
  then names that port); a router that keeps only forwards with no time limit gets one; a router whose own internet
  address is a home or shared one (another router, or the internet company's, in front of it) is named on the line,
  as that one won't forward. The forward goes with the room's socket into the match (`Lobby::Match::forward`) and is
  removed when the match ends, or when the room closes without one; a crashed game's lasts until its hour is up, and
  the next host on that port replaces it. `MPNET_UPNP=0` turns it off; `MPNET_UPNP_SSDP=<ip:port>` sends the search
  to a stand-in router instead of the whole home network.
- **In the match.** `src/netplay/menu.h`'s boxes over the game, in the same look: a line at the top while the match holds
  and when it was repaired or restarted (`mp_netplay_menu::hold`, `note`); a box in the middle for a player whose game
  closed, with the seconds left and the host's Stop Waiting (`waiting`), and for a match that ended (`message`).
- **Return to your match?** The box a player gets when they open the game again after it closed in a match (A player's
  return, above), over the start menu, with the seconds the others still wait.

The room talks over the same UDP socket the match then plays on, as packets starting `MPLB` (HI from a guest, COOKIE back
to a new one, SET for its game set in pieces, ROOM from the host, BYE, and LINK between two guests), keyed by `room_key(game_id)`: a room joined by address is open to
anyone with the address, so the key is no secret; it keeps other programs' and other games' packets out (What the network can and
can't do, above).

A game has it by registering, in its launcher setup:

```cpp
mp_netplay::register_game();
menu->add_start_game_or_load_rom_option();
mp_netplay_menu::add_option(menu, game.game_id, game.mod_game_id, true);
```

`add_option` tells the engine which game it is. Its last argument, `in_start_menu`, also adds "Online Play
(Experimental)" to the start menu, which opens the same screen: every game asks for it, as its place inside the game is
easy to miss. A web page always gets it. Registering also needs
building the sources `src/netplay/sources.cmake` lists (`include` it, then `target_sources(<the game> PRIVATE
${MP_NETPLAY_SOURCES})`; a game's own list misses the next file added here, and only a full link shows it), with
`ws2_32` and `winhttp` on Windows, `${CMAKE_DL_LIBS}` elsewhere; with MSVC or clang-cl `udp.cpp` and `mailbox.cpp` also
name their library to the linker, so a program linking another game's netplay objects without that game's CMake still
links. A program that doesn't register
shows no Online, nor does one with `MPNET_ONLINE=0` (above). The match starts from the room's
Start: each copy takes the room's settings and socket (`mp_netplay::play_match`) and starts the game, and the game's
first `mp_netplay_flush` plays it.

The harness joins a game's room as a player does: `netplay_emu --join-room HOST:PORT --room-game <game_id>` (its
header), printing each change of the room. Its game is made up, so a real game's room shows it as a different game,
with Start closed. `netplay_lobby` (below) tests the room itself: joining, the game check, the
ports, starting a match on the room's socket, leaving, a full room, and the guests' links (a guest that can reach
only the host is named on every room page, with each other guest, as going through the host).

### Online in a game's own menus

The game's patches put Online among its modes, in its own look (a line in Mario Party's Warp Pipe list, a cloud on
Mario Party 2's sign, the red grid on Mario Party 3's mode select), and open the screen from there with the engine's natives
(`src/netplay/room_natives.cpp`), each with a line in the game's `patches/syms.ld`:

```c
if (mp_online_on()) ...             // there is online play, and this isn't a match: show the game's Online
if (mp_online_show()) {             // the player chose it
    while (mp_online_showing()) {   // the game's menu waits; false: the player left the screen
        HuPrcVSleep();
        sound = mp_online_sound();  // 1 opened, 2 closed, 3 the cursor moved, 4 chosen, 5 back, 0 none
    }                               // the game plays its own sound for each
}
```

- Every player's own A, B, Start, D-pad and stick work the screen, as do the keyboard and the mouse. The game's pads
  read as let go from when it shows until it is gone and the buttons that closed it are up. The settings menu opens
  over it and closes back to it.
- Start calls `restart_into_match` itself (below); if the new copy can't start, the room says why.
- C++ opens it with `mp_netplay_menu::show_room` (`src/netplay/room_overlay.h`), which also takes what to draw behind it
  where no game runs (`set_room_backdrop`), and the launcher's tabs to show above it there (`set_room_tabs`: each
  leaves the screen and opens its own page; the one that opens nothing is this screen). Called over a running game's
  settings, it takes their place with the same tabs: Back, Escape and the X close it and them, to the game.

What the pages say and do is `src/netplay/room_pages.h`, with no drawing: a page is a title, lines of text, a list of
choices and where the cursor starts, and takes the player's presses. `RoomPage::version` goes up when anything on the
page changes (another player's ready, say), so the screen redraws only then, and `screen` when it is another page.
`netplay_room_pages` (a ctest) plays a host and a guest through the pages, from the first to a started match.

A patch can draw the pages itself instead: the `mp_room_*` natives in `room_natives.cpp` hand it the page as a plain
struct and take its presses (`patches/room_page.h` has the struct and says how a menu's loop uses them). Players name
themselves, so every text a patch gets is printable ASCII, cut to its size.

### Starting the game again into a match

A game whose own menus have Online (its mode select, say, beside its other modes) opens the room while the game runs,
and every copy then starts the game again into the match, since lockstep needs every copy at the same frame from the
boot. The game passes the room's match to `mp_netplay::restart_into_match` (`engine_native.h`), which takes one of two
ways.

**In place**, where the game's runtime has `recomp::restart_game` (it defines `LIBRECOMP_RESTART_GAME`) and Online is
shown: the program, its window and the room's socket stay, and the game goes back to its boot. `register_game` has the
runtime keep the boot (`recomp::allow_restarts`), and the restart is only asked for in `restart_into_match`: the next
`mp_netplay_flush` does it, on the game's main thread, where every process is parked. The runtime ends the game's
threads and puts its memory back, then the engine ends every process's thread (`mp_prc_end_all`), reads the player's own
save file again and forgets the last match, and the boot's first flush plays the new one. `MPNET_RESTART_AT=<n>[x<k>]`
tests it alone: the game starts over n flushes after its boot, k times. A match that starts again for a player who is back
does the same on every copy that is still there, in the middle of play.

The program's own variables stay, so a game whose C++ keeps anything the game reads sets it to its start at the boot's
first flush; a patch's static in the game's memory, loaded again at the boot, says it is the first. Mario Party 1's count
of song commands went on instead: two players whose title screens had played a different number of songs began a match
with different counts, and it stayed black (its `mp1_facts_boot`).

**In a new copy of the program**, where the runtime can't (`src/netplay/relaunch.h`), or kept no boot. Then it:

- if this copy hosts, answers the room's packets for 1 s more, so that a guest whose last ROOM got lost still hears
  the start;
- closes the room's socket and leaves its router forward up (`PortForward::keep`: it stops renewing it, and nothing
  removes it);
- starts the program again with `--game <this game>` (the runtime's own switch: the game starts straight away, with no
  start menu; the game's `main` must give the runtime its arguments, `cfg.argc` and `cfg.argv`, or the new copy stops at
  the start menu), with the match in its environment as `MPNET_MATCH` (a line of text: the role, the port, the seats, the
  delay, the room's key and the one its packets are sealed under, the save, the host's address for a guest, every player's addresses for the host, and this PC's
  IPv6 address and port when the room's socket had one); on
  Windows it is handed the console's handles and no other;
- and quits this copy (`ultramodern::quit`).

The new copy's first `mp_netplay_flush` takes the match (`netplay::take_handed_match`): it opens the same UDP port
again (trying for 10 s while the old copy quits), its IPv6 half too, so the routers' mappings, the hole punch's
included, still lead to it, renews the router forward as its own, drops the room's packets still in flight, and
connects. If the port can't be had, it says so in the game's message box and the game plays on alone. The test settings
(`MPNET_LOG`, `MPNET_RECORD`, ...) are read from the environment again, as for a match from a launcher.

A router that moved the forward to another port (UPnP, above) gave the room that port outside, and the new copy asks
for the same one again, which the router normally still gives to this PC. A page can't start another copy of itself,
so `hand_over` refuses there (the web builds have no such menu). `netplay_relaunch` (a ctest) checks the match's text
both ways and taking it up; `test_room_code.py` plays a host and a guest by code, each handing the match on
(`netplay_emu --relaunch`).

A game whose build lists the engine's sources one by one lists `src/netplay/{relaunch,room_open,room_pages}.cpp` too
(`engine_native.cpp` and `menu.cpp` call them), or moves to `src/netplay/sources.cmake`, which also has the screen.

### Testing the core

`src/netplay/CMakeLists.txt` builds the core alone and `netplay_loopback`: two copies on one PC over `127.0.0.1` with a
fake RDRAM, no game. It checks that pads arrive by port, that the delay is set from ping, that a match survives 20%
packet loss, that a planted difference is caught at its frame, repaired 256 bytes at a time and dumped, that a
difference with repair off restarts both from the turn save, that a guest with another ROM is refused with the reason,
that a recording replays with no difference from the match's save, that three copies with 4:3, 21:9 and 16:9 windows
all play by 21:9 (and their recording replays by it), and that a noise list reads its reasons. The `back` tests end a copy
in the middle of a match and bring it back in a new one: a guest, two, the host, the host and a guest, in the first
turn and after a turn save, with packet loss (`backloss`), with strangers asking for the seat (`backeve`), the same turn
crashing each time (`backloop`), a difference no repair mends (`backdiff`), nobody back in time and the host who stops
waiting (`gone`), and players who leave on purpose or come too late (`leaves`). `netplay_lobby` tests
the room the same way (two guests and a host, no game: names, seats, ping, ready, ports, a different game,
a started match playing frames, leaving, a full room, the cookie) and online play's switch (`online`: on,
unless `MPNET_ONLINE` is `0`). Engine CI builds and runs both on Linux and Windows (`ctest`).
`engine_native.cpp`, `menu.cpp`, `room_overlay.cpp` and the `online_*.cpp` include recompui, librecomp and ultramodern,
which only a game's build has, so this build leaves them out; engine CI's `mp3` job compiles them, on Linux and Windows: Mario Party 3's CI compiles every
`src/netplay` source the game doesn't list yet with the game's headers (its `EngineNetplayCompileCheck`).

```sh
cmake -S src/netplay -B build/netplay -DCMAKE_BUILD_TYPE=Release
cmake --build build/netplay
build/netplay/netplay_loopback          # or name tests: pads delay loss repair restart refused replay aspect noise
                                        # takeover links saves back backloss backeve gone leaves backdiff backloop
build/netplay/netplay_lobby             # or: room differs match leave full cookie links online
```

## The harness: emulated players

Online play is tested by emulating players, automatically. Two layers share the network emulator, the pads and the
lag numbers:

1. **No game, no GPU, in engine CI on every pull request.** `tools/netplay/emu.py` starts 2 to 4 `netplay_emu`
   processes (`src/netplay/test/emu_player.cpp`: the core and a made-up game, paced at 60 frames a second and set up
   by `MPNET_*` as a game is) and puts `tools/netplay/relay.py`, the network emulator, between every guest and the
   host, and in a match of 3-4 between every two guests too (their own link, the same network; `--no-link A-B`
   leaves a pair without one, so its reports go through the host). Its `ci` suite is what the CI's netplay job runs, on Linux and Windows:

   | Run | Players | Network |
   | --- | --- | --- |
   | 2p clean | 2 | none added |
   | 2p, 3p, 4p bad | 2, 3, 4 | 90 ms each way, 40 ms jitter, 3% loss, 1% duplicated, 2% reordered |
   | 4p bad, drop and router | 4 | bad; seat 2 drops for 3 s, seat 3 sits behind a router and comes back from a new port |
   | 4p bad, 1-2 via the host | 4 | bad; guests 1 and 2 have no link of their own, so theirs go through the host |
   | 2p awful | 2 | 180 ms, 90 ms jitter, 10% loss |
   | 2p home, a PC that hitches | 2 | two homes in one country, 30 frames a second; seat 1 stops for 300 ms every 220 frames, and the delay must stay short |
   | 2p checker | 2 | a byte planted at frame 300: the run passes only if the host finds it at that very frame |

   A run passes when every copy played every frame, the host found no difference, nobody restarted, the recordings
   are the same frame for frame, every two guests with a link of their own linked straight, and the lag is within
   `tools/netplay/lag_limits.json` for its network (a run with a drop, or a pair with no link, is held to sync only:
   its stall is the drop, its delay the long way round). A failure names the first differing frame and the 32 KB buckets
   each guest's memory differs from the host's in, from the copies' RDRAM at that frame, and keeps the run's folder
   (CI uploads it). By hand:

   ```sh
   cmake -S src/netplay -B build/netplay -DCMAKE_BUILD_TYPE=Release && cmake --build build/netplay
   python -I tools/netplay/emu.py --emu build/netplay --suite ci
   python -I tools/netplay/emu.py --emu build/netplay --seats 4 --profile bad --seed 7 --frames 3600        --outage 2:20-25 --nat 3:5 --pads 1:script:my-pads.txt
   ```

2. **The game itself, through gpu-queue.** `tools/netplay/np_test.py` starts a copy of a real game per player on one
   machine. `--profile bad --seed 7` puts the same network emulator between them (`--outage`, `--nat` as above;
   a game sends every frame, into an outage too, so its router only forgets it while `--hold SEAT:A-B` has that copy
   stopped, as a laptop sleeps: `--hold 3:300-306 --nat 3:2` brings seat 3 back from a new port),
   `--pads SEAT:SOURCE` makes a seat an emulated player, `--seat-aspect SEAT:Expand` and `--seat-window SEAT:WxH` (the
   window's size, e.g. `--seat-window 2:1680x720` for 21:9) give copies different window shapes, and `--seat-option` different host options. `--crash SEAT:FRAME` ends a copy in
   the middle of the match as a crash does and opens the game again 3 s later (`--back SECS`), which must find its own way back;
   the frames before the crash and after the return are each compared on every copy. Its report says PASS or the first differing frame with
   rdiff.py's account of the memory, and the lag. Several copies of a game on one GPU are heavy: bots run it as a
   gpu-queue job at their card's priority.

**Bots run both on every netplay card**: `emu.py --suite ci` before landing anything under `src/netplay` or
`tools/netplay` (CI runs it again on the pull request), and a game's np_test.py run over `--profile bad` with emulated
pads when the change touches a game's hook or noise list, and before each game's release card.

### Emulated pads (`MPNET_PADS`)

A copy with `MPNET_PADS` set plays controller 1 from the source instead of its own controller (`src/netplay/pads.h`):

- `random:SEED[:HOLD]`: seeded random buttons and stick, each held `HOLD` frames (default 6), never Start.
- `script:FILE`: lines `<frame> <buttons> [<stick x> <stick y>]`, each held until the next line's frame. Buttons are
  `-`, names joined by `+` (`A B Z START DU DD DL DR L R CU CD CL CR`) or a hex number. `#` starts a comment.
- `record:FILE[@PORT]`: game port `PORT`'s pads (default: the seat's number) from an `MPNET_RECORD` recording. Played
  with the delay it was made with, a seat gives back exactly the pads it had.

The source is asked for the frame a report is for (the frame number plus the delay), so the same source gives the same
agreed pads on every run.

### The lag numbers (`MPNET_LAG`, `tools/netplay/lag.py`)

Each copy logs, per frame, when the game's flush handed the core its pads and when the core gave back the frame to
play, on the machine's steady clock (one clock for every process on the PC). From those logs:

| Number | What it is |
| --- | --- |
| input delay | frames from a pad being reported to the frame it is played in |
| stall ms per minute | hitches: the worst copy's time its frames came later than one frame after the last (beyond 4 ms of slack), per minute of play. What a player sees as the game stopping |
| longest stall | the longest single hitch, any copy |
| in the core | time inside the core per frame (the fingerprint and waiting for the others' pads), p50, p95 and max. A copy with time to spare waits inside its frame and keeps its rate, so it is no hitch by itself, but it is frame time a game no longer has |
| input to screen | from a copy handing over its pad to the last copy playing the frame that carries it: p50, p95, max, in ms and in frames. Add the game's own drawing for what a player sees |

`emu.py` reports them for every run and fails a run past its profile's limits; `np_test.py` reports them for a game.
The limits are the lag table's numbers below with room for a busy CI runner.

**A busy machine.** Lag measured on a PC with no CPU to spare is the PC's: when other programs (a game booting, a
shared CI runner) take the cores, every copy runs late at once and a run can fail its limits with a core that is fine.
So `emu.py` watches the machine while a run plays: a thread sleeps 1 ms at a time and notes how late it wakes. The
core waits by sleeping too, so a hitch the core makes leaves that probe on time. On an idle Linux PC it is 0 ms late
a minute and on an idle Windows PC under 250; with a PC's cores taken it is over 1000. A run whose lag alone went over
the limits while the probe was over 300 ms a minute (or late by 50 ms once: the machine stopped) is played again, up
to three tries (`--tries N`). A run still fails when:

- its lag went over the limits on a quiet machine (a real hitch, at once);
- it went out of step or a copy did not finish, busy or not;
- its lag went over the limits in every try, each on a busy machine (a hitch that keeps coming back is not hidden;
  the failure says the machine was busy, so run it again on a quiet one before blaming the core).

The summary line's "machine late" is the probe's number; earlier tries are listed under the run. Windows needs one
more thing to measure at all: Windows 11 rounds a windowless process's sleeps up to its 15.6 ms timer tick, so
`relay.py` and `netplay_emu` opt out of that (the power throttling flag for timer resolution) and ask for 1 ms.

### The lag table

`python -I tools/netplay/emu.py --emu build/netplay --suite lag --jobs 4 --table` plays every network profile at 2, 3
and 4 players, 1800 frames (30 s) each, at 60 frames a second, and prints this table. The profiles (`relay.py`) change
one thing at a time: `rttN` is a steady N ms round trip on every link (each guest's to the host, and in 3-4 player
matches every two guests' own); `jitterN` is a 60 ms round trip with up to N ms more each way, packet by packet;
`lossN` is a 60 ms round trip losing N% of packets each way; `bad` and `awful` are the CI's (all of it at once).
Measured on the build server (32 cores, other teams' jobs beside it): 18 Dec 2026, when the delay followed the worst of
a seat's last windows, and 30 Dec 2026, with the delay its last windows needed but for one (Input delay above). `home`
(two homes in one country) is new on 30 Dec. 37 of the 39 matches held their limits the first time; `jitter5` at 2 and 3
players stalled for 0.2-0.3 s at the same instant as every other match running, the server's own stop, and are the
numbers of their second run, as are `rtt200` at 2 and 3.

| Network | Players | Delay (frames) | Stall ms/min | Longest stall ms | Input to screen p50 / p95 ms |
| --- | --- | --- | --- | --- | --- |
| lan | 2 | 1-2 → 1 | 150.0 → 0.0 | 21.4 → 0.0 | 18.2 / 34.9 → 17.1 / 17.4 |
| lan | 3 | 1-2 → 1 | 94.3 → 0.0 | 21.7 → 0.0 | 20.6 / 33.9 → 17.2 / 17.4 |
| lan | 4 | 1-2 → 1 | 28.2 → 0.0 | 5.5 → 0.0 | 23.1 / 32.2 → 17.6 / 17.8 |
| home | 2 | 1-3 | 194.7 | 34.6 | 50.4 / 52.7 |
| home | 3 | 1-4 | 197.7 | 28.4 | 50.6 / 68.8 |
| home | 4 | 1-4 | 314.7 | 43.2 | 55.7 / 72.4 |
| rtt30 | 2 | 2-3 → 2 | 76.0 → 0.0 | 22.3 → 0.0 | 34.8 / 52.1 → 34.1 / 37.7 |
| rtt30 | 3 | 2-3 → 2 | 21.1 → 0.0 | 10.6 → 0.0 | 34.9 / 51.3 → 37.2 / 38.4 |
| rtt30 | 4 | 2-3 → 2 | 65.6 → 0.0 | 14.3 → 0.0 | 36.6 / 51.4 → 33.9 / 39.8 |
| rtt60 | 2 | 2-4 → 2-3 | 85.9 → 46.0 | 23.3 → 23.1 | 51.0 / 68.1 → 50.5 / 53.0 |
| rtt60 | 3 | 2-3 → 2-3 | 114.4 → 64.9 | 29.5 → 32.5 | 52.1 / 55.0 → 53.8 / 54.1 |
| rtt60 | 4 | 2-4 → 2-3 | 185.1 → 64.7 | 36.2 → 32.4 | 52.2 / 68.9 → 50.6 / 54.3 |
| rtt120 | 2 | 4-6 → 4-5 | 231.6 → 97.5 | 50.2 → 48.9 | 85.1 / 106.5 → 83.8 / 89.4 |
| rtt120 | 3 | 4-6 → 4-5 | 271.4 → 117.7 | 64.9 → 59.0 | 85.5 / 104.2 → 84.2 / 89.1 |
| rtt120 | 4 | 4-6 → 4-5 | 319.6 → 110.5 | 68.0 → 55.4 | 85.4 / 103.7 → 83.9 / 88.7 |
| rtt200 | 2 | 7-9 → 7 | 263.1 → 156.6 | 85.4 → 78.7 | 118.6 / 154.9 → 117.2 / 130.3 |
| rtt200 | 3 | 7-9 → 7 | 234.8 → 177.2 | 90.6 → 89.1 | 118.5 / 151.0 → 117.2 / 133.7 |
| rtt200 | 4 | 7-8 → 6-7 | 290.9 → 313.9 | 99.5 → 83.9 | 119.3 / 146.0 → 117.3 / 133.2 |
| jitter5 | 2 | 3-4 → 3 | 139.0 → 40.5 | 18.6 → 10.2 | 51.6 / 73.4 → 50.8 / 58.7 |
| jitter5 | 3 | 3-4 → 3 | 159.7 → 48.5 | 23.6 → 20.2 | 53.8 / 71.9 → 51.4 / 62.3 |
| jitter5 | 4 | 3-4 → 3 | 165.2 → 57.2 | 31.0 → 28.7 | 53.6 / 73.0 → 55.5 / 58.5 |
| jitter20 | 2 | 3-4 → 3-4 | 355.9 → 469.5 | 32.5 → 42.9 | 68.4 / 71.1 → 67.2 / 69.4 |
| jitter20 | 3 | 3-5 → 3-4 | 453.8 → 352.3 | 56.7 → 30.4 | 68.8 / 84.4 → 68.8 / 69.8 |
| jitter20 | 4 | 3-5 → 3-4 | 405.3 → 439.8 | 52.1 → 46.0 | 69.0 / 85.5 → 67.9 / 69.7 |
| jitter50 | 2 | 5-6 → 5-6 | 360.9 → 459.0 | 56.4 → 40.6 | 101.5 / 106.1 → 100.8 / 106.9 |
| jitter50 | 3 | 5-7 → 5-6 | 434.3 → 577.1 | 52.6 → 61.3 | 102.1 / 118.8 → 103.2 / 109.3 |
| jitter50 | 4 | 5-6 → 5-6 | 409.3 → 580.0 | 60.8 → 72.4 | 102.6 / 113.4 → 102.1 / 110.9 |
| loss1 | 2 | 2-5 → 2-3 | 103.7 → 104.2 | 28.4 → 22.2 | 67.7 / 84.2 → 50.5 / 54.0 |
| loss1 | 3 | 2-5 → 2-4 | 158.3 → 154.4 | 32.2 → 27.1 | 56.4 / 72.6 → 52.0 / 67.8 |
| loss1 | 4 | 2-5 → 2-4 | 172.7 → 205.4 | 31.6 → 28.1 | 68.5 / 72.1 → 52.0 / 70.7 |
| loss5 | 2 | 2-6 → 2-4 | 232.9 → 256.4 | 29.6 → 28.0 | 68.2 / 101.6 → 67.1 / 67.7 |
| loss5 | 3 | 2-6 → 2-4 | 284.4 → 594.0 | 27.9 → 33.9 | 70.0 / 102.8 → 75.8 / 76.0 |
| loss5 | 4 | 2-5 → 2-4 | 424.0 → 466.2 | 36.5 → 35.8 | 79.8 / 82.4 → 69.5 / 70.9 |
| bad | 2 | 8-10 → 9 | 564.1 → 430.9 | 79.5 → 72.9 | 153.3 / 171.7 → 151.3 / 167.1 |
| bad | 3 | 8-10 → 8-10 | 711.8 → 622.9 | 118.4 → 112.6 | 157.6 / 173.1 → 153.4 / 168.9 |
| bad | 4 | 8-10 → 8-10 | 724.6 → 869.0 | 111.2 → 104.8 | 166.4 / 172.9 → 167.9 / 174.1 |
| awful | 2 | 16-19 → 16-19 | 738.1 → 746.2 | 224.9 → 202.5 | 306.8 / 339.4 → 311.3 / 328.8 |
| awful | 3 | 16-19 → 16-20 | 1170.2 → 1258.9 | 253.2 → 242.7 | 311.4 / 334.9 → 317.1 / 345.7 |
| awful | 4 | 16-19 → 16-19 | 1097.6 → 1324.5 | 274.0 → 299.1 | 319.1 / 340.3 → 318.3 / 338.5 |

What it shows:

- **Three and four players play at two players' delay.** A guest's report goes straight to every other copy, one link,
  as in a 2 player match, so the guests' delay and input to screen are the 2 player ones.
- **One late packet no longer raises the delay.** On a steady line the delay now stays at what the line needs: one frame
  on a LAN (17 ms from input to screen, no stalls), two at 30 ms, and at `loss1` 54 ms at p95 for 2 players (84 before),
  at `loss5` 68 (102 before). The late packet itself is a short stall instead, so with much loss or jitter the stalls
  grow a little (`loss5` at 3 players: 284 to 594 ms a minute, none longer than 34 ms).
- **A PC that hitches doesn't change it.** The table is from before the delay took more windows for a bigger raise (Input
  delay above). The same 39 matches with and without that, one after the other on a Windows PC: every delay within a
  frame, input to screen p95 108 ms on average (111 without). The PC was busier in the second half, so its stalls say
  nothing either way. With a guest that stops for 300 ms every 220 frames (30 a second, on `home`): 3 frames of delay
  instead of 9, input to screen 90 / 164 ms instead of 114 / 385.
- **Stalls stay under a second a minute**, below `awful`'s: a packet now and then later than the last ones were
  (jitter, a loss). The direct links don't add any.
- **A pair that can't link** (`emu.py --no-link 1-2`, the CI's `4p bad, 1-2 via the host`) plays through the host at
  the old delay (16-17 frames on `bad`, 285-290 ms at p95). Its first 1.5 s hitch (about 1 s of stall) until the guests
  say the link didn't open and the host raises both seats' delay to the way through it.

What rollback would hide of this lag, and what it would take: [netplay-rollback.md](netplay-rollback.md).
