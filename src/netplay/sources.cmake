# The netplay's sources, for a game's CMakeLists (docs/netplay.md, Online play's screen), so that a file added here builds in
# every game that moves its engine on:
#
#     include(${CMAKE_SOURCE_DIR}/lib/mario-party-engine/src/netplay/sources.cmake)
#     target_sources(<the game> PRIVATE ${MP_NETPLAY_SOURCES})
#
# MP_NETPLAY_CORE_SOURCES need no game (CMakeLists.txt beside this builds them alone, with the tests); the rest include
# recompui, librecomp and ultramodern.
set(MP_NETPLAY_CORE_SOURCES
    digest.cpp
    game_set.cpp
    lobby.cpp
    mailbox.cpp
    pads.cpp
    punch.cpp
    relaunch.cpp
    room_code.cpp
    room_open.cpp
    room_pages.cpp
    session.cpp
    sha256.cpp
    stun.cpp
    udp.cpp
    upnp.cpp
    webrtc.cpp
)
list(TRANSFORM MP_NETPLAY_CORE_SOURCES PREPEND ${CMAKE_CURRENT_LIST_DIR}/)
# The online screen's heading (art/online_play.png, drawn in art/online_play.svg) as a source file, so that a game has
# no file more to ship. Its path ends like the netplay's own, for what tells those by it.
set(MP_ONLINE_PLAY_CPP ${CMAKE_BINARY_DIR}/mario-party-engine/src/netplay/online_play_png.cpp)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/art/online_play.png)
file(READ ${CMAKE_CURRENT_LIST_DIR}/art/online_play.png MP_ONLINE_PLAY_BYTES HEX)
string(REGEX REPLACE "(..)" "0x\\1," MP_ONLINE_PLAY_BYTES "${MP_ONLINE_PLAY_BYTES}")
file(CONFIGURE OUTPUT ${MP_ONLINE_PLAY_CPP} CONTENT
"extern const unsigned char mp_online_play_png[] = {@MP_ONLINE_PLAY_BYTES@};
extern const unsigned int mp_online_play_png_size = sizeof(mp_online_play_png);
" @ONLY)
unset(MP_ONLINE_PLAY_BYTES)
set(MP_NETPLAY_SOURCES
    ${MP_NETPLAY_CORE_SOURCES}
    ${CMAKE_CURRENT_LIST_DIR}/engine_native.cpp
    ${CMAKE_CURRENT_LIST_DIR}/menu.cpp
    ${CMAKE_CURRENT_LIST_DIR}/online_look.cpp
    ${CMAKE_CURRENT_LIST_DIR}/online_screen.cpp
    ${MP_ONLINE_PLAY_CPP}
    ${CMAKE_CURRENT_LIST_DIR}/room_natives.cpp
    ${CMAKE_CURRENT_LIST_DIR}/room_overlay.cpp
)
