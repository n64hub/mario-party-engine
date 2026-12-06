// A report of a crash in a Windows build (crash_report.cpp says what it holds).

#pragma once

#include <filesystem>
#include <string_view>

namespace mp_crash_report {
    // From now on a crash writes its report into folder (a game passes its config folder), names the files in a box,
    // and ends the game. program names the game and its version in the report and the box. A game's main calls it
    // once, as early as it knows its config folder. Does nothing outside a Windows build.
    void install(const std::filesystem::path& folder, std::string_view program);
}
