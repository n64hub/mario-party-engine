// A STUN client, the Binding request alone (RFC 5389 §6-7, §15.1-15.2): it asks a STUN server which public address and
// port a socket's datagrams leave a router from. The hole punch (punch.h) uses it; nothing else of STUN (no
// authentication, no TURN) is needed for that. Written from the RFC for the engine's netplay.

#pragma once

#include "udp.h"

#include <cstddef>
#include <cstdint>

namespace netplay {

constexpr uint32_t kStunMagicCookie = 0x2112A442;
constexpr size_t kStunHeaderSize = 20;

// A Binding request with this 96-bit transaction id: 20 bytes into `out`.
void stun_binding_request(uint8_t out[kStunHeaderSize], const uint8_t txn[12]);

// Whether these bytes can be a STUN message (top two bits 0, the magic cookie, a length that fits): what tells one
// apart from the punch's own datagrams on the same socket.
bool stun_looks_like(const uint8_t* p, size_t n);

// A Binding success response to transaction `txn`: the address in its XOR-MAPPED-ADDRESS (or MAPPED-ADDRESS, from a
// server of RFC 3489's day). False for anything else, IPv6 answers included.
bool stun_parse_binding_response(const uint8_t* p, size_t n, const uint8_t txn[12], Addr& mapped);

// Asks `server` from `sock`, resending as RFC 5389 §7.2.1 does (from 250 ms, doubling) until timeout_ms. Datagrams
// that are not the answer are dropped, so ask before the socket carries anything else.
bool stun_query(UdpSocket& sock, Addr server, Addr& mapped, int timeout_ms);

// 12 random bytes for a transaction id (or anything else that must not be guessed).
void random_bytes(uint8_t* out, size_t n);

} // namespace netplay
