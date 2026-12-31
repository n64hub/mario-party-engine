// A match started by a room the player opened inside the running game (a game's own Online, in its own menus): every
// copy starts the game again into the match, as a match from a launcher's room does (menu.h), so that every copy
// plays it from power-on. The runtime can't reset a running game, so the program starts itself again: hand_over()
// starts a new copy of this program with the match in its environment and returns, and the caller quits;
// take_handed_match() in the new copy, before its first frame, takes the match up on the same UDP port.
//
// The port is what keeps the match's connections: the others send to this copy's address and port (a router's mapping
// for it, from a hole punch or UPnP, stays while packets flow and for tens of seconds after), so the new copy binds the
// same local port and is the same address to them. In between, nobody listens on it for a few seconds; the others'
// connect() waits for it (Config::give_up_ms, three times over before the first frames).
//
//   The same for the socket's IPv6 half, on its own address and port.
//
//   MPNET_MATCH   "mpm1" and the match's settings as key=value words (match_text): what a room's take_match() gave
//                 and the game's settings can't give again. The test settings (MPNET_LOG, MPNET_RECORD, ...) come
//                 from the environment, which the new copy inherits, as a room's match takes them
//                 (test_settings_from_env). Read once and removed, so a copy that hands over again starts clean.
//
// The room's key (a room code's secret one) is in the environment of a process of the same user, and nowhere else.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "lobby.h"

namespace netplay {

// The match's settings as one line, and back. parse_match_text is false, with why, on anything it doesn't know.
struct HandedMatch {
    Config config;
    uint16_t port = 0;     // the room's local UDP port, bound again by the new copy
    Addr ip6;              // and its IPv6 half's address (udp.h, open6), when it has one
    bool new_save = false;
    bool forwarded = false;  // UPnP forwarded the port: the new copy asks the router again (upnp.h)
};
std::string match_text(const HandedMatch& m);
bool parse_match_text(const std::string& text, HandedMatch& out, std::string& why);

// Hands a started match to a new copy of this program: its own executable, started with `args` (a game's "--game
// <id>"), this process's environment and MPNET_MATCH, and its standard output and error. A host first answers the
// room's late packets for linger_ms (a guest that missed the start is told again), then closes the socket; a UPnP
// forward is kept for the new copy. False, with why, when the new copy couldn't be started (a page never can): the
// match is lost then, its socket closed. child gets the new copy's process (wait_child), when asked for.
bool hand_over(Lobby::Match match, const std::vector<std::string>& args, std::string& why, int64_t* child = nullptr,
               int linger_ms = 1000);
// Waits for a copy hand_over started to end: its exit code (-1 when it can't tell).
int wait_child(int64_t child);

// In the new copy: the match MPNET_MATCH holds, on its port bound again (waiting up to wait_ms for the old copy to let
// it go). False with an empty why when there is none; false with why when there is one that can't be taken up (the
// variable is removed either way). Before the game's first frame.
bool take_handed_match(Lobby::Match& out, std::string& why, int wait_ms = 10000);
// Whether there is one it could take.
bool match_handed();

// What the room and the punch still send (a late probe, a guest's HI), which is no longer anyone's once the room has
// gone: a match's drop (Lobby::Match).
bool late_packet(UdpSocket&, const uint8_t* p, size_t n);
// The match `h` describes, on its port, waiting up to wait_ms for whoever has it to let go of it.
bool open_match(const HandedMatch& h, Lobby::Match& out, std::string& why, int wait_ms);

}  // namespace netplay
