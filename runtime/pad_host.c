/* The controllers SDL finds, shown to the games as winmm's joysticks. */
#include "machine.h"
#include "pad.h"
#include <SDL.h>
#include <stdio.h>

enum { UNPLUGGED = 167, CENTRE = 32768, TRIGGER = 12000 };
static SDL_GameController *g_open[PADS];

static int is_open(int device)
{
    for (int k = 0; k < PADS; k++) if (g_open[k] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(g_open[k])) == SDL_JoystickGetDeviceInstanceID(device)) return 1;
    return 0;
}

/* Once a round of the window's events, on its thread. */
void pad_pump(void)
{
    if (pad_scripted() || !SDL_WasInit(SDL_INIT_GAMECONTROLLER)) return;
    for (int id = 0; id < PADS; id++) if (g_open[id] && !SDL_GameControllerGetAttached(g_open[id])) SDL_GameControllerClose(g_open[id]), g_open[id] = NULL;
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        int id = 0;
        while (id < PADS && g_open[id]) id++;
        if (id < PADS && SDL_IsGameController(i) && !is_open(i) && (g_open[id] = SDL_GameControllerOpen(i)))
            fprintf(stderr, "[pad] %d: %s\n", id + 1, SDL_GameControllerName(g_open[id]) ? SDL_GameControllerName(g_open[id]) : "a controller");
    }
    for (int id = 0; id < PADS; id++) {
        SDL_GameController *pad = g_open[id];
        PadState now = { 0 };
        for (int a = 0; pad && a < 2; a++) now.axis[a] = SDL_GameControllerGetAxis(pad, (SDL_GameControllerAxis)a);
        for (int b = 0; pad && b < PAD_LT; b++) now.down[b] = SDL_GameControllerGetButton(pad, (SDL_GameControllerButton)b);
        now.down[PAD_LT] = pad && SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > TRIGGER;
        now.down[PAD_RT] = pad && SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > TRIGGER;
        pad_set(id, now);
    }
}

void pad_init(void)
{
    if (!g_config.window || g_config.script) return;
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER)) fprintf(stderr, "[pad] none: %s\n", SDL_GetError());
}

/* ---- the joysticks, as winmm shows them ---- */

/* The games look for joysticks at the start and as a level begins, so in live play the first is always there, at rest until one is plugged in. */
static int there(uint32_t id)
{
    if (id >= PADS) return 0;
    return pad_scripted() ? id < 2 : g_config.window && !g_config.script && (!id || g_open[id]);
}

static void j_joyGetPos(void)                  /* (id, JOYINFO *) */
{
    const uint32_t id = A32(0), info = A32(1);
    uint32_t x, y, held;
    if (!there(id)) RET(UNPLUGGED, 2);
    pad_joystick(id, &x, &y, &held);
    MEM32(info) = x, MEM32(info + 4) = y, MEM32(info + 8) = CENTRE, MEM32(info + 12) = held;
    RET(0, 2);
}

static void j_joyGetPosEx(void)                /* (id, JOYINFOEX *) */
{
    const uint32_t id = A32(0), info = A32(1);
    uint32_t x, y, held;
    if (!there(id)) RET(UNPLUGGED, 2);
    pad_joystick(id, &x, &y, &held);
    MEM32(info + 8) = x, MEM32(info + 12) = y;
    for (uint32_t at = 16; at <= 28; at += 4) MEM32(info + at) = CENTRE;                      /* Z, R, U, V: not used */
    MEM32(info + 32) = held, MEM32(info + 36) = 0, MEM32(info + 40) = 0xFFFF;             /* buttons, their number, no POV hat */
    RET(0, 2);
}

const win32hle_shim pad_shims[] = { { "joyGetPos", j_joyGetPos }, { "joyGetPosEx", j_joyGetPosEx }, { 0, 0 } };
