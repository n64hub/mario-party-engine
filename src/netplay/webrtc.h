// Online play in a browser (Emscripten): a page can't send UDP, so there the room's socket (udp.h's UdpSocket) is a
// set of WebRTC data channels, one per other player, unordered and never resent, as a UDP datagram is. Each channel's
// datagrams come in from a stand-in address of its own (peer_addr), so the room and the match (lobby.h, netplay.h)
// work as they do on the desktop: sending to that address sends on that channel.
//
// A channel is made through the room's mailbox (mailbox.h) in place of the hole punch (punch.h): the guest posts its
// connection's offer, the host its answer, and the browser's ICE does the rest (STUN for the public address, the
// checks through both routers). room_code.cpp's host_by_code and join_by_code do this in a browser; nothing else
// changes. No address:port rooms, no UPnP: a page can't listen on a port.
//
// A stand-in address is 0.x.y.z (never a real one), so in a room of 3-4 the guests send each other no LINK and their
// pads go through the host (lobby.h), as with two guests that can't reach each other.
//
// RTCPeerConnection exists on the page's main thread only, so every call goes there (emscripten's proxying queue) and
// each datagram that comes in is handed to the socket from there; recv_from waits on the calling thread. The page
// must build with -pthread (every page does).
#pragma once

#ifdef __EMSCRIPTEN__

#include <string>
#include <vector>

#include "udp.h"

namespace netplay::rtc {

// MPNET_STUN's servers (host:port,...) as ICE URLs ("off": none, for pages on one machine), or the desktop's
// (punch.h): Google's and Cloudflare's.
std::vector<std::string> ice_servers();

// The guest's side: a connection toward the host on `sock` (open), with its channel. Its offer, once the browser has
// gathered its addresses (or gather_ms passed: what it has by then). False with why.
bool offer(const UdpSocket& sock, int& peer, std::string& sdp, std::string& why, int gather_ms = 3000);
// The host's answer to it.
bool take_answer(int peer, const std::string& sdp, std::string& why);

// The host's side: a connection that answers a guest's offer, and its answer. Datagrams from it come in on the socket
// whose native() is `sock` from peer_addr(peer) once its channel opens (the room's socket keeps its handle when it
// moves into the match).
bool answer(intptr_t sock, const std::string& offer_sdp, int& peer, std::string& sdp, std::string& why,
            int gather_ms = 3000);

// Waits up to timeout_ms for the channel to open: false with why when it failed or didn't in time.
bool wait_open(int peer, std::string& why, int timeout_ms);
// Closes one connection (a guest that never came).
void drop(int peer);

// Where `peer`'s datagrams come from on its socket, and where to send them.
Addr peer_addr(int peer);

}  // namespace netplay::rtc

namespace netplay {

// The page's program as the linker stamped it: the wasm's build_id section, a hash of its code and data, when the page
// links with -Wl,--build-id (docs/netplay.md, In a browser). Empty without one. For the game check: a page has no
// program file of its own to read.
std::vector<uint8_t> page_build_id();

}  // namespace netplay

#endif
