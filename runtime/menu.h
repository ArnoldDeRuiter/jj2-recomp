/* The menu of extras (F8): menu.c draws it, extras.c does what it offers. */
#pragma once
#include "machine.h"

enum { LETTER_ROWS = 9 };
const uint8_t *letter(char c);                 /* its rows, seven and two below the line; the leftmost of five dots is 16 */

typedef struct { const char *name, *label, *kind, *help; int event; } Extra;      /* a level's file, or a thing's number in the game */
enum { EXTRA_LEVELS, EXTRA_THINGS, EXTRA_LISTS };
int extras_known(void);                        /* looks which things this game has; 0: it has no extras at all */
int extras_count(int list);
const Extra *extras_at(int list, int k);
void extras_choose(int list, int k);           /* done at the next flip */
const char *extras_said(void);                 /* why the last choice did not work, or NULL */
void extras_forget(void);                      /* that message */
void extras_init(void);                        /* looks which levels this copy has */
void extras_run(void);                         /* once a flip, on the game's thread */

void menu_init(void);
void menu_close(void);
