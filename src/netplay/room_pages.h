// Online inside a game's own menus: the pages of a room (host or join by room code, the room with its players, the
// host's settings, Start) as lines of text and a list of choices, with no drawing in them. A game shows each page in
// its own menu's look and hands the player's presses in, so the pages, their wording and what a press does are the
// same in every game, and the same room (lobby.h) as the start menu's Online (menu.h) opens.
//
//     netplay::RoomPages& r = mp_netplay_menu::game_pages();   // menu.h: this game's, with its room codes and name
//     r.open();
//     each frame:
//         if (r.update() != RoomPages::State::Open) ...        // Closed: the player left Online; Started: take_match
//         const netplay::RoomPage& p = r.page();               // redraw when p.version changed
//         r.choose(id) / r.turn(id, by) / r.back()             // a page with choices
//         r.entry_turn(by) / r.entry_next() / r.entry_erase()  // one with an entry (a code or a name, by controller)
//
// Text is ASCII, each line a sentence or a short one for a list; the game wraps what is too long for its window. Only
// room codes are here: a room by address and port is the start menu's.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "lobby.h"
#include "room_open.h"

namespace netplay {

struct PageChoice {
    int id = 0;        // the same choice keeps its id when others come and go (a player joins): keep the cursor on it
    std::string text;
    bool can = true;   // false: shown, but choosing it does nothing now
    bool turns = false;  // a setting: left and right change it too (turn)

    bool operator==(const PageChoice&) const = default;
};

struct RoomPage {
    uint32_t version = 0;  // goes up whenever anything below changes
    uint32_t screen = 0;   // goes up when it is another page: the cursor goes to the choice `at`
    std::string title;
    std::vector<std::string> lines;
    std::vector<PageChoice> choices;  // empty: nothing to choose yet, or an entry
    int at = 0;                       // the id of the choice the cursor starts on

    // An entry: `entry` as typed so far, the letter at `entry_at` (its last) the one up and down turn.
    bool typing = false;
    std::string entry;
    int entry_at = 0;
};

struct RoomPagesSetup {
    std::function<LobbyOptions()> options;  // the name is the pages' own
    std::function<OpenedRoom(LobbyOptions options)> host;
    std::function<OpenedRoom(const std::string& code, LobbyOptions options)> join;
    std::function<std::string()> name;  // as saved between runs
    std::function<void(const std::string&)> save_name;
    std::function<std::string()> pasted;             // the clipboard's text (may be null)
    std::function<void(const std::string&)> copied;  // puts a hosted room's code there (may be null)
};

class RoomPages {
public:
    enum class State { Closed, Open, Started };

    explicit RoomPages(RoomPagesSetup setup) : with(std::move(setup)) {}

    // Shows the first page (with why, a line for the player, when something went wrong before it).
    void open(const std::string& why = "");
    State update();
    const RoomPage& page() const { return shown; }

    void choose(int id);
    void turn(int id, int by);
    void back();

    void entry_turn(int by);
    void entry_next();   // the next letter; past the last one, done
    void entry_erase();  // the last letter; with none left, back
    void entry_done();

    // Once Started: the match, its forward with it. The pages are Closed after.
    Lobby::Match take_match();

private:
    enum class At { Home, Opening, EnterCode, EnterName, Room, Settings, Remove, Leave };

    void go(At where);
    void home(const std::string& why);
    void open_room(bool host, const std::string& code);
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
    std::string name;
    std::string typed;
    RoomOpener opener;
    bool hosting = false;  // what is being opened
    std::unique_ptr<Lobby> lobby;
    std::string code;
    std::shared_ptr<PortForward> forward;
    LobbyView view;
    int64_t pings_at = 0;  // when the pings shown were taken: they change ten times a second, the page once
};

}  // namespace netplay
