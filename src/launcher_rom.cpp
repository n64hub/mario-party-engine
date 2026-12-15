// A ROM given on the command line, for a launcher that keeps the player's ROM and starts the game (a game's
// recomplauncher.json passes it as --rom={input:game}). Without it the player picks the ROM a second time, in the
// game's own launcher menu (Select ROM), after picking it in the launcher.
//
// The ROM is taken by the runtime's recomp::select_rom, the call Select ROM makes: it reads the file, puts a byteswapped
// copy (.v64, .n64) in order, checks its SHA-1 against the game's and stores it in the config folder, where the menu
// finds it and offers Start Game. A file that fails is not stored, and the menu asks for a ROM as before. It is taken
// on every start, not only the first: the runtime deletes a stored ROM whose hash no longer matches, and a launcher
// passes the copy it checked, so the game plays from that one. It costs reading and writing the ROM once a start, a
// few tens of milliseconds for a 32 MiB one.
//
// On Windows the path is read from the wide command line (CommandLineToArgvW), not argv: argv holds the ANSI code
// page's characters, and a path through a folder named in another script (a user's own name) would not open.

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "librecomp/game.hpp"
#include "launcher_rom.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#pragma comment(lib, "shell32.lib") // CommandLineToArgvW, which a game links already for SDL
#endif

namespace {
    // The path after --rom= or --rom, from the program's arguments (on Windows its wide command line).
    std::optional<std::filesystem::path> rom_argument(int argc, char** argv) {
        std::vector<std::filesystem::path> args;
#ifdef _WIN32
        (void)argc;
        (void)argv;
        int count = 0;
        LPWSTR* wide = CommandLineToArgvW(GetCommandLineW(), &count);
        if (wide == nullptr) {
            return std::nullopt;
        }
        for (int i = 0; i < count; i++) {
            args.emplace_back(wide[i]);
        }
        LocalFree(wide);
#else
        for (int i = 0; i < argc; i++) {
            args.emplace_back(argv[i]);
        }
#endif
        const std::u8string flag = u8"--rom";
        const std::u8string flag_eq = u8"--rom=";
        for (size_t i = 1; i < args.size(); i++) {
            std::u8string arg = args[i].u8string();
            if (arg.starts_with(flag_eq) && arg.size() > flag_eq.size()) {
                return std::filesystem::path{ arg.substr(flag_eq.size()) };
            }
            if (arg == flag && i + 1 < args.size()) {
                return args[i + 1];
            }
        }
        return std::nullopt;
    }

    const char* reason(recomp::RomValidationError error) {
        switch (error) {
            case recomp::RomValidationError::FailedToOpen: return "the file could not be read";
            case recomp::RomValidationError::NotARom: return "it is not an N64 ROM";
            case recomp::RomValidationError::IncorrectRom: return "it is another game's ROM";
            case recomp::RomValidationError::NotYet: return "this game's ROM is not supported yet";
            case recomp::RomValidationError::IncorrectVersion: return "it is another version of the game";
            default: return "it could not be taken";
        }
    }
}

void mp_launcher_rom::import(int argc, char** argv, const std::u8string& game_id) {
    std::optional<std::filesystem::path> rom = rom_argument(argc, argv);
    if (!rom) {
        return;
    }
    recomp::RomValidationError error = recomp::select_rom(*rom, game_id);
    if (error != recomp::RomValidationError::Good) {
        fprintf(stderr, "--rom: %s is not used: %s\n", reinterpret_cast<const char*>(rom->u8string().c_str()), reason(error));
    }
}
