/* Game controllers: the joysticks the games know while a level runs, and the keyboard in their menus. The Wine test builds this too. */
#include "machine.h"
#include "pad.h"
#ifndef PROGRAM_FILE
#include "program.h"
#endif
#include <string.h>

enum { STICK_ON = 20000, STICK_OFF = 12000, REPEAT_FIRST_MS = 400, REPEAT_MS = 90, CENTRE = 32768, ENTER = 0x0D | 0x1C << 8, ESC = 0x1B | 0x01 << 8 };
enum { PLAY, TITLE, PAUSE };

/* What a button is in a menu (virtual key and scan code), and in a level: joystick buttons, of which the games' own settings use 1 fire, 2 jump, 3 next weapon, 7 run. */
typedef struct { const char *name; uint32_t key, joystick; } Button;
static const Button buttons[PAD_BUTTONS] = {
    [PAD_A] = { "a", ENTER, 1u << 1 }, [PAD_B] = { "b", ESC, 1u << 6 },
    [PAD_X] = { "x", 0x20 | 0x39 << 8, 1u << 0 }, [PAD_Y] = { "y", 0, 1u << 2 },
    [PAD_LB] = { "lb", 0, 1u << 3 }, [PAD_RB] = { "rb", 0, 1u << 2 },
    [PAD_BACK] = { "back", ESC, 1u << 4 }, [PAD_START] = { "start", ENTER, 0 },
    [PAD_LS] = { "ls", 0, 1u << 5 }, [PAD_RS] = { "rs", 0, 1u << 7 },
    [PAD_UP] = { "up", 0x26 | 0x48 << 8, 0 }, [PAD_DOWN] = { "down", 0x28 | 0x50 << 8, 0 },
    [PAD_LEFT] = { "left", 0x25 | 0x4B << 8, 0 }, [PAD_RIGHT] = { "right", 0x27 | 0x4D << 8, 0 },
    [PAD_LT] = { "lt", 0, 1u << 6 }, [PAD_RT] = { "rt", 0, 1u << 0 } };

static struct { PadState script, play; struct { uint32_t key, repeat_at; } sent[PAD_BUTTONS]; uint8_t stick[4]; } g_pads[PADS];
static int g_scripted;

/* Where each game keeps that a level runs, and that its pause menu is open. */
static int place(void)
{
    static const struct { const char *file; uint32_t mode, level, pause; } games[] = {
        { "Jazz2_NonPlus.exe", 0x4F3450, 5, 0x5FEE00 }, { "Jazz2.exe", 0x4F3398, 5, 0x5FED40 }, { "Battery.exe", 0x452840, 1, 0 } };
    for (size_t i = 0; i < sizeof games / sizeof *games; i++)
        if (!strcmp(games[i].file, PROGRAM_FILE)) return MEM32(games[i].mode) != games[i].level ? TITLE : games[i].pause && MEM32(games[i].pause) ? PAUSE : PLAY;
    return TITLE;
}

static void send(uint32_t key, int down) { hle_input_key(down, key & 0xFFu, key >> 8); }

void pad_set(int id, PadState now)
{
    static const struct { uint8_t button, axis; int8_t sign; } ways[] = { { PAD_LEFT, 0, -1 }, { PAD_RIGHT, 0, 1 }, { PAD_UP, 1, -1 }, { PAD_DOWN, 1, 1 } };
    const int at = place();
    const uint32_t ms = hle_ticks_ms();
    PadState *play = &g_pads[id].play;
    for (int k = 0; k < 4; k++) {
        uint8_t *held = &g_pads[id].stick[k];
        *held = now.axis[ways[k].axis] * ways[k].sign > (*held ? STICK_OFF : STICK_ON);
        if (now.down[ways[k].button] && at == PLAY) now.axis[ways[k].axis] = ways[k].sign * 32767;
        if (*held && at != PLAY) now.down[ways[k].button] = 1;
    }
    for (int b = 0; b < PAD_BUTTONS; b++) {
        uint32_t *sent = &g_pads[id].sent[b].key, *repeat_at = &g_pads[id].sent[b].repeat_at;
        if (!now.down[b]) {
            if (*sent) send(*sent, 0);
            *sent = 0, play->down[b] = 0;
        } else if (*sent && *repeat_at && (int32_t)(ms - *repeat_at) >= 0) send(*sent, 1), *repeat_at = (ms + REPEAT_MS) | 1u;
        else if (!*sent && !play->down[b]) {
            const uint32_t key = b == PAD_START && at != TITLE ? ESC : at == PLAY ? 0 : buttons[b].key;
            if (key) send(key, 1);
            *sent = key, play->down[b] = !key;               /* a held button stays what it was when it went down */
            *repeat_at = key && b >= PAD_UP ? (ms + REPEAT_FIRST_MS) | 1u : 0;
        }
    }
    for (int a = 0; a < 2; a++) play->axis[a] = at == PLAY ? now.axis[a] : 0;
}

/* "a" is the first controller's button, "2a" the second's. Returns the event's value, or -1. */
int pad_named(const char *name, size_t n)
{
    int id = 0;
    if (n > 1 && *name >= '1' && *name < '1' + PADS) id = *name++ - '1', n--;
    for (int b = 0; b < PAD_BUTTONS; b++) if (buttons[b].name && strlen(buttons[b].name) == n && !memcmp(buttons[b].name, name, n)) { g_scripted = 1; return id * PAD_BUTTONS + b; }
    return -1;
}
void pad_script(int which, int down) { g_pads[which / PAD_BUTTONS].script.down[which % PAD_BUTTONS] = (uint8_t)down; }
void pad_script_run(void) { for (int id = 0; g_scripted && id < PADS; id++) pad_set(id, g_pads[id].script); }
int pad_scripted(void) { return g_scripted; }

/* What joystick id shows: 0 to 65535 for x and y, and a bit for each button. */
void pad_joystick(uint32_t id, uint32_t *x, uint32_t *y, uint32_t *held)
{
    const PadState *play = &g_pads[id].play;
    *x = (uint32_t)(play->axis[0] + CENTRE), *y = (uint32_t)(play->axis[1] + CENTRE), *held = 0;
    for (int b = 0; b < PAD_BUTTONS; b++) if (play->down[b]) *held |= buttons[b].joystick;
}
