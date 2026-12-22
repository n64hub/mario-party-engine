# The rollback proof (src/netplay/rollback_proof.h), a test mode in a game's desktop build on Linux x86-64, off by
# default. A game's CMakeLists.txt, after its program's sources are set:
#
#   option(MP_ROLLBACK_PROOF "Build the rollback proof (a test: docs/netplay-rollback.md)" OFF)
#   if (MP_ROLLBACK_PROOF)
#       include(${CMAKE_SOURCE_DIR}/lib/mario-party-engine/cmake/rollback_proof.cmake)
#       mp_rollback_proof(MarioParty3Recompiled)
#   endif()
#
# It builds the processes as coroutines (src/process_coroutines.cpp) in place of the threads (src/process_threads.cpp),
# and has the linker send the runtime's calls below through src/netplay/rollback_proof.cpp, whose __wrap_ functions
# they are.
function(mp_rollback_proof target)
    set(engine ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/..)
    get_target_property(sources ${target} SOURCES)
    list(FILTER sources EXCLUDE REGEX "/process_threads\.cpp$")
    set_target_properties(${target} PROPERTIES SOURCES "${sources}")
    target_sources(${target} PRIVATE ${engine}/src/process_coroutines.cpp ${engine}/src/netplay/rollback_proof.cpp)
    target_compile_definitions(${target} PRIVATE MP_ROLLBACK_PROOF)
    foreach (name
            osRecvMesg_recomp osSendMesg_recomp osJamMesg_recomp osEPiStartDma_recomp osPiStartDma_recomp
            osGetCount_recomp osGetTime_recomp
            osViBlack_recomp osViSwapBuffer_recomp osViSetMode_recomp osViSetSpecialFeatures_recomp
            osViRepeatLine_recomp osViSetXScale_recomp osViSetYScale_recomp
            osCreateThread_recomp osStartThread_recomp osStopThread_recomp osDestroyThread_recomp
            osSetThreadPri_recomp osSetEventMesg_recomp osViSetEvent_recomp osSetTimer_recomp osStopTimer_recomp
            recomp_load_overlays osSpTaskStartGo_recomp
            # ultramodern::extensions::on_displaylist_completed and ultramodern::rsp::run_task
            _ZN11ultramodern10extensions24on_displaylist_completedEi _ZN11ultramodern3rsp8run_taskEPhPK6OSTask)
        target_link_options(${target} PRIVATE "LINKER:--wrap=${name}")
    endforeach()
endfunction()
