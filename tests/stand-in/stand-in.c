/* A small Windows program of our own, for tests without any part of a game: GitHub compiles it, lifts it as it would a game, and plays it on every target.
   It does what the games do: a full screen of 256 colours that flips, a sound buffer that goes round, keys, a joystick, files and floating point. */
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <mmsystem.h>
#include <ddraw.h>

enum { WIDTH = 640, HEIGHT = 480, BOX = 32, RATE = 22050, SAMPLES = RATE };
static short g_sound[SAMPLES * 2];
static unsigned char g_bar[64];

void *memset(void *to, int value, size_t n) { for (unsigned char *p = to; n--;) *p++ = (unsigned char)value; return to; }

static LRESULT CALLBACK on_message(HWND window, UINT message, WPARAM w, LPARAM l)
{
    if (message == WM_KEYDOWN && w < sizeof g_bar) g_bar[w]++;            /* by message, beside the state of the keys below */
    return DefWindowProcA(window, message, w, l);
}

typedef HRESULT (WINAPI *Create)(GUID *, IDirectDraw **, IUnknown *);

static void fail(UINT step) { ExitProcess(100 + step); }

/* A file of the player's that is written, read back and must be the same. */
static int files_work(void)
{
    char text[8] = "stand-in", back[8] = { 0 };
    DWORD n;
    HANDLE f = CreateFileA("saved.dat", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE || !WriteFile(f, text, 8, &n, NULL)) return 0;
    CloseHandle(f);
    f = CreateFileA("saved.dat", GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE || !ReadFile(f, back, 8, &n, NULL)) return 0;
    CloseHandle(f);
    for (int i = 0; i < 8; i++) if (back[i] != text[i]) return 0;
    return 1;
}

static void sounds(HWAVEOUT *out, WAVEHDR *header)
{
    WAVEFORMATEX format = { WAVE_FORMAT_PCM, 2, RATE, RATE * 4, 4, 16, 0 };
    double a = 0, b = 1;                             /* a sine and a cosine, turned a little further for every sample */
    for (int i = 0; i < SAMPLES; i++) {
        const double turn = 0.1253 + i * 0.000002, next = a + b * turn;
        b -= next * turn, a = next;
        g_sound[2 * i] = (short)(a * 6000), g_sound[2 * i + 1] = (short)(b * 6000);
    }
    header->lpData = (char *)g_sound, header->dwBufferLength = sizeof g_sound, header->dwFlags = WHDR_BEGINLOOP | WHDR_ENDLOOP, header->dwLoops = 0xFFFFFFFF;
    if (waveOutOpen(out, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL)) fail(1);
    if (waveOutPrepareHeader(*out, header, sizeof *header) || waveOutWrite(*out, header, sizeof *header)) fail(2);
}

static void draw(unsigned char *to, int pitch, int x, int y, int shade, unsigned frame)
{
    for (int row = 0; row < HEIGHT; row++, to += pitch)
        for (int column = 0; column < WIDTH; column++) {
            const int inside = column >= x && column < x + BOX && row >= y && row < y + BOX;
            const float dx = (float)(column - 320), dy = (float)(row - 240);
            to[column] = (unsigned char)(inside ? shade : row < 8 && column / 10 < 64 ? g_bar[column / 10] * 40 : (int)((dx * dx + dy * dy) * 0.004f) + (int)frame);
        }
}

void start(void)
{
    const HINSTANCE self = GetModuleHandleA(NULL);
    WNDCLASSA class = { 0 };
    IDirectDraw *dd;
    IDirectDrawSurface *front, *back;
    IDirectDrawPalette *palette;
    PALETTEENTRY colours[256];
    DDSURFACEDESC d;
    HWAVEOUT out;
    WAVEHDR header = { 0 };
    int x = 100, y = 100, shade = 255;

    class.lpfnWndProc = on_message, class.hInstance = self, class.lpszClassName = "stand-in";
    if (!RegisterClassA(&class)) fail(3);
    const HWND window = CreateWindowExA(0, "stand-in", "Stand-in", WS_POPUP | WS_VISIBLE, 0, 0, WIDTH, HEIGHT, NULL, NULL, self, NULL);
    const Create create = (Create)(void *)GetProcAddress(LoadLibraryA("ddraw.dll"), "DirectDrawCreate");
    if (!window || !create || create(NULL, &dd, NULL)) fail(4);
    if (IDirectDraw_SetCooperativeLevel(dd, window, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN) || IDirectDraw_SetDisplayMode(dd, WIDTH, HEIGHT, 8)) fail(5);
    memset(&d, 0, sizeof d);
    d.dwSize = sizeof d, d.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT, d.dwBackBufferCount = 1;
    d.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX;
    if (IDirectDraw_CreateSurface(dd, &d, &front, NULL)) fail(6);
    DDSCAPS caps = { DDSCAPS_BACKBUFFER };
    if (IDirectDrawSurface_GetAttachedSurface(front, &caps, &back)) fail(7);
    for (int i = 0; i < 256; i++) colours[i] = (PALETTEENTRY){ (BYTE)i, (BYTE)(i * 3), (BYTE)(255 - i), 0 };
    if (IDirectDraw_CreatePalette(dd, DDPCAPS_8BIT | DDPCAPS_ALLOW256, colours, &palette, NULL) || IDirectDrawSurface_SetPalette(front, palette)) fail(8);
    if (!files_work()) fail(9);
    sounds(&out, &header);

    for (unsigned frame = 0;; frame++) {
        MSG m;
        JOYINFOEX joystick = { .dwSize = sizeof joystick, .dwFlags = JOY_RETURNALL };
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT) ExitProcess(0);
            TranslateMessage(&m), DispatchMessageA(&m);
        }
        x += (GetAsyncKeyState(VK_RIGHT) < 0) * 4 - (GetAsyncKeyState(VK_LEFT) < 0) * 4;
        y += (GetAsyncKeyState(VK_DOWN) < 0) * 4 - (GetAsyncKeyState(VK_UP) < 0) * 4;
        if (!joyGetPosEx(0, &joystick)) {
            x += ((int)joystick.dwXpos - 32768) / 5000, y += ((int)joystick.dwYpos - 32768) / 5000;
            shade = 255 - (int)joystick.dwButtons * 24;
        }
        memset(&d, 0, sizeof d);
        d.dwSize = sizeof d;
        if (IDirectDrawSurface_Lock(back, NULL, &d, DDLOCK_WAIT, NULL)) fail(10);
        draw(d.lpSurface, d.lPitch, x, y, shade, frame);
        IDirectDrawSurface_Unlock(back, NULL);
        if (IDirectDrawSurface_Flip(front, NULL, DDFLIP_WAIT)) fail(11);
    }
}
