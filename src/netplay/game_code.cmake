# The game's code (docs/netplay.md, The game check at connect): one SHA-256 of what a build of a game is made from, so that
# the Windows and the Linux build of one version have the same one, and a build with anything changed another. sources.cmake
# runs this in every build:
#
#   cmake -DGAME=<the game's checkout> -DOUT=<dir> [-DBUILT=<file>;...] [-DMORE=<file or folder>;...] -P game_code.cmake
#
# It covers the text of the sources a play depends on: the game's own (with the code recompiled from its ROM and the
# patches), the engine's, the runtime's, the menus' and the renderer's, as they stand in the checkout, the patches on them
# included. Libraries of others inside those (RT64's contrib/, thirdparty/) are left out. A line's end counts the same
# either way (LF, or CRLF as Git checks out on Windows). The game's CMakeLists.txt is left out too: it says how to build for a
# system, and a cross-build may write its own tools into it, as the Windows release's does. BUILT is what the build made that
# must be the same byte for byte (patches.bin), MORE what else a program is made from (Mario Party Trinity's own sources, and
# its guests' codes).
#
# OUT gets game_code.txt, the code, and game_code.cpp, which holds it in the program after the word MP_GAME_CODE, where
# tools/netplay/same_game_code.sh finds it. A file that would come out the same is left alone, so nothing builds again.
cmake_minimum_required(VERSION 3.20)

get_filename_component(engine "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(all "")      # a line for each file: its name and its own SHA-256
set(count 0)

function(add_text name file)
    file(READ "${file}" text)
    string(REPLACE "\r" "" text "${text}")
    string(SHA256 sum "${text}")
    string(APPEND all "${name} ${sum}\n")
    math(EXPR count "${count} + 1")
    set(all "${all}" PARENT_SCOPE)
    set(count ${count} PARENT_SCOPE)
endfunction()

# Every source under <folder>, by its path in it, after <name>. The order is the names', the same on every system.
function(add_folder name folder)
    file(GLOB_RECURSE files RELATIVE "${folder}" "${folder}/*")
    list(FILTER files INCLUDE REGEX "(\\.(c|cc|cpp|cxx|h|hh|hpp|inl|inc|ld|toml|cmake|hlsl|hlsli)|/Makefile|^Makefile|CMakeLists\\.txt)$")
    list(SORT files COMPARE STRING CASE SENSITIVE)
    foreach(file IN LISTS files)
        add_text("${name}/${file}" "${folder}/${file}")
    endforeach()
    set(all "${all}" PARENT_SCOPE)
    set(count ${count} PARENT_SCOPE)
endfunction()

foreach(must "${GAME}/src" "${GAME}/CMakeLists.txt" "${engine}/src")
    if (NOT EXISTS "${must}")
        message(FATAL_ERROR "game_code.cmake: no ${must}")
    endif()
endforeach()
foreach(folder src include patches syms RecompiledFuncs)
    add_folder(game/${folder} "${GAME}/${folder}")
endforeach()
file(GLOB files RELATIVE "${GAME}" "${GAME}/*.toml")
list(SORT files COMPARE STRING CASE SENSITIVE)
foreach(file IN LISTS files)
    add_text("game/${file}" "${GAME}/${file}")
endforeach()
foreach(folder src patches)
    add_folder(engine/${folder} "${engine}/${folder}")
endforeach()
foreach(folder librecomp ultramodern N64Recomp/include N64Recomp/src N64Recomp/RSPRecomp)
    add_folder(runtime/${folder} "${GAME}/lib/N64ModernRuntime/${folder}")
endforeach()
foreach(folder recompinput recompui)
    foreach(part include src)
        add_folder(menus/${folder}/${part} "${GAME}/lib/RecompFrontend/${folder}/${part}")
    endforeach()
endforeach()
file(GLOB parts RELATIVE "${GAME}/lib/rt64/src" "${GAME}/lib/rt64/src/*")
list(REMOVE_ITEM parts contrib)
list(SORT parts COMPARE STRING CASE SENSITIVE)
foreach(part IN LISTS parts)
    if (IS_DIRECTORY "${GAME}/lib/rt64/src/${part}")
        add_folder(renderer/${part} "${GAME}/lib/rt64/src/${part}")
    endif()
endforeach()
foreach(more IN LISTS MORE)
    if (IS_DIRECTORY "${more}")
        get_filename_component(name "${more}" NAME)
        add_folder(more/${name} "${more}")
    else()
        get_filename_component(name "${more}" NAME)
        add_text("more/${name}" "${more}")   # one that is not there ends the build
    endif()
endforeach()
foreach(built IN LISTS BUILT)
    file(SHA256 "${built}" sum)
    get_filename_component(name "${built}" NAME)
    string(APPEND all "built/${name} ${sum}\n")
endforeach()

string(SHA256 code "${all}")
file(CONFIGURE OUTPUT "${OUT}/game_code_files.txt" CONTENT "${all}" @ONLY)   # what two codes that differ differ by
file(CONFIGURE OUTPUT "${OUT}/game_code.txt" CONTENT "${code}\n" @ONLY)
file(CONFIGURE OUTPUT "${OUT}/game_code.cpp" CONTENT "// Written by src/netplay/game_code.cmake, from ${count} sources.
extern const char mp_game_code[];
const char mp_game_code[] = \"MP_GAME_CODE:${code}\";
" @ONLY)
