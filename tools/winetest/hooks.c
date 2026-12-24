/* A winmm.dll the original game loads by itself. It answers the sound and time calls and takes over the few others a scripted run needs. */
#define COBJMACROS
#include <windows.h>
#include <mmsystem.h>
#include <ddraw.h>
#include <stdio.h>
#include <stdlib.h>
#include "machine.h"
#include "pad.h"

#define API __declspec(dllexport) WINAPI
Config g_config;
static FILE *g_log, *g_file;
static HWND g_window;
static HOOKPROC g_hook;
static BYTE g_keys[256];

void machine_exit(int code)
{
    sound_run(g_now);
    if (g_file) fclose(g_file);
    fprintf(g_log, "exit %d at %.3f s\n", code, (double)g_now / 1e6);
    fflush(NULL);
    TerminateProcess(GetCurrentProcess(), (UINT)code);
}

void hle_call_guest(uint32_t proc, int count, const uint32_t *a)
{
    if (count == 5) ((LPTIMECALLBACK)(uintptr_t)proc)(a[0], a[1], a[2], a[3], a[4]);
}

/* ---- time: only the game's own calls move the clock, not Wine's, which use this DLL too ---- */
static BYTE *g_image_start, *g_image_end;
static int from_game(void *caller) { return (BYTE *)caller >= g_image_start && (BYTE *)caller < g_image_end; }
DWORD API timeGetTime(void) { return (DWORD)((from_game(__builtin_return_address(0)) ? clock_read() : g_now) / 1000u); }
MMRESULT API timeBeginPeriod(UINT ms) { (void)ms; return 0; }
MMRESULT API timeEndPeriod(UINT ms) { (void)ms; return 0; }
MMRESULT API timeSetEvent(UINT ms, UINT resolution, LPTIMECALLBACK proc, DWORD_PTR user, UINT flags)
{
    (void)resolution;
    return timer_start(ms, (uint32_t)(uintptr_t)proc, user, flags & 1);
}
MMRESULT API timeKillEvent(UINT id) { return timer_stop(id) ? 0 : 97; }
MMRESULT API joyGetPos(UINT id, LPJOYINFO info)
{
    uint32_t x, y, held;
    if (id > 1 || !pad_scripted()) return 167;                       /* JOYERR_UNPLUGGED */
    pad_joystick(id, &x, &y, &held);
    *info = (JOYINFO){ x, y, 32768, held };
    return 0;
}
MMRESULT API joyGetPosEx(UINT id, LPJOYINFOEX info)
{
    uint32_t x, y, held;
    if (id > 1 || !pad_scripted()) return 167;
    pad_joystick(id, &x, &y, &held);
    *info = (JOYINFOEX){ info->dwSize, info->dwFlags, x, y, 32768, 32768, 32768, 32768, held, 0, 0xFFFF, 0, 0 };
    return 0;
}
static BOOL WINAPI h_QueryPerformanceFrequency(LARGE_INTEGER *out) { out->QuadPart = 1000000; return TRUE; }
static BOOL WINAPI h_QueryPerformanceCounter(LARGE_INTEGER *out) { out->QuadPart = (LONGLONG)clock_read(); return TRUE; }
static void WINAPI h_Sleep(DWORD ms) { clock_sleep(ms); }
static void WINAPI h_GetLocalTime(SYSTEMTIME *t) { clock_date((uint16_t *)t); }
static void WINAPI h_GetSystemTime(SYSTEMTIME *t) { clock_date((uint16_t *)t); }
static void WINAPI h_GetSystemTimeAsFileTime(FILETIME *f)
{
    const uint64_t t = ((uint64_t)(g_date_start + 11644473600) * 1000 + g_now / 1000u) * 10000u;
    f->dwLowDateTime = (DWORD)t, f->dwHighDateTime = (DWORD)(t >> 32);
}
static DWORD WINAPI h_GetTimeZoneInformation(TIME_ZONE_INFORMATION *z) { memset(z, 0, sizeof *z); return 0; }

/* ---- sound: runtime/sound.c explains it ---- */
static DWORD g_rate, g_block;
static WAVEHDR *g_ring;
static uint64_t g_started, g_played;
static uint64_t position(uint64_t now) { return (now - g_started) * g_rate / 1000000u * g_block; }
void sound_run(uint64_t now)
{
    if (!g_ring) return;
    uint64_t want = position(now) - g_played;
    if (want > g_ring->dwBufferLength) g_played += want - g_ring->dwBufferLength, want = g_ring->dwBufferLength;
    while (want) {
        const uint32_t at = (uint32_t)(g_played % g_ring->dwBufferLength), n = want < g_ring->dwBufferLength - at ? (uint32_t)want : g_ring->dwBufferLength - at;
        if (g_file) fwrite(g_ring->lpData + at, 1, n, g_file);
        g_played += n, want -= n;
    }
}
MMRESULT API waveOutOpen(LPHWAVEOUT out, UINT device, LPCWAVEFORMATEX f, DWORD_PTR callback, DWORD_PTR instance, DWORD flags)
{
    (void)device; (void)callback; (void)instance;
    fprintf(g_log, "sound: %lu Hz, %u bits, %u channels\n", f->nSamplesPerSec, f->wBitsPerSample, f->nChannels);
    if (!from_game(__builtin_return_address(0))) fprintf(g_log, "waveOutOpen from Wine itself\n");
    if (flags & 1) return 0;
    g_rate = f->nSamplesPerSec, g_block = f->nBlockAlign;
    *out = (HWAVEOUT)(uintptr_t)0x5A5E0001;
    return 0;
}
MMRESULT API waveOutPrepareHeader(HWAVEOUT w, LPWAVEHDR h, UINT n) { (void)w; (void)n; h->dwFlags |= WHDR_PREPARED; return 0; }
MMRESULT API waveOutUnprepareHeader(HWAVEOUT w, LPWAVEHDR h, UINT n) { (void)w; (void)n; h->dwFlags &= ~(DWORD)WHDR_PREPARED; return 0; }
MMRESULT API waveOutWrite(HWAVEOUT w, LPWAVEHDR h, UINT n)
{
    (void)w; (void)n;
    g_ring = h, g_started = g_now, g_played = 0, h->dwFlags |= WHDR_INQUEUE;
    fprintf(g_log, "waveOutWrite at %llu, %lu bytes\n", (unsigned long long)g_now, h->dwBufferLength);
    return 0;
}
MMRESULT API waveOutGetPosition(HWAVEOUT w, LPMMTIME t, UINT n)
{
    (void)w; (void)n;
    t->wType = TIME_BYTES, t->u.cb = g_ring ? (DWORD)position(g_now) : 0;
    return 0;
}
MMRESULT API waveOutReset(HWAVEOUT w) { (void)w; sound_run(g_now); g_ring = NULL; return 0; }
MMRESULT API waveOutClose(HWAVEOUT w) { (void)w; sound_run(g_now); g_ring = NULL; return 0; }
MMRESULT API waveOutGetDevCapsA(UINT_PTR device, LPWAVEOUTCAPSA caps, UINT n)
{
    WAVEOUTCAPSA c = { .wMid = 1, .wPid = 1, .vDriverVersion = 0x400, .szPname = "WaveOut", .dwFormats = 0xFFF, .wChannels = 2, .dwSupport = 0x2C };
    if (device && device != (UINT_PTR)-1 && device != 0xFFFF) return 2;
    memcpy(caps, &c, n < sizeof c ? n : sizeof c);
    return 0;
}

/* ---- keys ---- */
void hle_input_key(int down, uint32_t vk, uint32_t scan)
{
    if (down) g_keys[vk] = (BYTE)(0x80 | ((g_keys[vk] & 1) ^ !(g_keys[vk] & 0x80))); else g_keys[vk] &= 1;
    const int alt = (g_keys[VK_MENU] & 0x80) != 0, extended = vk >= 0x21 && vk <= 0x28, system = alt || vk == VK_MENU || vk == VK_F10;
    const LPARAM l = (LPARAM)(1u | scan << 16 | (extended ? 1u << 24 : 0) | (alt ? 1u << 29 : 0) | (down ? 0 : 3u << 30));
    PostMessageA(g_window, system ? (down ? WM_SYSKEYDOWN : WM_SYSKEYUP) : (down ? WM_KEYDOWN : WM_KEYUP), vk, l);
}
static SHORT WINAPI h_GetKeyState(int vk) { return (SHORT)((g_keys[vk & 255] & 0x80 ? 0x8000 : 0) | (g_keys[vk & 255] & 1)); }
static SHORT WINAPI h_GetAsyncKeyState(int vk) { return (SHORT)(g_keys[vk & 255] & 0x80 ? 0x8000 : 0); }
static HHOOK WINAPI h_SetWindowsHookExA(int kind, HOOKPROC proc, HINSTANCE module, DWORD thread)
{
    if (kind != WH_KEYBOARD) return SetWindowsHookExA(kind, proc, module, thread);
    g_hook = proc;
    return (HHOOK)(uintptr_t)0x00D00001;
}
static BOOL WINAPI h_UnhookWindowsHookEx(HHOOK hook) { (void)hook; g_hook = NULL; return TRUE; }
static LRESULT WINAPI h_CallNextHookEx(HHOOK hook, int code, WPARAM w, LPARAM l) { (void)hook; (void)code; (void)w; (void)l; return 0; }
static BOOL WINAPI h_PeekMessageA(MSG *m, HWND window, UINT first, UINT last, UINT remove)
{
    if (!PeekMessageA(m, window, first, last, remove)) { clock_peek(); return FALSE; }
    if (g_hook && (remove & 1) && (m->message == WM_KEYDOWN || m->message == WM_KEYUP || m->message == WM_SYSKEYDOWN || m->message == WM_SYSKEYUP)) g_hook(0, m->wParam, m->lParam);
    return TRUE;
}

/* ---- pictures ---- */
static IDirectDrawSurface *g_primary;
static BYTE g_pixels[1024 * 768];
static uint32_t g_palette[256];
static IDirectDrawPalette *g_game_palette;
static HRESULT (WINAPI *real_SetEntries)(IDirectDrawPalette *, DWORD, DWORD, DWORD, PALETTEENTRY *);
/* Wine keeps Windows' own colours in slots a full-screen game owns on Windows, so the colours are the ones the game asked for. */
static HRESULT WINAPI h_SetEntries(IDirectDrawPalette *p, DWORD flags, DWORD first, DWORD count, PALETTEENTRY *e)
{
    if (p == g_game_palette && first < 256) memcpy(g_palette + first, e, (first + count > 256 ? 256 - first : count) * sizeof *e);
    return real_SetEntries(p, flags, first, count, e);
}
static HRESULT (WINAPI *real_Flip)(IDirectDrawSurface *, IDirectDrawSurface *, DWORD);

int hle_dd_frame(const uint8_t **pixels, int *w, int *h, int *pitch, int *bits, const uint32_t **palette, unsigned *seq)
{
    DDSURFACEDESC d = { .dwSize = sizeof d };
    const HRESULT r = IDirectDrawSurface_Lock(g_primary, NULL, &d, DDLOCK_WAIT | DDLOCK_READONLY, NULL);
    if (FAILED(r)) { fprintf(g_log, "Lock of the screen: %lx\n", r); return 0; }
    *w = (int)d.dwWidth, *h = (int)d.dwHeight, *pitch = *w, *bits = (int)d.ddpfPixelFormat.dwRGBBitCount, *seq = 0;
    for (int y = 0; y < *h; y++) memcpy(g_pixels + y * *w, (BYTE *)d.lpSurface + y * d.lPitch, (size_t)*w);
    IDirectDrawSurface_Unlock(g_primary, NULL);
    if (!g_game_palette) return 0;
    *pixels = g_pixels, *palette = g_palette;
    return 1;
}

static void put(void *at, void *to)
{
    DWORD old;
    VirtualProtect(at, sizeof to, PAGE_EXECUTE_READWRITE, &old);
    memcpy(at, &to, sizeof to);
    VirtualProtect(at, sizeof to, old, &old);
}
static HRESULT WINAPI h_Flip(IDirectDrawSurface *s, IDirectDrawSurface *target, DWORD flags)
{
    const HRESULT r = real_Flip(s, target, flags);
    if (FAILED(r)) fprintf(g_log, "Flip: %lx at %.3f s\n", r, (double)g_now / 1e6);
    g_primary = s;
    clock_flip();
    script_frame();
    return r;
}

/* IDirectDraw and IDirectDraw2 begin alike but have a method table each. */
static struct { IDirectDrawVtbl *table, real; } g_table[4];
static const IDirectDrawVtbl *real(IDirectDraw *d) { int i = 0; while (g_table[i].table != d->lpVtbl) i++; return &g_table[i].real; }
static void hook_directdraw(IDirectDraw *d);

static HRESULT WINAPI h_WaitForVerticalBlank(IDirectDraw *d, DWORD flags, HANDLE event) { (void)d; (void)flags; (void)event; clock_flip(); return DD_OK; }
static HRESULT WINAPI h_SetCooperativeLevel(IDirectDraw *d, HWND window, DWORD flags) { g_window = window; return real(d)->SetCooperativeLevel(d, window, flags); }
static HRESULT WINAPI h_CreateSurface(IDirectDraw *d, DDSURFACEDESC *desc, IDirectDrawSurface **out, IUnknown *outer)
{
    const HRESULT r = real(d)->CreateSurface(d, desc, out, outer);
    if (SUCCEEDED(r) && (*out)->lpVtbl->Flip != h_Flip) real_Flip = (*out)->lpVtbl->Flip, put(&(*out)->lpVtbl->Flip, h_Flip);
    return r;
}
static HRESULT WINAPI h_CreatePalette(IDirectDraw *d, DWORD flags, PALETTEENTRY *e, IDirectDrawPalette **out, IUnknown *outer)
{
    const HRESULT r = real(d)->CreatePalette(d, flags, e, out, outer);
    if (FAILED(r)) return r;
    g_game_palette = *out;
    memcpy(g_palette, e, sizeof g_palette);
    if ((*out)->lpVtbl->SetEntries != h_SetEntries) real_SetEntries = (*out)->lpVtbl->SetEntries, put(&(*out)->lpVtbl->SetEntries, h_SetEntries);
    return r;
}
static HRESULT WINAPI h_QueryInterface(IDirectDraw *d, REFIID id, void **out)
{
    if (id->Data1 == 0x6AAE1EC1 || id->Data1 == 0x3BBA0080) { *out = NULL; return E_NOINTERFACE; }      /* Direct3D: the runtime has none */
    const HRESULT r = real(d)->QueryInterface(d, id, out);
    if (SUCCEEDED(r) && id->Data1 == 0xB3A6F3E0) hook_directdraw(*out);
    else fprintf(g_log, "QueryInterface %08lx: %lx\n", id->Data1, r);
    return r;
}
static void hook_directdraw(IDirectDraw *d)
{
    int i = 0;
    for (; g_table[i].table; i++) if (g_table[i].table == d->lpVtbl) return;
    g_table[i].table = d->lpVtbl, g_table[i].real = *d->lpVtbl;
    put(&d->lpVtbl->QueryInterface, h_QueryInterface);
    put(&d->lpVtbl->CreateSurface, h_CreateSurface);
    put(&d->lpVtbl->CreatePalette, h_CreatePalette);
    put(&d->lpVtbl->SetCooperativeLevel, h_SetCooperativeLevel);
    put(&d->lpVtbl->WaitForVerticalBlank, h_WaitForVerticalBlank);
}
static HRESULT (WINAPI *real_DirectDrawCreate)(GUID *, IDirectDraw **, IUnknown *);
static HRESULT WINAPI h_DirectDrawCreate(GUID *id, IDirectDraw **out, IUnknown *outer)
{
    const HRESULT r = real_DirectDrawCreate(id, out, outer);
    if (SUCCEEDED(r)) hook_directdraw(*out);
    return r;
}
static HRESULT WINAPI h_DirectSoundCreate(void *id, void **out, void *outer) { (void)id; (void)out; (void)outer; return (HRESULT)0x88780078; }
static HRESULT WINAPI h_CoCreateInstance(REFCLSID id, IUnknown *outer, DWORD context, REFIID kind, void **out)
{
    if (id->Data1 == 0x47D4D946) { *out = NULL; return REGDB_E_CLASSNOTREG; }
    return CoCreateInstance(id, outer, context, kind, out);
}
static FARPROC WINAPI h_GetProcAddress(HMODULE module, LPCSTR name)
{
    if ((uintptr_t)name > 0xFFFF && !strcmp(name, "DirectDrawCreate")) {
        real_DirectDrawCreate = (void *)GetProcAddress(module, name);
        return (FARPROC)h_DirectDrawCreate;
    }
    if ((uintptr_t)name > 0xFFFF && !strcmp(name, "DirectSoundCreate")) return (FARPROC)h_DirectSoundCreate;
    return GetProcAddress(module, name);
}

/* ---- putting it all in the game's import table ---- */
static const struct { const char *name; void *to; } hooks[] = { { "QueryPerformanceFrequency", h_QueryPerformanceFrequency },
        { "QueryPerformanceCounter", h_QueryPerformanceCounter }, { "Sleep", h_Sleep }, { "GetKeyState", h_GetKeyState },
        { "GetAsyncKeyState", h_GetAsyncKeyState }, { "SetWindowsHookExA", h_SetWindowsHookExA }, { "UnhookWindowsHookEx", h_UnhookWindowsHookEx },
        { "CallNextHookEx", h_CallNextHookEx }, { "PeekMessageA", h_PeekMessageA }, { "GetProcAddress", h_GetProcAddress },
        { "CoCreateInstance", h_CoCreateInstance }, { "GetLocalTime", h_GetLocalTime }, { "GetSystemTime", h_GetSystemTime },
        { "GetSystemTimeAsFileTime", h_GetSystemTimeAsFileTime }, { "GetTimeZoneInformation", h_GetTimeZoneInformation } };

BOOL WINAPI DllMain(HINSTANCE self, DWORD why, void *reserved)
{
    (void)self; (void)reserved;
    if (why != DLL_PROCESS_ATTACH || !getenv("WINETEST_OUT")) return TRUE;
    static char shots[300], audio[300], log[300], script[1 << 16];
    const char *out = getenv("WINETEST_OUT");
    snprintf(shots, sizeof shots, "%s/shots", out), snprintf(audio, sizeof audio, "%s/a.raw", out), snprintf(log, sizeof log, "%s/hooks.log", out);
    g_log = fopen(log, "w"), g_file = fopen(audio, "wb");
    if (!g_log || !g_file) return FALSE;
    setvbuf(g_log, NULL, _IONBF, 0);
    snprintf(script, sizeof script, "%s", getenv("WINETEST_SCRIPT") ? getenv("WINETEST_SCRIPT") : "");
    g_config = (Config){ .script = script, .shot_dir = shots, .audio_out = audio };
    g_clock_virtual = 1;
    if (clock_set_date(getenv("WINETEST_DATE") ? getenv("WINETEST_DATE") : "", getenv("WINETEST_TIME"))) return FALSE;
    script_init();
    BYTE *base = (BYTE *)GetModuleHandleA(NULL);
    const IMAGE_NT_HEADERS *nt = (void *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    g_image_start = base, g_image_end = base + nt->OptionalHeader.SizeOfImage;
    const IMAGE_IMPORT_DESCRIPTOR *d = (void *)(base + nt->OptionalHeader.DataDirectory[1].VirtualAddress);
    for (; d->Name; d++) {
        const DWORD *names = (void *)(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        DWORD *slots = (void *)(base + d->FirstThunk);
        for (; *names; names++, slots++)
            for (size_t i = 0; !(*names >> 31) && i < sizeof hooks / sizeof *hooks; i++)
                if (!strcmp((char *)base + *names + 2, hooks[i].name)) put(slots, hooks[i].to), fprintf(g_log, "hooked %s\n", hooks[i].name);
    }
    return TRUE;
}
