/*
 * golden_reference.cpp - the golden trace generator of the reference.
 *
 * This file is NOT part of the UEFI port. It links the reference project's
 * logic files (read-only) with a thin harness that prints the same trace
 * the port's generator prints, so that the two can be compared line by
 * line.
 *
 * The reference files are used as they are; if they do not compile without
 * changes, the port has to stop and report it, as the spec requires.
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>

/*
 * Only the logic headers are pulled in: the master header also brings in
 * the text renderer, which needs the XDK's basetsd.h and is not part of
 * the game logic.
 */
#include "Types.h"
#include "Room.h"
#include "GameTimer.h"
#include "PowerSystem.h"
#include "DoorSystem.h"
#include "CameraSystem.h"
#include "Animatronic.h"
#include "AnimatronicAI.h"
#include "NightConfig.h"
#include "Game.h"

using namespace fnaf;

/* ------------------------------------------------------------------ */
/* The event sink - the same events the port's trace prints.           */
/* ------------------------------------------------------------------ */

struct TraceSink {
    int  count;
    char last[256];
};

/* The reference's callbacks carry no user pointer, so the sink is a
 * file-static one. */
static TraceSink g_sink;

static void on_jumpscare(AnimatronicId animatronic) {
    TraceSink *sink = &g_sink;
    snprintf(sink->last, sizeof(sink->last), "jumpscare=%d", (int)animatronic);
    sink->count++;
}

static void on_power_out() {
    TraceSink *sink = &g_sink;
    snprintf(sink->last, sizeof(sink->last), "power_out");
    sink->count++;
}

static void on_night_complete(i32 night) {
    TraceSink *sink = &g_sink;
    snprintf(sink->last, sizeof(sink->last), "night_complete=%d", (int)night);
    sink->count++;
}

static void on_game_over() {
    TraceSink *sink = &g_sink;
    snprintf(sink->last, sizeof(sink->last), "game_over");
    sink->count++;
}

static void on_animatronic_move(AnimatronicId animatronic, RoomId room) {
    TraceSink *sink = &g_sink;
    snprintf(sink->last, sizeof(sink->last), "move=%d:%d", (int)animatronic, (int)room);
    sink->count++;
}

static void on_foxy_stage_change(FoxyStage stage) {
    TraceSink *sink = &g_sink;
    snprintf(sink->last, sizeof(sink->last), "foxy_stage=%d", (int)stage);
    sink->count++;
}

static void on_foxy_door_bang(f32 power_drained) {
    TraceSink *sink = &g_sink;
    snprintf(sink->last, sizeof(sink->last), "foxy_bang=%.1f", (double)power_drained);
    sink->count++;
}

/* ------------------------------------------------------------------ */

int main(int argc, char **argv) {
    int  night = 1;
    int  seed = 42;
    int  ticks = 32100;
    int  i;

    Game game;
    TraceSink &sink = g_sink;

    if (argc < 3) {
        fprintf(stderr, "usage: %s <night> <seed> [ticks]\n", argv[0]);
        return 2;
    }
    night = atoi(argv[1]);
    seed = atoi(argv[2]);
    if (argc >= 4) {
        ticks = atoi(argv[3]);
    }

    /*
     * The seed is accepted for symmetry with the port's generator. The
     * reference's logic always uses fixed seeds - the AI generator starts
     * at 12345 and the game's own at 42 - so it does not change the trace.
     */
    (void)seed;

    memset(&sink, 0, sizeof(sink));

    GameCallbacks callbacks = MakeNullCallbacks();
    callbacks.onJumpscare = on_jumpscare;
    callbacks.onPowerOut = on_power_out;
    callbacks.onNightComplete = on_night_complete;
    callbacks.onGameOver = on_game_over;
    callbacks.onAnimatronicMove = on_animatronic_move;
    callbacks.onFoxyStageChange = on_foxy_stage_change;
    callbacks.onFoxyDoorBang = on_foxy_door_bang;

    game.SetCallbacks(callbacks);
    game.Init(night);

    for (i = 0; i < ticks; ++i) {
        const AnimatronicAI &ai = game.GetAI();
        const DoorSystem &doors = game.GetDoors();
        const Animatronic &freddy = ai.GetAnimatronic(ANIM_FREDDY);
        const Animatronic &bonnie = ai.GetAnimatronic(ANIM_BONNIE);
        const Animatronic &chica = ai.GetAnimatronic(ANIM_CHICA);
        const Animatronic &foxy = ai.GetAnimatronic(ANIM_FOXY);

        sink.last[0] = '\0';

        printf("tick=%d state=%d hour=%d power=%.1f",
               i,
               (int)game.GetState(),
               (int)game.GetTimer().GetHour(),
               (double)game.GetPower().GetPower());

        printf(" rooms=%d,%d,%d,%d",
               (int)freddy.currentRoom, (int)bonnie.currentRoom,
               (int)chica.currentRoom, (int)foxy.currentRoom);

        printf(" levels=%d,%d,%d,%d",
               (int)ai.GetAILevel(ANIM_FREDDY),
               (int)ai.GetAILevel(ANIM_BONNIE),
               (int)ai.GetAILevel(ANIM_CHICA),
               (int)ai.GetAILevel(ANIM_FOXY));

        printf(" doors=%d,%d lights=%d,%d monitor=%d cam=%d",
               (int)doors.IsDoorClosed(DOOR_LEFT),
               (int)doors.IsDoorClosed(DOOR_RIGHT),
               (int)doors.IsLightOn(DOOR_LEFT),
               (int)doors.IsLightOn(DOOR_RIGHT),
               (int)game.GetCameras().IsMonitorUp(),
               (int)game.GetCameras().GetCurrentCamera());

        printf(" foxy=%d static=%d", (int)foxy.foxyStage, (int)game.GetFeedStaticTicks());

        if (sink.last[0] != '\0') {
            printf(" event=%s", sink.last);
        }
        printf("\n");

        game.Tick();
        game.TickDoors(1.0f / 60.0f);
    }

    return 0;
}
