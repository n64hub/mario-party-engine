// Online play's room: who is in it, their ping, whether they are ready, whose controller each game port takes,
// the input delay and the save, before a match. It runs before the match's game starts, on the UDP socket
// the match then plays on: when the host starts the match, every copy hands its socket and a netplay::Config to a
// netplay::Session (netplay.h), which checks the games again, picks the delay and plays.
//
// Its own small protocol, beside the core's (whose packets it never reads):
//   every packet   u32 'MPLB', u8 version, u8 type, u16 0, u64 the room's key (another key: dropped)
//   HI     guest -> host, every 100 ms   its id (random, per join), a clock for the ping, its last ping, its name,
//                                         ready, its game set's size, the last COOKIE it got (0: none), and which
//                                         other guests' LINKs it heard in the last second (bits by seat)
//   COOKIE host -> a new guest           its id, and a cookie for the address its HI came from: a guest gets a seat
//                                         only once an HI says it back, so a seat (and its ROOM every 100 ms) is only
//                                         ever an address that answers, never one an HI made up
//   SET    guest -> host                 a piece of its game set (game_set.h), until the host has it all
//   ROOM   host -> each guest, 100 ms    its id, the clock back, the guest's seat, how much of its set the host has,
//                                         the players (seat, name, ping, ready, check), the ports, the delay, the
//                                         save, the other guests (seat, the addresses the host has for it, three at
//                                         most, and the secret of their pair), the pairs of guests that can't reach each other
//                                         straight, the lines saying what differs in that guest's game; and once the
//                                         host has started, GO with the match's seats (the room's, packed from 0)
//   LINK   guest -> guest, 100 ms        its pair's secret, its seat and the other's: the test of their own link, on
//                                         the socket the match plays on, so the room can say before the start which
//                                         two will have to send their pads through the host (more input delay).
//                                         Taken only from an address the host gave for that seat, with that pair's
//                                         secret and exactly that size; the host drops every LINK
//   BYE    either way                    leaves (a guest: its id), closes the room or removes a guest (the host: the
//                                         guest's id), with why. A guest whose game is older gets one in its own
//                                         version's words, telling it to update
// Every packet says the whole state, so a lost one costs nothing but its 100 ms. Nothing waits for an answer. A guest's
// id is its own and the host's alone: a packet from the host without it is dropped, and a seat answers only to it.
//
// From drwienerful's mario-party-netplay-handover (docs/netplay-ui.md, docs/netplay-lobby-v2.md: the room, its
// player list and the host's choices), Copyright (C) 2026 drwienerful, GPL-3.0-or-later. The protocol is new.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "game_set.h"
#include "netplay.h"
#include "udp.h"

namespace netplay {
class PortForward;
}

namespace netplay {

enum class Check : uint8_t { Waiting, Same, Different };

struct LobbyPlayer {
    int seat = 0;            // 0 is the host; seats stay as they were given until the match starts
    std::string name;
    uint32_t ping_ms = 0;    // to the host (0 for the host)
    bool ready = false;      // the host is always ready
    Check check = Check::Waiting;  // the game check against the host's (the host's own: Same)
    bool you = false;
};

enum class LobbyStage {
    Connecting,  // a guest: waiting for the host's first answer
    InRoom,
    Started,     // the match is starting: take_match()
    Closed,      // left, closed, removed or failed: why() says which, and why
};

struct LobbyView {
    LobbyStage stage = LobbyStage::Connecting;
    std::string why;         // Closed: a sentence for the player
    bool host = false;
    uint16_t port = 0;       // the host's: the UDP port it listens on
    std::vector<LobbyPlayer> players;  // by seat
    // Port p is "seat.controller" or "-": whose controller plays it (seat as in players).
    std::string ports[PORTS];
    int delay = 0;           // every player's least input delay, frames (0, Auto: the least that doesn't stall)
    bool new_save = false;   // false: every copy plays on the host's save; true: on a new one
    std::vector<std::string> differences;  // a guest: what differs in its game from the host's
    bool can_start = false;  // the host: every guest ready and the same game, every player on a port
    std::string not_yet;     // the host: why the match can't start yet
    // Pairs of guests (seats, the lower first) that couldn't reach each other straight in the room's first 2 s
    // together: in the match their pads go through the host, which costs them more input delay. Every player sees it.
    std::vector<std::pair<int, int>> via_host;
};

struct LobbyOptions {
    std::string name = "Player";
    GameSet set;             // this copy's game set (identity of the engine's netplay::Game)
    uint64_t key = 0;        // the room's key; the match's too
    int max_players = MAX_SEATS;
    uint32_t give_up_ms = 10000;  // nothing heard for this long: the other side is gone
    // A room code's (room_code.h): the host's punches to its guests, on the room's socket and thread. tick on every
    // pass (about every 10 ms); other gets each datagram that is not the room's.
    std::function<void(UdpSocket&)> tick;
    std::function<void(UdpSocket&, const uint8_t*, size_t, Addr from)> other;
    // The host's: where else the guest at this address was found to be (its other punched ways). A guest that joined
    // over IPv6 and one without it then still get a link of their own.
    std::function<std::vector<Addr>(Addr guest)> also_at;
};

class Lobby {
public:
    // Opens a room on `port` (0: any). Null, with why, when the port can't be opened.
    static std::unique_ptr<Lobby> host(uint16_t port, LobbyOptions options, std::string& why);
    // Joins the room at `host` (from `port`, 0: any).
    static std::unique_ptr<Lobby> join(Addr host, LobbyOptions options, std::string& why, uint16_t port = 0);
    // Over a socket someone else opened (a punched one).
    static std::unique_ptr<Lobby> host(UdpSocket socket, LobbyOptions options);
    static std::unique_ptr<Lobby> join(UdpSocket socket, Addr host, LobbyOptions options);
    ~Lobby();
    Lobby(const Lobby&) = delete;
    Lobby& operator=(const Lobby&) = delete;

    // The room as it is now; any thread.
    LobbyView view() const;

    // The host's choices.
    void set_port(int port, const std::string& who);  // "seat.controller" or "-"
    void set_delay(int frames);
    void set_new_save(bool on);
    void remove(int seat);
    bool start();  // false when it can't yet (view().not_yet)
    // A guest's.
    void set_ready(bool ready);
    // Leaves (a guest) or closes the room (the host); the others are told.
    void leave();

    // Once Started: the match's settings and its socket, for netplay::Session(game, config) and use_socket(socket,
    // drop) before connect(). drop eats what the room still sends (a guest that missed the start is told again).
    struct Match {
        Config config;
        UdpSocket socket;
        std::function<bool(UdpSocket&, const uint8_t*, size_t)> drop;
        bool new_save = false;
        // The host's, when the match starts again (Config::again): the save it goes on with. Else empty: its own save.
        std::vector<uint8_t> save;
        // The router's forward of the room's port (upnp.h), when UPnP opened it: kept until the match ends. The menu
        // puts it here; the room itself knows nothing of it.
        std::shared_ptr<PortForward> forward;
    };
    Match take_match();

    struct State;

private:
    explicit Lobby(std::shared_ptr<State> s);
    std::shared_ptr<State> s_;
};

// The key of a room joined by address:port, from the game's id: anyone with the address can join, so it is no secret;
// it only keeps other programs' packets, and other games', out. A room code's room has a secret key of its own.
uint64_t room_key(const std::string& game_id);

// Whether a datagram is the room's (a lobby packet).
bool lobby_packet(const uint8_t* p, size_t n);
// Whether it is an older game's, or an answer in an older game's version (a room's BYE that tells it to update).
bool older_lobby_packet(const uint8_t* p, size_t n);

}  // namespace netplay
