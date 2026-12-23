# The netplay's sources, for a game's CMakeLists (docs/netplay.md, The Online menu), so that a file added here builds in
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
    room_screen.cpp
    session.cpp
    sha256.cpp
    stun.cpp
    udp.cpp
    upnp.cpp
    webrtc.cpp
)
list(TRANSFORM MP_NETPLAY_CORE_SOURCES PREPEND ${CMAKE_CURRENT_LIST_DIR}/)
set(MP_NETPLAY_SOURCES
    ${MP_NETPLAY_CORE_SOURCES}
    ${CMAKE_CURRENT_LIST_DIR}/engine_native.cpp
    ${CMAKE_CURRENT_LIST_DIR}/menu.cpp
    ${CMAKE_CURRENT_LIST_DIR}/room_natives.cpp
    ${CMAKE_CURRENT_LIST_DIR}/room_overlay.cpp
)
