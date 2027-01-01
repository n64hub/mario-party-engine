// Opening or joining a room on a thread of its own, for whichever Online shows it: the engine's screen (online_screen.h) or a
// game's own menus (room_pages.h). Each way takes seconds (a name lookup, STUN, the router, a room code's punch).
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "lobby.h"

namespace netplay {

struct OpenedRoom {
    std::unique_ptr<Lobby> lobby;          // null: why says why not
    std::string why;
    std::shared_ptr<PortForward> forward;  // host_on_port: the router's forward of the port, when UPnP opened it
    // host_on_port. The first two have this player's IP address in them: a page shows them only when asked to, as the
    // game may be on a stream.
    std::string address;                   // what the others type to join ("" when none was found)
    std::string where;                     // a line with every address players can join at ("" with none)
    std::string router;                    // a line on the port: what the router did, or what it must do
    std::string code;                      // a room code's host: the code
};

// "a.b.c.d:port" or "name:port" (a name is looked up).
bool parse_host(const std::string& text, Addr& out);

// Opens a room on `port`, asking the router (UPnP) and STUN while it does.
OpenedRoom host_on_port(uint16_t port, LobbyOptions options);
// Joins the room at "a.b.c.d:port".
OpenedRoom join_address(const std::string& address, LobbyOptions options);

// One opening at a time. A dropped one ends by itself, its room closed (a guest leaves it) as it comes.
class RoomOpener {
public:
    // Runs `open` on a thread of its own; one under way is dropped.
    void start(std::function<OpenedRoom()> open);
    bool working() const { return job != nullptr; }
    // Once, when the opening is over: what it gave.
    bool take(OpenedRoom& out);
    void drop() { job.reset(); }

private:
    struct Job;
    std::shared_ptr<Job> job;
};

}  // namespace netplay
