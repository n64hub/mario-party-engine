#include "patches.h"
#include "engine_names.h"

// The sound's end at a scene change. The game's sound thread makes each retrace's samples as an RSP task, which the
// scheduler's audio thread runs, and waits on a queue of its own (SOUND_DONE) for the scheduler to say it is done. At a
// scene change the game destroys that thread wherever it waits (SOUND_END) and a frame later starts the sound again in
// the same memory, the tasks' records and command lists with it. A console's RSP has long finished the last task by
// then. Here a task runs on a thread of the host's, which a busy host can leave waiting for longer than that frame: its
// answer then came to the new sound, which took it for its own first task's. Each answer was one task old from there on,
// so the game had two tasks out at once, one more than it was made for. When the host then held the game's threads up,
// one of two things followed: two tasks ended before the graphics' scheduler had taken the first one's message, and the
// audio thread waited for good to send the second (no sound from then on, and a scene that waits for its sound stayed
// black), or a task's command list was written over while it was read, and the RSP's microcode ran off (a crash).
//
// Here the end waits for the answer to the task that is out. The sound thread is above the game's own threads, so when
// one of them ends the sound, it waits: for its next retrace, with no task out, or for the last task to be done. The
// thread is destroyed first, as in the game's, so it sends no other task meanwhile.

#ifdef SOUND_END

RECOMP_PATCH void SOUND_END(u8* config) {
    s32 task_out = (void*)SOUND_THREAD.queue == (void*)&SOUND_DONE;

    osDestroyThread(&SOUND_THREAD);
    if (task_out) {
        osRecvMesg(&SOUND_DONE, NULL, OS_MESG_BLOCK);
    }
    SOUND_SYNTH_CLOSE(SOUND_SYNTH);
    SOUND_RETRACES(*(void**)(config + SOUND_SCHEDULER), 1);
}

#endif
