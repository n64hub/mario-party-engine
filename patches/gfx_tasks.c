#include "patches.h"
#include "rt64_extended_gbi.h"
#include "engine_names.h"
#include "camera_view.h"

// A game's frame goes to the RSP as a series of tasks, one for each message the game sends its swap-chain thread
// (GFX_TASK_SEND), and the model walk ends a task and sends it each time the next model is drawn with another
// microcode: in the middle of a frame's 3D, which F3DEX2, F3DEX2.NoN and F3DLX2.Rej all draw, the game changes task
// when it changes microcode. How many tasks a frame's 3D takes changes with which models are drawn, and RT64, which
// interpolates a frame's tasks paired with the frame before's, pairs a task only with one in the same place among
// them. In Mario Party 3's Parasol Plummet the sky is a task of its own and the 3D one or two, by the frame: in a
// frame whose 3D is in one task more or one fewer than the frame before's, RT64 paired the 3D's task with the sky's
// of the frame before, found none of the 3D's matrices there, and drew the characters, their parasols and the Koopas
// where the game's frame has them in each frame between, so they moved at the game's rate at 120 Hz (a 120 Hz frame
// dump: in its frame 2400 none of the 219 draws over the 3D was paired, and over 47 frames sampled in the minigame
// 11.3% of the perspective draws were unpaired, 6.7% with this, the rest the game's own: models it draws every other
// frame as they blink).
//
// Here the 3D microcodes' tasks are sent as one: a task in one of them, not the frame's last and with nobody waiting
// to hear it ran, is held, and the next task, when it is in one of them too and its display list starts where the
// held one's ends, is joined on to it. The end of the held task's display list (gDPFullSync, gSPEndDisplayList) is
// rewritten to tell RT64 what changes there, which is whether the near plane clips (gEXSetNearClipping): the three
// microcodes draw the same commands and differ in that alone. A model starts on the RSP state the model before left,
// as it does on a console inside a task, which is every model but a task's first: each model sets what it draws with.
// Any other task sends what is held first, so the RSP runs the game's tasks in the game's order, and the frame's
// last task always goes out.
//
// The frame's last task, before anything goes out for it, ends the frame for camera_view.c (camera_view_frame_end),
// which may rewrite its last split screen's piece's scissor, in a list not sent yet (camera_view_list_sent).

#ifdef GFX_TASK_SEND

// The game's message to its swap-chain thread, laid out as the engine's.
typedef struct {
    Gfx* list;        // the task's display list
    u16 ucode;        // its microcode, an index in the game's table of them
    s32 flags;        // 1: the frame's last task
    OSMesgQueue* ran; // told ran_mesg once the task has run, when not NULL
    OSMesg ran_mesg;
} GfxTaskMesg;

static GfxTaskMesg held;
static s32 holding = FALSE;

// The game's own send: a message from its ring of them to the swap-chain thread, none past the ring's 0x40.
static u8 gfx_task_post(const GfxTaskMesg* task) {
    GfxTaskMesg* mesg;
    u32 mask;

    if (GFX_TASK_COUNT >= 0x40) {
        return FALSE;
    }
    mask = osSetIntMask(1);
    GFX_TASK_COUNT++;
    osSetIntMask(mask);
    mesg = (GfxTaskMesg*)GFX_TASK_NEXT();
    mesg->list = task->list;
    mesg->ucode = task->ucode;
    mesg->flags = task->flags;
    mesg->ran = task->ran;
    mesg->ran_mesg = task->ran_mesg;
    camera_view_list_sent();
    osSendMesg(&GFX_TASK_QUEUE, (OSMesg)mesg, OS_MESG_BLOCK);
    return TRUE;
}

RECOMP_PATCH u8 GFX_TASK_SEND(Gfx* list, u16 ucode, s32 flags, OSMesgQueue* ran, OSMesg ran_mesg) {
    GfxTaskMesg task;

    task.list = list;
    task.ucode = ucode;
    task.flags = flags;
    task.ran = ran;
    task.ran_mesg = ran_mesg;

    if (flags & 1) {
        camera_view_frame_end();
    }
    if (holding) {
        Gfx* end = list - 2;

        holding = FALSE;
        if (GFX_TASK_3D(ucode) && end >= held.list && end[0].words.w0 == (u32)(G_RDPFULLSYNC << 24) &&
            end[0].words.w1 == 0 && end[1].words.w0 == (u32)(G_ENDDL << 24) && end[1].words.w1 == 0) {
            // RT64 reads an extended command only after a gEXEnable in the same task.
            gEXEnable(&end[0]);
            gEXSetNearClipping(&end[1], GFX_TASK_NEAR_CLIP(ucode));
            task.list = held.list;
            task.ucode = held.ucode;
        } else {
            gfx_task_post(&held);
        }
    }

    if (GFX_TASK_3D(task.ucode) && !(task.flags & 1) && task.ran == NULL) {
        held = task;
        holding = TRUE;
        return TRUE;
    }
    return gfx_task_post(&task);
}

#endif
