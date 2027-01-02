// Room codes: a room joined by a short code instead of an address, with nothing forwarded on either router. The code
// holds the room's secret; from it both sides find the room's mailbox (mailbox.h) and swap their hole punch lines
// through it (punch.h), and the room's key (lobby.h), which is the match's too.
//
//   host_by_code   opens the room's socket, asks STUN for its public address (gather), makes a secret and its code,
//                  puts its line in the mailbox and opens the room on that socket. While the room is open it reads
//                  each guest's line from the mailbox and probes that guest from the same socket (PunchHost), so a
//                  room of four is one socket on the host and one punch per guest.
//   join_by_code   reads the code, opens a socket of its own, gathers, puts its line in the mailbox, waits for the
//                  host's and punches to it (punch()); the punched socket joins the room. When the punch fails, why is
//                  PunchResult::why, which says to join by the host's address instead.
//
// A code is 12 characters in three groups of four, like K7PM-4XQ2-HT9C: 56 random bits (the secret) and a 4-bit check,
// so most typos are caught at once, from an alphabet without 0, O, 1 and I, which are easy to mix up read aloud. 56
// random bits can't be guessed through the mailbox (every guess a request to its server), but the topic's name is a hash
// of them: whoever has it can find the code offline, in weeks on one graphics card (docs/netplay.md, What the network
// can and can't do). The host's line also carries a random key the room's and the match's packets are sealed under
// (UdpSocket::seal, udp.h); it doesn't come from the code. The format follows drwienerful's
// room codes (mario-party-netplay-handover, roomcode.h, Copyright (C) 2026 drwienerful, GPL-3.0-or-later).
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include "lobby.h"
#include "punch.h"

namespace netplay {

constexpr size_t kRoomSecret = 7;
using RoomSecret = std::array<uint8_t, kRoomSecret>;

RoomSecret new_room_secret();
std::string room_code_text(const RoomSecret& secret);  // "XXXX-XXXX-XXXX"

enum class CodeRead { Ok, NotACode, Typo };
// Dashes, spaces, quotes and case don't matter.
CodeRead read_room_code(std::string_view text, RoomSecret& secret);
// What a CodeRead other than Ok means, for the player.
std::string code_read_why(CodeRead r, std::string_view text);

// The room's key (LobbyOptions::key), and so the match's.
uint64_t room_code_key(const RoomSecret& secret);

struct RoomCodeOptions {
    std::string mailbox;        // the mailbox's server (mailbox_server()); "" turns room codes off
    GatherOptions gather;       // its stun_servers: MPNET_STUN's, or punch.h's own
    PunchOptions punch;
    int host_line_ms = 15000;   // a guest: how long the host's line may take to come
};
// From the environment: MPNET_MAILBOX (mailbox.h), MPNET_STUN (comma-separated host:port, in place of punch.h's) and
// MPNET_IPV6 (0: no IPv6; an address of this PC's, for a test: that one).
RoomCodeOptions room_code_options();

// Null with why when it fails (each blocks for seconds: STUN, the mailbox, the punch).
std::unique_ptr<Lobby> host_by_code(LobbyOptions options, std::string& code, std::string& why,
                                    const RoomCodeOptions& opt = room_code_options());
std::unique_ptr<Lobby> join_by_code(const std::string& code, LobbyOptions options, std::string& why,
                                    const RoomCodeOptions& opt = room_code_options());

}  // namespace netplay
