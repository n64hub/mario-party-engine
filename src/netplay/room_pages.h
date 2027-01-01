// Online play's pages: a room hosted or joined, by its code or by address and port, the room with its players, the
// host's settings, Start. Text, a list of choices and what a press does, with no drawing in them, so that they can be
// tested alone (test/room_pages.cpp). The engine draws them for every game (online_screen.h) over the game or, before it
// is started, over the launcher; a game's patches can show them too (room_natives.cpp).
//
//     netplay::RoomPages& r = mp_netplay_menu::game_pages();   // menu.h: this game's, with its room codes and name
//     r.open();
//     each frame:
//         if (r.update() != RoomPages::State::Open) ...        // Closed: the player left Online; Started: take_match
//         const netplay::RoomPage& p = r.page();               // redraw when p.version changed
//         r.choose(id) / r.turn(id, by) / r.back()             // a page with choices
//         r.entry_put(c) / r.entry_erase() / r.entry_done()    // one with an entry (a code, a name, an address, a port)
//         r.type(id, c) / r.paste(id)                      // a letter, or the clipboard's text, on a choice that is a field
//
// Text is ASCII, each line a sentence or a short one for a list; what draws it wraps what is too long.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "lobby.h"
#include "room_open.h"

namespace netplay {

// What a page is of, for how it is laid out.
enum class PageKind { Home, Opening, Entry, Room, Settings, Remove, Leave };

// What choosing it does to the page: Go is the one the page is for (Start, Ready), Back the way out of it.
enum class PageRole { Plain, Go, Back };

struct PageChoice {
    int id = 0;        // the same choice keeps its id when others come and go (a player joins): keep the cursor on it
    std::string text;
    std::string value = {};  // what a setting is now
    std::string help = {};   // a line about it, for while the cursor is on it
    bool can = true;     // false: shown, but choosing it does nothing now
    bool turns = false;  // a setting: left and right change it too (turn)
    bool field = false;  // something typed: `value` is it as it stands ("" for nothing yet), choosing it opens its entry
    PageRole role = PageRole::Plain;

    bool operator==(const PageChoice&) const = default;
};

// One of the game's four controller ports, in the room.
struct PagePort {
    enum class Mood { Empty, Wait, Good, Bad };
    std::string name;   // whose controller plays it; empty: nobody's
    std::string state;  // "Host", "Ready", "Not ready", ...
    std::string ping;   // "23 ms"; empty for the host
    bool you = false;
    Mood mood = Mood::Empty;

    bool operator==(const PagePort&) const = default;
};

struct RoomPage {
    PageKind kind = PageKind::Home;
    uint32_t version = 0;  // goes up whenever anything below changes
    uint32_t screen = 0;   // goes up when it is another page: the cursor goes to the choice `at`
    std::string title;
    bool trouble = false;             // the last of `lines` says what went wrong (an entry's: its one)
    std::vector<std::string> lines;
    std::vector<PageChoice> choices;  // empty: nothing to choose yet, or an entry
    int at = 0;                       // the id of the choice the cursor starts on

    // A room.
    std::string code;                  // its host's, to give to the others
    std::vector<std::string> players;  // a line for each
    std::vector<PagePort> ports;       // PORTS of them

    // An entry: `entry` as typed so far, the letter at `entry_at` (its last, -1 with none) the one up and down turn.
    bool typing = false;
    std::string entry;
    int entry_at = -1;
    size_t entry_max = 0;
    std::string letters;       // what it can have in it
    int columns = 0;           // the letters in rows of this many
    bool pastes = false;       // the clipboard's text can go in it
    std::string done;          // what ending it does: "Join", "OK"
};

struct RoomPagesSetup {
    std::function<LobbyOptions()> options;  // the name is the pages' own
    std::function<OpenedRoom(LobbyOptions options)> host;
    std::function<OpenedRoom(const std::string& code, LobbyOptions options)> join;
    std::function<std::string()> name;  // as saved between runs
    std::function<void(const std::string&)> save_name;
    std::function<std::string()> pasted;             // the clipboard's text (may be null)
    std::function<void(const std::string&)> copied;  // puts a hosted room's code or address there (may be null)

    // A room by address and port, for where room codes don't get through; no `host` (a web page): no such choices.
    struct ByAddress {
        std::function<OpenedRoom(uint16_t port, LobbyOptions options)> host;
        std::function<OpenedRoom(const std::string& address, LobbyOptions options)> join;
        std::function<std::string()> port, address;  // as saved between runs
        std::function<void(const std::string&)> save_port, save_address;
    } by_address;
};

class RoomPages {
public:
    enum class State { Closed, Open, Started };
    // The choices' ids, for what lays a page out by them (the first page: online_screen.cpp).
    enum Id : int { HOST = 1, JOIN, CODE, NAME, CLOSE, CANCEL, START, READY, SETTINGS, LEAVE, STAY, BACK, REMOVE, DELAY,
                    SAVE, HOST_PORT, PORT_NUMBER, ADDRESS, JOIN_ADDRESS, SHOW_ADDRESS, PORT = 100, PLAYER = 200 };
    static constexpr int WAY_OUT = 30000;  // back(), as an id no choice has: for a way out drawn beside an entry

    explicit RoomPages(RoomPagesSetup setup) : with(std::move(setup)) {}

    // Shows the first page (with why, a line for the player, when something went wrong before it).
    void open(const std::string& why = "");
    State update();
    const RoomPage& page() const { return shown; }

    void choose(int id);
    void turn(int id, int by);
    void type(int id, char c);  // on a field of the first page: its entry, with this in it instead of what was there
    void paste(int id);         // the same with the clipboard's text, for one that takes it
    void back();

    void entry_turn(int by);
    void entry_next();   // the next letter; past the last one, done
    void entry_put(char c);  // a letter typed or picked; one the entry can't have in it is passed over
    void entry_paste();      // the clipboard's text
    void entry_erase();  // the last letter; with none left, back
    void entry_done();

    // Once Started: the match, its forward with it. The pages are Closed after.
    Lobby::Match take_match();

private:
    enum class At { Home, Opening, EnterCode, EnterName, EnterPort, EnterAddress, Room, Settings, Remove, Leave };

    void go(At where);
    void home(const std::string& why);
    void open_room(bool host, std::function<OpenedRoom(LobbyOptions)> open);
    void enter(At what, const std::string& with);
    bool enter_field(int id);
    bool entering() const;
    void host_port();
    void join_address(const std::string& to);
    void join_code(const std::string& letters);
    void refuse(At entry, const std::string& text, const std::string& reason);
    void leave_room();
    RoomPage build() const;
    void build_home(RoomPage& p) const;
    void build_entry(RoomPage& p) const;
    void build_room(RoomPage& p) const;
    void build_settings(RoomPage& p) const;
    std::vector<std::string> port_options() const;
    const std::string& alphabet() const;
    size_t entry_max() const;
    bool ready() const;

    RoomPagesSetup with;
    State state = State::Closed;
    At at = At::Home;
    uint32_t screens = 0;
    RoomPage shown;
    std::string why;       // the home page's or the entry's line
    int last = HOST;       // the home page's choice last chosen: the cursor is on it again after what it opened
    std::string name;
    std::string port;       // to host on, and the address to join, as last typed
    std::string address;
    std::string typed;
    std::string tried;      // the code last typed, until its room opened
    RoomOpener opener;
    bool hosting = false;  // what is being opened
    std::unique_ptr<Lobby> lobby;
    std::string code;
    // A room hosted by address: OpenedRoom's. An IP address is on a page only once its player asks for it.
    std::string own_address, where, router;
    bool address_shown = false;
    std::shared_ptr<PortForward> forward;
    LobbyView view;
    int64_t pings_at = 0;  // when the pings shown were taken: they change ten times a second, the page once
};

}  // namespace netplay
