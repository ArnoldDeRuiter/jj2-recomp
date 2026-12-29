/* Starts a lifted 32-bit Windows game from the player's own copy. */
#define SDL_MAIN_HANDLED
#if defined(TARGET_WEBOS) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#include "machine.h"
#include "host.h"
#include "program.h"
#include "files.h"
#include "menu.h"
#include <SDL.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <time.h>
#ifdef TARGET_WEBOS
#include <glob.h>
#include "webos_usb.h"
#endif

Config g_config = { .window = 1 };
static void (*g_show)(void);
static const char *g_game_args;

static void usage(void)
{
    fprintf(stderr, "usage: %s [options] [GAME_DIR]\n"
                    "  GAME_DIR       your copy of " PROGRAM_TITLE "; default: game, beside this program\n"
                    "  --save DIR     where the game writes; it never writes to your copy\n"
                    "  --fullscreen   start full screen (F11 switches)\n"
                    "  --script S     press keys and take pictures at set times, in virtual time: docs/scripts.md\n"
                    "  --realtime     run the script on the real clock\n"
                    "  --date YYYY-MM-DD  --time HH:MM:SS   the clock the game sees; default now, as UTC\n"
                    "  --shots DIR    where those pictures go\n"
                    "  --audio FILE   write what is played, as raw samples\n"
                    "  --headless     no window and no sound\n"
                    "  --args TEXT    the game's own command line, such as --args \"-connect 192.168.1.5\"\n"
                    "  --verbose      say more on the terminal\n", PROGRAM_ID);
    exit(2);
}

/* The lifted C belongs to one program exactly. */
static void check_program(const char *path)
{
    uint64_t hash = 0xCBF29CE484222325u;
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "%s: no %s there\n", PROGRAM_ID, path); exit(2); }
    for (int c; (c = getc(f)) != EOF;) hash = (hash ^ (uint64_t)(uint8_t)c) * 0x100000001B3u;
    fclose(f);
    if (hash != PROGRAM_HASH) { fprintf(stderr, "%s: %s is another version than the one this was built from\n", PROGRAM_ID, path); exit(2); }
}

static void shown(void)
{
    if (hle_dd_flipping()) clock_flip(), extras_run();
    if (g_show) g_show();
    if (hle_dd_flipping()) script_frame();
}

_Noreturn void machine_exit(int code)
{
    sound_run(g_now);
    sound_end();
    fprintf(stderr, "exit %d at %.3f s\n", code, (double)g_now / 1e6);
    fflush(NULL);
#ifdef __EMSCRIPTEN__
    emscripten_force_exit(code);               /* from the game's worker, _exit would leave the page waiting */
#endif
    _exit(code);
}

static const char *absolute(const char *path)
{
    char *full = realpath(path, NULL);
    if (!full) { perror(path); exit(2); }
    return full;
}

#ifdef TARGET_WEBOS
/* The TV: your copy is in the folder jazz on a USB stick. NULL if there is none. */
static const char *on_stick(const char *name)
{
    static const char *const places[] = { "/tmp/usb/*/*/jazz/", "/tmp/usb/*/jazz/" };
    static char found[1024];
    for (unsigned i = 0; !*found && i < 2 * (sizeof places / sizeof *places); i++) {
        if (i == sizeof places / sizeof *places && !webos_usb_bind()) break;      /* not there: ask for it and look again */
        char pattern[128];
        glob_t g;
        snprintf(pattern, sizeof pattern, "%s%s", places[i % (sizeof places / sizeof *places)], name);
        if (!glob(pattern, 0, NULL, &g) && g.gl_pathc) snprintf(found, sizeof found, "%s", g.gl_pathv[0]);
        globfree(&g);
    }
    return *found ? found : NULL;
}

/* Saves go beside the games, in jazz/saves/NAME. NULL if the stick can't be written to. */
static const char *saves_on_stick(const char *game, const char *name)
{
    static char folder[1100];
    const int length = (int)(strrchr(game, '/') - game);
    snprintf(folder, sizeof folder, "%.*s/saves", length, game);
    mkdir(folder, 0777);
    snprintf(folder, sizeof folder, "%.*s/saves/%s", length, game, name);
    mkdir(folder, 0777);
    return access(folder, W_OK) ? NULL : folder;
}
#endif

int main(int argc, char **argv)
{
#ifdef TARGET_WEBOS
    /* webOS starts an app with its launch parameters, as JSON. */
    if (argc == 2 && argv[1][0] == '{') argc = 1;
#endif
    SDL_SetMainReady();
    static char beside[4096], program[4200], registry[4200], command[1024];
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        static const struct { const char *name; const char **to; } texts[] = { { "--game", &g_config.game_dir }, { "--save", &g_config.save_dir },
                { "--script", &g_config.script }, { "--shots", &g_config.shot_dir }, { "--audio", &g_config.audio_out }, { "--date", &g_config.date }, { "--time", &g_config.time_of_day }, { "--args", &g_game_args } };
        static const struct { const char *name; int *to, value; } flags[] = { { "--headless", &g_config.window, 0 },
                { "--fullscreen", &g_config.fullscreen, 1 }, { "--verbose", &g_config.verbose, 1 }, { "--realtime", &g_config.realtime, 1 } };
        unsigned k = 0;
        while (k < sizeof texts / sizeof *texts && strcmp(a, texts[k].name)) k++;
        if (k < sizeof texts / sizeof *texts) { if (++i == argc) usage(); *texts[k].to = argv[i]; continue; }
        k = 0;
        while (k < sizeof flags / sizeof *flags && strcmp(a, flags[k].name)) k++;
        if (k < sizeof flags / sizeof *flags) { *flags[k].to = flags[k].value; continue; }
        if (*a == '-' || g_config.game_dir) usage();
        g_config.game_dir = a;
    }
#ifdef TARGET_WEBOS
    if (!g_config.game_dir && (g_config.game_dir = on_stick(PROGRAM_ID)) && !g_config.save_dir) g_config.save_dir = saves_on_stick(g_config.game_dir, PROGRAM_ID);
#endif
    if (!g_config.game_dir) {
        char *base = SDL_GetBasePath();
        snprintf(beside, sizeof beside, "%sgame", base ? base : "");
        SDL_free(base);
        g_config.game_dir = beside;
    }
    if (!g_config.save_dir) g_config.save_dir = SDL_GetPrefPath("jazz-recompiled", PROGRAM_ID);
    if (!g_config.save_dir) { fprintf(stderr, "%s: no folder for saves: %s\n", PROGRAM_ID, SDL_GetError()); return 2; }
    mkdir(g_config.save_dir, 0777);
    g_config.game_dir = absolute(g_config.game_dir), g_config.save_dir = absolute(g_config.save_dir);
    if (g_config.shot_dir) g_config.shot_dir = absolute(g_config.shot_dir);
    g_clock_virtual = g_config.script && !g_config.realtime;
    g_date_start = (int64_t)time(NULL);
    if (g_config.date && clock_set_date(g_config.date, g_config.time_of_day)) usage();
    snprintf(program, sizeof program, "%s/%s", g_config.game_dir, PROGRAM_FILE);
    check_program(program);
    sound_init();
    script_init();

    if (chdir(g_config.game_dir)) { perror(g_config.game_dir); return 2; }
    hle_set_drive('c', g_config.game_dir);
    hle_set_drive('z', g_config.game_dir);
    hle_set_overlay(g_config.game_dir, g_config.save_dir);
    snprintf(registry, sizeof registry, "%s/registry.txt", g_config.save_dir);
    hle_reg_load(registry);                  /* the settings the game keeps in the registry, saved on every change */
    win32hle_register(file_shims);
    win32hle_register(clock_shims);          /* the first answer to a name wins */
    win32hle_register(sound_shims);
    win32hle_register(pad_shims);
    win32hle_register(net_shims);
    win32hle_register(windows_shims);
    win32hle_register(gdi_shims);
    recomp_host_init();
    snprintf(command, sizeof command, "%s%s%s", PROGRAM_FILE, g_game_args ? " " : "", g_game_args ? g_game_args : "");
    hle_set_command_line(command);
    hle_on_exit = machine_exit;
    if (recomp_host_boot_permissive(program)) return 1;   /* a call nobody answers stops the game when it is made */
    if (hle_screen_open(PROGRAM_TITLE, g_config.fullscreen, !g_config.window)) return 1;
    windows_screen_opened();
    pad_init();
    menu_init();
    g_show = hle_dd_primary_hook;
    hle_dd_primary_hook = shown;
    clock_init();
    machine_exit((int)recomp_host_run());
}
