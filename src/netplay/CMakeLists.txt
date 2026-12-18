# Netplay's core on its own, with no game and no recomp runtime: the loopback test (two copies on one machine) that
# engine CI builds and runs on Windows and Linux. A game builds the same sources into itself (docs/netplay.md).
#
#   cmake -S src/netplay -B build/netplay -G Ninja && cmake --build build/netplay && build/netplay/netplay_loopback
cmake_minimum_required(VERSION 3.20)
project(netplay_core CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(netplay_core STATIC
    digest.cpp
    game_set.cpp
    lobby.cpp
    mailbox.cpp
    pads.cpp
    punch.cpp
    room_code.cpp
    session.cpp
    sha256.cpp
    stun.cpp
    udp.cpp
    upnp.cpp
)
target_include_directories(netplay_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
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

# UPnP against a stand-in router on 127.0.0.1 (upnp.h).
add_executable(netplay_upnp test/upnp.cpp)
target_link_libraries(netplay_upnp PRIVATE netplay_core)
add_test(NAME netplay_upnp COMMAND netplay_upnp)
