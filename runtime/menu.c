/* The menu of extras (F8), laid over a copy of the game's picture: the game never sees it, and it works the same on every target. */
#include "menu.h"
#include "ddraw_int.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { COLUMNS = 44, CELL_W = 6, CELL_H = 11, MARGIN = 8, MOST = 10, WIDE = COLUMNS * CELL_W + 2 * MARGIN, HIGH = (MOST + 7) * CELL_H + 2 * MARGIN };
enum { VK_BACK_KEY = 0x08, VK_ENTER = 0x0D, VK_ESC = 0x1B, VK_SPACEBAR = 0x20, VK_PAGE_UP, VK_PAGE_DOWN, VK_LEFT_KEY = 0x25, VK_UP_KEY, VK_RIGHT_KEY, VK_DOWN_KEY, VK_F8_KEY = 0x77 };
enum { PANEL, EDGE, CHOSEN, TITLE, TEXT, FAINT, WRONG, COLOURS };
static const uint8_t colours[COLOURS][3] = { { 16, 28, 72 }, { 60, 140, 255 }, { 32, 64, 140 }, { 255, 192, 32 }, { 232, 236, 255 }, { 152, 164, 208 }, { 255, 112, 96 } };

static int g_open, g_page, g_rows[EXTRA_LISTS], g_scale;
static uint8_t g_took[256];                    /* keys whose press the menu took: it takes their release too */
static struct { uint8_t *px; size_t room; int pitch, bytes, left, top; uint32_t of[COLOURS]; } g_to;

static void box(int x, int y, int w, int h, int colour)
{
    for (int j = g_to.top + y * g_scale; j < g_to.top + (y + h) * g_scale; j++) for (int i = g_to.left + x * g_scale; i < g_to.left + (x + w) * g_scale; i++) {
        uint8_t *at = g_to.px + j * g_to.pitch + i * g_to.bytes;
        if (g_to.bytes == 1) *at = (uint8_t)g_to.of[colour]; else memcpy(at, &(uint16_t){ (uint16_t)g_to.of[colour] }, 2);
    }
}

static void text(int column, int y, const char *s, int colour)
{
    for (int x = MARGIN + column * CELL_W; *s && column < COLUMNS; s++, column++, x += CELL_W) {
        const uint8_t *row = letter(*s >= 'a' && *s <= 'z' ? (char)(*s - 32) : *s);
        for (int j = 0; j < LETTER_ROWS; j++) for (int i = 0; i < 5; i++) if (row[j] >> (4 - i) & 1) box(x + i, y + 2 + j, 1, 1, colour);
    }
}

/* The nearest of the 256 colours the game shows now, or the colour itself with 16 bits a pixel. */
static uint32_t nearest(const uint8_t c[3], const surf_t *s, const uint32_t *palette)
{
    uint32_t found = 0, best = ~0u;
    if (s->bpp == 16) return (uint32_t)(s->gmask == 0x3E0 ? c[0] >> 3 << 10 | c[1] >> 3 << 5 | c[2] >> 3 : c[0] >> 3 << 11 | c[1] >> 2 << 5 | c[2] >> 3);
    for (uint32_t i = 0; i < 256; i++) {
        const int r = (int)(palette[i] & 255) - c[0], g = (int)(palette[i] >> 8 & 255) - c[1], b = (int)(palette[i] >> 16 & 255) - c[2];
        const uint32_t far = (uint32_t)(r * r * 3 + g * g * 4 + b * b * 2);
        if (far < best) best = far, found = i;
    }
    return found;
}

static void draw(void)
{
    const int count = extras_count(g_page), at = g_rows[g_page], last = count > MOST ? count - MOST : 0;
    const int first = at < MOST / 2 ? 0 : at - MOST / 2 > last ? last : at - MOST / 2;
    int y = MARGIN;
    box(0, 0, WIDE, HIGH, EDGE), box(1, 1, WIDE - 2, HIGH - 2, PANEL);
    text(0, y, "Extras:", TITLE), text(9, y, "Levels", g_page == EXTRA_LEVELS ? TITLE : FAINT), text(18, y, "Things", g_page == EXTRA_THINGS ? TITLE : FAINT);
    y += 2 * CELL_H;
    for (int k = first; k < first + MOST; k++, y += CELL_H) {
        if (k >= count) continue;
        if (k == at) box(MARGIN / 2, y, WIDE - MARGIN, CELL_H, CHOSEN);
        text(1, y, extras_at(g_page, k)->label, TEXT), text(28, y, extras_at(g_page, k)->kind, FAINT);
    }
    text(1, y, first > 0 && first < last ? "(more above and below)" : first > 0 ? "(more above)" : first < last ? "(more below)" : "", FAINT);
    y += CELL_H + CELL_H / 2;
    if (extras_said()) text(1, y, extras_said(), WRONG); else if (count) text(1, y, extras_at(g_page, at)->help, TEXT);
    text(1, y + 2 * CELL_H, "Left, right: list   Enter: go   F8: close", FAINT);
}

/* What the window and the pictures of a script show in place of the game's own pixels. */
static const uint8_t *picture(surf_t *s)
{
    const uint8_t *px;
    const uint32_t *palette = NULL;
    int w, h, pitch, bits;
    const size_t size = (size_t)s->pitch * (size_t)s->h;
    if (!g_open || (s->bpp != 8 && s->bpp != 16) || s->w < WIDE || s->h < HIGH - 3) return NULL;
    hle_dd_frame_hook = NULL;
    hle_dd_frame(&px, &w, &h, &pitch, &bits, &palette, NULL);
    hle_dd_frame_hook = picture;
    if (bits == 8 && !palette) return NULL;
    if (size > g_to.room && !(g_to.px = realloc(g_to.px, g_to.room = size))) hle_fatal("no memory for the menu");
    memcpy(g_to.px, s->px, size);
    g_scale = s->w / 320 < s->h / 200 ? s->w / 320 : s->h / 200;
    if (g_scale * HIGH > s->h) g_scale--;
    if (g_scale < 1) return NULL;
    g_to.pitch = s->pitch, g_to.bytes = s->bpp / 8, g_to.left = (s->w - WIDE * g_scale) / 2, g_to.top = (s->h - HIGH * g_scale) / 2;
    for (int k = 0; k < COLOURS; k++) g_to.of[k] = nearest(colours[k], s, palette);
    draw();
    return g_to.px;
}

void menu_close(void) { g_open = 0; }

int menu_key(unsigned vk, int down)
{
    vk &= 0xFF;
    if (!down) { const int took = g_took[vk]; g_took[vk] = 0; return took; }
    if (!g_open && (vk != VK_F8_KEY || !extras_known())) return 0;
    const int again = g_took[vk], count = extras_count(g_page);           /* held down: only moving repeats */
    int *row = &g_rows[g_page];
    g_took[vk] = 1;
    if (!again) extras_forget();
    if (vk == VK_UP_KEY && count) *row = (*row + count - 1) % count;
    else if (vk == VK_DOWN_KEY && count) *row = (*row + 1) % count;
    else if (vk == VK_PAGE_UP) *row -= *row < MOST ? *row : MOST;
    else if (vk == VK_PAGE_DOWN && count) *row += *row + MOST < count ? MOST : count - 1 - *row;
    else if (again) return 1;
    else if (vk == VK_F8_KEY) g_open = !g_open;
    else if (vk == VK_ESC || vk == VK_BACK_KEY) g_open = 0;
    else if (vk == VK_LEFT_KEY || vk == VK_RIGHT_KEY) g_page = !g_page;
    else if ((vk == VK_ENTER || vk == VK_SPACEBAR) && count) extras_choose(g_page, *row);
    return 1;
}

/* The window's keys come as SDL's: those the menu knows, as Windows' codes; any other is only kept from the game while it is open. */
static int window_key(int scancode, int down)
{
#ifdef TARGET_WEBOS
    static const struct { int scancode; uint8_t vk, scan; } remote[] = { { 480, 0x11, 0x1D }, { 481, 0x20, 0x39 } };     /* channel up jumps (Ctrl), channel down shoots (Space) */
    for (size_t k = 0; k < sizeof remote / sizeof *remote; k++) {
        if (remote[k].scancode != scancode) continue;
        if (!menu_key(remote[k].vk, down)) hle_input_key(down, remote[k].vk, remote[k].scan);
        return 1;
    }
#endif
    static const struct { int scancode; unsigned vk; } keys[] = { { SDL_SCANCODE_F8, VK_F8_KEY }, { SDL_SCANCODE_ESCAPE, VK_ESC }, { SDL_SCANCODE_UP, VK_UP_KEY }, { SDL_SCANCODE_DOWN, VK_DOWN_KEY },
            { SDL_SCANCODE_LEFT, VK_LEFT_KEY }, { SDL_SCANCODE_RIGHT, VK_RIGHT_KEY }, { SDL_SCANCODE_RETURN, VK_ENTER }, { SDL_SCANCODE_KP_ENTER, VK_ENTER }, { SDL_SCANCODE_SPACE, VK_SPACEBAR },
            { SDL_SCANCODE_BACKSPACE, VK_BACK_KEY }, { SDL_SCANCODE_PAGEUP, VK_PAGE_UP }, { SDL_SCANCODE_PAGEDOWN, VK_PAGE_DOWN } };
    static uint8_t took[SDL_NUM_SCANCODES];
    for (size_t k = 0; k < sizeof keys / sizeof *keys; k++) {
        if (keys[k].scancode != scancode) continue;
        if (scancode == SDL_SCANCODE_RETURN && SDL_GetModState() & KMOD_ALT) return 0;      /* full screen */
        return menu_key(keys[k].vk, down);
    }
    if (scancode == SDL_SCANCODE_F11 || scancode == SDL_SCANCODE_F12 || scancode < 0 || scancode >= SDL_NUM_SCANCODES) return 0;    /* the window's own */
    if (!down) { const int was = took[scancode]; took[scancode] = 0; return was; }
    return took[scancode] = (uint8_t)g_open;
}

void menu_init(void)
{
    extras_init();
    if (!extras_known()) return;
    hle_dd_frame_hook = picture;
    hle_screen_key_hook = window_key;
    if (g_config.window) fprintf(stderr, "[extra] F8 opens the menu of levels and things the game does not lead to\n");
}
