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
    places.cpp
    punch.cpp
    relaunch.cpp
    return_match.cpp
    room_code.cpp
    room_open.cpp
    room_pages.cpp
    seal.cpp
    session.cpp
    sha256.cpp
    stun.cpp
    udp.cpp
    upnp.cpp
    webrtc.cpp
)
list(TRANSFORM MP_NETPLAY_CORE_SOURCES PREPEND ${CMAKE_CURRENT_LIST_DIR}/)
# The online screen's pictures (art/<name>.png, drawn in art/<name>.svg) as a source file, so that a game has no file
# more to ship: each is mp_<name>_png. Its path ends like the netplay's own, for what tells those by it.
set(MP_ONLINE_PLAY_CPP ${CMAKE_BINARY_DIR}/mario-party-engine/src/netplay/online_play_png.cpp)
set(MP_ONLINE_PLAY_CODE "")
foreach(MP_ONLINE_PLAY_ART online_play star pencil)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        ${CMAKE_CURRENT_LIST_DIR}/art/${MP_ONLINE_PLAY_ART}.png)
    file(READ ${CMAKE_CURRENT_LIST_DIR}/art/${MP_ONLINE_PLAY_ART}.png MP_ONLINE_PLAY_BYTES HEX)
    string(REGEX REPLACE "(..)" "0x\\1," MP_ONLINE_PLAY_BYTES "${MP_ONLINE_PLAY_BYTES}")
    string(APPEND MP_ONLINE_PLAY_CODE
"extern const unsigned char mp_${MP_ONLINE_PLAY_ART}_png[] = {${MP_ONLINE_PLAY_BYTES}};
extern const unsigned int mp_${MP_ONLINE_PLAY_ART}_png_size = sizeof(mp_${MP_ONLINE_PLAY_ART}_png);
")
endforeach()
file(CONFIGURE OUTPUT ${MP_ONLINE_PLAY_CPP} CONTENT "@MP_ONLINE_PLAY_CODE@" @ONLY)
unset(MP_ONLINE_PLAY_BYTES)
unset(MP_ONLINE_PLAY_CODE)
unset(MP_ONLINE_PLAY_ART)
# The game's code, which two copies must share to play (game_code.cmake), made anew in every build, after the patches. A
# program made from more than its game's checkout names the rest in MP_GAME_CODE_MORE before this file is included.
set(MP_GAME_CODE_DIR ${CMAKE_BINARY_DIR}/mario-party-engine/src/netplay)
if (NOT PROJECT_NAME STREQUAL "netplay_core")
    set(MP_GAME_CODE_BUILT "")
    if (MP_PATCHES)
        set(MP_GAME_CODE_BUILT ${CMAKE_SOURCE_DIR}/patches/patches.bin)
    endif()
    add_custom_target(mp_game_code
        COMMAND ${CMAKE_COMMAND} "-DGAME=${CMAKE_SOURCE_DIR}" "-DOUT=${MP_GAME_CODE_DIR}"
            "-DBUILT=${MP_GAME_CODE_BUILT}" "-DMORE=${MP_GAME_CODE_MORE}" -P ${CMAKE_CURRENT_LIST_DIR}/game_code.cmake
        DEPENDS ${MP_GAME_CODE_BUILT}
        BYPRODUCTS ${MP_GAME_CODE_DIR}/game_code.cpp
        COMMENT "The game's code for online play" VERBATIM)
    set_source_files_properties(${MP_GAME_CODE_DIR}/game_code.cpp PROPERTIES GENERATED TRUE)
endif()
set(MP_NETPLAY_SOURCES
    ${MP_NETPLAY_CORE_SOURCES}
    ${CMAKE_CURRENT_LIST_DIR}/engine_native.cpp
    ${CMAKE_CURRENT_LIST_DIR}/menu.cpp
    ${CMAKE_CURRENT_LIST_DIR}/online_look.cpp
    ${CMAKE_CURRENT_LIST_DIR}/online_screen.cpp
    ${CMAKE_CURRENT_LIST_DIR}/../process_place.cpp
    ${MP_ONLINE_PLAY_CPP}
    ${MP_GAME_CODE_DIR}/game_code.cpp
    ${CMAKE_CURRENT_LIST_DIR}/room_natives.cpp
    ${CMAKE_CURRENT_LIST_DIR}/room_overlay.cpp
)
