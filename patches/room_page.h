#ifndef ROOM_PAGE_H
#define ROOM_PAGE_H

// Online in a game's own menus, for the game's patches: the pages of a room (src/netplay/room_pages.h) as a struct in the
// game's memory, and the natives that read them and take the player's presses (src/netplay/room_natives.cpp, which
// reads the struct's layout from here). The patches draw the page in their game's look:
//
//     if (mp_room_on()) ...                     the menu shows its Online
//     mp_room_open();                           the player chose it
//     each frame:
//         s32 is = mp_room_update();            ROOM_CLOSED: back to the menu; ROOM_STARTING: the match is about to
//                                               start the game over from its boot: draw on, take no more presses
//         if (page.version != mp_room_version()) mp_room_page(&page);      then draw it again
//         mp_room_press(ROOM_CHOOSE, id, 0);    ... ROOM_TURN, ROOM_BACK, ROOM_ENTRY_*
//
// Every text is printable ASCII (0x20 to 0x7E) and ends in a 0, whatever other players call themselves, so a game puts
// its own codes for those bytes. The natives are this PC's own, for a player with no match on: mp_room_on is 0 in one.

#define ROOM_LINES 12
#define ROOM_LINE 320 // the longest, why a room didn't open, is some 250
#define ROOM_CHOICES 12
#define ROOM_TEXT 48

typedef struct {
    s32 id;     // the same choice keeps its id when others come and go: keep the cursor on it
    u32 can;    // 0: shown, but choosing it does nothing now
    u32 turns;  // a setting: left and right turn it
    char text[ROOM_TEXT];
} RoomPageChoice;

typedef struct {
    u32 version;  // goes up whenever anything below changes
    u32 screen;   // goes up when it is another page: the cursor goes to the choice `at`
    s32 at;
    u32 typing;    // an entry (a room code or a name, a letter at a time) in place of choices
    s32 entry_at;  // the letter up and down turn
    s32 line_count;
    s32 choice_count;
    char title[ROOM_TEXT];
    char entry[ROOM_TEXT];
    char lines[ROOM_LINES][ROOM_LINE];
    RoomPageChoice choices[ROOM_CHOICES];
} RoomPage;

enum { ROOM_CLOSED, ROOM_OPEN, ROOM_STARTING };
enum {
    ROOM_CHOOSE,       // the choice id
    ROOM_TURN,         // the setting id, by
    ROOM_BACK,
    ROOM_ENTRY_TURN,   // the letter, by
    ROOM_ENTRY_NEXT,   // the next letter; past the last, done
    ROOM_ENTRY_ERASE,  // the last letter; with none left, back
    ROOM_ENTRY_DONE
};

#ifndef __cplusplus
u32 mp_room_on(void);
void mp_room_open(void);
s32 mp_room_update(void);
u32 mp_room_version(void);
void mp_room_page(RoomPage* page);
void mp_room_press(s32 what, s32 id, s32 by);
#endif

#endif
