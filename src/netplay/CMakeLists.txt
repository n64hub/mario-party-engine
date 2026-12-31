# Netplay's core on its own, with no game and no recomp runtime: the loopback test (two copies on one machine) that
# engine CI builds and runs on Windows and Linux. A game builds the same sources into itself (docs/netplay.md).
#
#   cmake -S src/netplay -B build/netplay -G Ninja && cmake --build build/netplay && build/netplay/netplay_loopback
cmake_minimum_required(VERSION 3.20)
project(netplay_core CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(${CMAKE_CURRENT_LIST_DIR}/sources.cmake)
add_library(netplay_core STATIC ${MP_NETPLAY_CORE_SOURCES})
target_include_directories(netplay_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
if (EMSCRIPTEN)
    # A page (webrtc.h): the room's socket is WebRTC, the mailbox XMLHttpRequest, nothing to link. Its one test is a
    # page: a host and guests by room code over real data channels, in headless Chrome (tools/netplay/test_web_link.py).
    #
    #   emcmake cmake -S src/netplay -B build/netplay-web -G Ninja && cmake --build build/netplay-web
    #   python -I tools/netplay/test_web_link.py build/netplay-web
    target_compile_options(netplay_core PUBLIC -pthread)
    target_link_options(netplay_core PUBLIC -pthread)
    target_compile_options(netplay_core PRIVATE -Wall -Wextra)
    add_executable(netplay_web_link test/web_link.cpp)
    target_link_libraries(netplay_web_link PRIVATE netplay_core)
    # as a game's page runs: main() on a thread of its own, the page's thread free for the connections
    target_link_options(netplay_web_link PRIVATE -sPROXY_TO_PTHREAD -sPTHREAD_POOL_SIZE=24 -sALLOW_MEMORY_GROWTH
                        -sINITIAL_MEMORY=64MB -sEXIT_RUNTIME=0 -Wl,--build-id)
    set_target_properties(netplay_web_link PROPERTIES SUFFIX ".html")
    return()
endif()
if (WIN32)
    target_link_libraries(netplay_core PUBLIC ws2_32 winhttp)
else()
    target_link_libraries(netplay_core PUBLIC ${CMAKE_DL_LIBS})  # libcurl, loaded for the mailbox (mailbox.h)
endif()
find_package(Threads REQUIRED)
target_link_libraries(netplay_core PUBLIC Threads::Threads)
if (MSVC)
    target_compile_options(netplay_core PRIVATE /W4)
    target_compile_definitions(netplay_core PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(netplay_core PRIVATE -Wall -Wextra)
endif()

add_executable(netplay_loopback test/loopback.cpp)
target_link_libraries(netplay_loopback PRIVATE netplay_core)

# One emulated player: the core and a made-up game, paced like a game, fed pads (MPNET_PADS). tools/netplay/emu.py
# starts several over its network emulator and reports sync and lag.
add_executable(netplay_emu test/emu_player.cpp)
target_link_libraries(netplay_emu PRIVATE netplay_core)
if (WIN32)
    target_link_libraries(netplay_emu PRIVATE winmm)
endif()

enable_testing()
add_test(NAME netplay_loopback COMMAND netplay_loopback)

add_executable(netplay_lobby test/lobby.cpp)
target_link_libraries(netplay_lobby PRIVATE netplay_core)
add_test(NAME netplay_lobby COMMAND netplay_lobby)

# Room codes and the mailbox's sealing, with no network (tools/netplay/test_room_code.py runs them between processes).
add_executable(netplay_room_code test/room_code.cpp)
target_link_libraries(netplay_room_code PRIVATE netplay_core)
add_test(NAME netplay_room_code COMMAND netplay_room_code)

# The hole punch's lines, addresses and probes, and a punch between two sockets here (tools/netplay/test_punch.sh runs
# the same program behind emulated routers).
add_executable(netplay_punch ../../tools/netplay/punch_cli.cpp)
target_link_libraries(netplay_punch PRIVATE netplay_core)
target_include_directories(netplay_punch PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
add_test(NAME netplay_punch COMMAND netplay_punch selftest)

# Online's pages in a game's own menus: two players' presses, over real rooms on this machine.
add_executable(netplay_room_pages test/room_pages.cpp)
target_link_libraries(netplay_room_pages PRIVATE netplay_core)
add_test(NAME netplay_room_pages COMMAND netplay_room_pages)

# UPnP against a stand-in router on 127.0.0.1 (upnp.h).
add_executable(netplay_upnp test/upnp.cpp)
target_link_libraries(netplay_upnp PRIVATE netplay_core)
add_test(NAME netplay_upnp COMMAND netplay_upnp)

# A match handed to a new copy of the program (relaunch.h): its text and taking it up (test_room_code.py plays one).
add_executable(netplay_relaunch test/relaunch.cpp)
target_link_libraries(netplay_relaunch PRIVATE netplay_core)
add_test(NAME netplay_relaunch COMMAND netplay_relaunch)

# Math that gives the same bits on every PC (../same_math.h), for what a program makes and the game reads.
add_executable(netplay_same_math test/same_math.cpp)
target_compile_features(netplay_same_math PRIVATE cxx_std_20)
add_test(NAME netplay_same_math COMMAND netplay_same_math)

# The code two copies of a game must share to play (game_code.cmake), on a made-up game.
add_test(NAME netplay_game_code COMMAND ${CMAKE_COMMAND} -DDIR=${CMAKE_CURRENT_BINARY_DIR}/game_code
    -P ${CMAKE_CURRENT_SOURCE_DIR}/test/game_code.cmake)
