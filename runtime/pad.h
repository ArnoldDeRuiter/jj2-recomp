/* pad.c: what a game controller does in these games. pad_host.c reads the real ones. */
#pragma once
#include <stddef.h>
#include <stdint.h>
/* SDL's order of a controller's buttons, then the triggers. */
enum { PAD_A, PAD_B, PAD_X, PAD_Y, PAD_BACK, PAD_GUIDE, PAD_START, PAD_LS, PAD_RS, PAD_LB, PAD_RB, PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_LT, PAD_RT, PAD_BUTTONS, PADS = 4 };
typedef struct { int32_t axis[2]; uint8_t down[PAD_BUTTONS]; } PadState;        /* the left stick, -32768 to 32767 */
void pad_set(int id, PadState now);
void pad_joystick(uint32_t id, uint32_t *x, uint32_t *y, uint32_t *held);
int pad_named(const char *name, size_t n);     /* a button for the script, or -1; the script's controllers are then the only ones */
void pad_script(int which, int down);
void pad_script_run(void);                     /* once a frame */
int pad_scripted(void);
