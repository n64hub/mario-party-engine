#include "patches.h"
#include "engine_names.h"

// The sound's end at a scene change. The game's sound thread makes each retrace's samples as an RSP task, which the
// scheduler's audio thread runs, and waits on a queue of its own (SOUND_DONE) for the scheduler to say it is done. At a
// scene change the game destroys that thread wherever it waits (SOUND_END) and a frame later starts the sound again in
// the same memory, the tasks' records and command lists with it. A console's RSP has long finished the last task by
// then. Here a task runs on a thread of the host's, which a busy host can leave waiting for longer than that frame: the
// scheduler then read the queue to answer from a record the new sound had written over, and waited for good to send to
// what it found there. No later task was run, so the game had no sound until it was started again, and a scene that
// waits for its sound stayed black.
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
