/* The extras (F8): levels the episodes do not lead to, and creatures and items that no level of the game holds, made by the game's own functions. */
#include "menu.h"
#include "program.h"
#include <stdio.h>
#include <string.h>

/* A level's file; one that this copy does not have is left out. */
static const Extra levels[] = {
    { "Diamsecr", "Secret level", "cut", "Unfinished: its exit leads nowhere.", 0 },
    { "Psych3", "Far Out", "cut", "A third level of Psych.", 0 },
    { "Trainer", "Rabbit In Training", "training", "Signs explain the game.", 0 },
    { "Garglair", "Gargoyle's Lair", "secret", "Behind a secret exit.", 0 },
    { "Battlea", "Battle, first version", "battle", "Made for several players.", 0 },
    { "Abattle1", "Battle without a name", "battle", "Made for several players.", 0 },
    { "Arace1", "Race, first version", "race", "Made for several players.", 0 },
    { "Dinolab1", "Dino Dynamics", "player's", "Its next level is missing.", 0 },
    { "70's grove", "70's grove", "player's", "It leads to the Funky chicken.", 0 },
    { "Funky chicken", "Funky chicken", "hidden", "The game's own list leaves it out.", 0 },
    { "Guess", "?????", "hidden", "The game's own list leaves it out.", 0 },
    { "Ml_qobmenu", "Queen of Board", "player's", "A game inside the game.", 0 },
    { "Ml_qob", "Queen of Board, level", "hidden", "The game's own list leaves it out.", 0 },
    { "Ml_qobonus", "Queen of Board, bonus", "hidden", "The game's own list leaves it out.", 0 },
    { "Ml_qobclone", "CloneHead's Lair", "hidden", "The game's own list leaves it out.", 0 },
    { "Ml_qobpuke", "Puke Nukem", "hidden", "The game's own list leaves it out.", 0 },
    { "Diam1", "A Diamondus Forever", "extra", "Here its second level is missing.", 0 },
    { "XB-Beaster", "Easter Arena", "hidden", "The game's own list leaves it out.", 0 },
    { "XB-Easter-d", "Easter Dream", "hidden", "The game's own list leaves it out.", 0 },
    { "XB-Kings-ea", "Oh No Easter", "hidden", "The game's own list leaves it out.", 0 },
    { "XB-Wacky-ea", "Jazz Home Sweet Easter", "hidden", "The game's own list leaves it out.", 0 },
    { "XC-Frightni", "Fright night", "hidden", "The game's own list leaves it out.", 0 } };
/* The game's numbers for them: the level editor's list (JCS.ini) names each. */
static const Extra things[] = {
    { NULL, "Bilsy", "boss", "The first game's boss, in no level here.", 114 },
    { NULL, "Rocket turtle", "boss", "In no level of the game.", 198 },
    { NULL, "Bee boy", "enemy", "A boy with a swarm of bees.", 237 },
    { NULL, "Sucker", "enemy", "In no level of the game.", 109 },
    { NULL, "Dog", "boss", "It fights as Bilsy does.", 251 },
    { NULL, "Turtle at Christmas", "enemy", "From The Christmas Chronicles.", 248 },
    { NULL, "Lizard at Christmas", "enemy", "From The Christmas Chronicles.", 249 },
    { NULL, "Flying lizard at Christmas", "enemy", "From The Christmas Chronicles.", 250 },
    { NULL, "Pepper spray power-up", "item", "Shoot it for a stronger ninth gun.", 221 },
    { NULL, "Fast feet", "item", "In no level of the game.", 79 },
    { NULL, "Freeze enemies", "item", "In no level of the game.", 90 },
    { NULL, "Extra time", "item", "For levels with a clock.", 89 },
    { NULL, "Red gem, long", "item", "Another shape of gem.", 97 },
    { NULL, "Green gem, long", "item", "Another shape of gem.", 98 },
    { NULL, "Blue gem, long", "item", "Another shape of gem.", 99 },
    { NULL, "Eggplant", "item", "The one food no level has.", 161 },
    { NULL, "TNT, lit", "thing", "Step back.", 58 },
    { NULL, "Bomb", "thing", "Step back.", 43 },
    { NULL, "Turtle shell", "thing", "Push it or shoot it.", 41 },
    { NULL, "Pole of Psych", "thing", "Shoot it over.", 204 },
    { NULL, "Pole of Jungle", "thing", "Shoot it over.", 229 } };

/* Both programs are version 1.24 with the same data in the same order; their code differs. */
typedef struct { const char *id; uint32_t data, add_object, load_sprites, load_sounds; } Program;
/* The two functions that fill the table of kinds have the same address in both. */
enum { FILL_KINDS = 0x419EC0, FILL_PICKUPS = 0x41A9B0 };
static const Program programs[] = { { "jj2", 0, 0x42FDC0, 0x464A20, 0x497280 }, { "jj2-christmas", (uint32_t)-0xC0, 0x42FDF0, 0x464C50, 0x4975F0 } };
/* That data: sprites by set, players, objects by kind, and what the main loop looks at. */
enum { SET_LOADED = 0x55F280, ANIMATIONS = 0x55F460, NOT_ON = 0x580070, NETWORK = 0x5AE6E0, KIND_OF_GAME = 0x5C8188, PLAYER_X = 0x5C850C, PLAYER_Y = 0x5C8510, PLAYER_THERE = 0x5C8A1C, FIGHTS_BOSS = 0x5C8A5C, FACING = 0x5C8544,
       NEXT_LEVEL = 0x5F3824, IN_LEVEL = 0x5F38A4, KINDS = 0x5F6E00, STATE = 0x5FEE10 };
enum { KIND_SIZE = 0x80, KIND_FRAME = 0x28, KIND_ANIMATION = 0x34, KIND_SET = 0x36, KIND_NUMBER = 0x44, ALL_KINDS = 256, BOSS_SET = 0x0C, TRAVEL = 6, COOPERATIVE = 1, AHEAD = 96 << 16, ABOVE = 16 << 16 };

static const Program *g_program;
static int g_there[EXTRA_LISTS][sizeof things / sizeof *things], g_count[EXTRA_LISTS];
static int g_list = -1, g_which;               /* what waits for the flip */
static const char *g_said;

static const Extra *all(int list) { return list == EXTRA_LEVELS ? levels : things; }
int extras_count(int list) { return g_count[list]; }
const Extra *extras_at(int list, int k) { return &all(list)[g_there[list][k]]; }
const char *extras_said(void) { return g_said; }
void extras_forget(void) { g_said = NULL; }
void extras_choose(int list, int k) { g_list = list, g_which = k, g_said = NULL; }
static uint32_t data(uint32_t va) { return va + g_program->data; }

void extras_init(void)
{
    char name[64], path[1024];
    for (size_t k = 0; k < sizeof programs / sizeof *programs; k++) if (!strcmp(programs[k].id, PROGRAM_ID)) g_program = &programs[k];
    for (size_t k = 0; g_program && k < sizeof levels / sizeof *levels; k++) {
        snprintf(name, sizeof name, "%s.j2l", levels[k].name);
        if (hle_host_path(name, path, sizeof path)) g_there[EXTRA_LEVELS][g_count[EXTRA_LEVELS]++] = (int)k;
    }
}

int extras_known(void)
{
    if (!g_program) return 0;
    g_count[EXTRA_THINGS] = 0;
    for (size_t k = 0; k < sizeof things / sizeof *things; k++) if (MEM32(data(KINDS) + (uint32_t)things[k].event * KIND_SIZE)) g_there[EXTRA_THINGS][g_count[EXTRA_THINGS]++] = (int)k;
    return 1;
}

/* As the game's own cheat jjnext does. */
static const char *travel(const Extra *to)
{
    if (MEM32(data(KIND_OF_GAME)) > COOPERATIVE) return "Not in a battle, race or hunt.";
    snprintf(hle_ptr(data(NEXT_LEVEL)), 32, "%s", to->name);
    MEM32(data(NOT_ON)) = 0;                   /* a level from the list of home cooked ones ends in the menu */
    MEM32(data(STATE)) = TRAVEL;
    return NULL;
}

static int need(uint32_t set)
{
    const uint32_t sprites[2] = { set, 0 };
    if (MEM32(data(SET_LOADED) + 4 * set)) return 0;
    hle_call_guest(g_program->load_sprites, 2, sprites);
    return 1;
}

/* As the start of a level does once the sprites are there: each kind's animation counts from where its set landed. */
static void fill_kinds(void)
{
    const uint32_t sounds[1] = { 0 };
    hle_call_guest(g_program->load_sounds, 1, sounds);
    hle_call_guest(FILL_KINDS, 0, NULL);
    hle_call_guest(FILL_PICKUPS, 0, NULL);
    for (uint32_t k = 0; k < ALL_KINDS; k++) {
        const uint32_t kind = data(KINDS) + k * KIND_SIZE;
        MEM8(kind + KIND_NUMBER) = (uint8_t)k;
        MEM32(kind + KIND_FRAME) = MEM16(MEM32(data(ANIMATIONS) + 8u * MEM16(kind + KIND_ANIMATION) + 4));
    }
}

/* As the cheat jjbird does: the sprites first, which a level loads only for what it holds. */
static const char *make(const Extra *what)
{
    const uint32_t kind = data(KINDS) + (uint32_t)what->event * KIND_SIZE;
    const int boss = !strcmp(what->kind, "boss");
    if (need(MEM16(kind + KIND_SET)) | (boss && need(BOSS_SET))) fill_kinds();
    const uint32_t args[4] = { MEM32(data(PLAYER_X)) + ((int16_t)MEM16(data(FACING)) < 0 ? (uint32_t)-AHEAD : AHEAD), MEM32(data(PLAYER_Y)) - ABOVE, (uint32_t)what->event, 0 };
    if (!hle_call_guest(g_program->add_object, 4, args)) return "There are too many things already.";
    if (boss) MEM32(data(FIGHTS_BOSS)) = 1;    /* until he is at the boss's door, it waits */
    return NULL;
}

void extras_run(void)
{
    if (g_list < 0) return;
    const Extra *what = extras_at(g_list, g_which);
    const int ready = MEM32(data(IN_LEVEL)) && MEM32(data(PLAYER_THERE)) && !MEM32(data(STATE));
    g_said = !ready ? "Start a level first." : MEM32(data(NETWORK)) ? "Not in a network game." : g_list == EXTRA_LEVELS ? travel(what) : make(what);
    g_list = -1;
    fprintf(stderr, "[extra] %s%s%s\n", what->label, g_said ? ": " : "", g_said ? g_said : "");
    if (!g_said) menu_close();
}
