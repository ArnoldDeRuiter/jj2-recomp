# Decisions

This repository was split from [jj1-recomp](https://github.com/ArnoldDeRuiter/jj1-recomp) on 2026-12-20, where the
work began; its history stays there.

## 1. Build on pcrecomp, pinned; write our own runtime

[pcrecomp](https://github.com/sp00nznet/pcrecomp) (MIT) lifts 32-bit x86 to C and brings a Windows layer on SDL2
(`win32hle`). `scripts/decompile.sh` fetches the commit in `versions/pcrecomp.pin`, and `tools/lift.py` drives its
lifter. Our runtime sits in front of its layer where the games need something else. Lifter fixes go upstream.

## 2. Licences

MIT: the tools, the runtime and everything else here (`LICENSE`). pcrecomp, fetched and not copied, is MIT too, and
parts of it are compiled into a built game, so its notice goes with any binary.

## 3. No silent fallbacks

A Windows call nobody answers stops the game when it is made, naming it. So does a jump to an address that was not
lifted.

## 4. The runtime

Battery Check and Jazz Jackrabbit 2 are 32-bit Windows programs on one engine, GRADE, with the Galaxy music library.
They share `runtime/`, the lift and the comparison; only their data and test scripts differ.

- **pcrecomp's Windows layer is used as it is**, compiled from `third_party/` with warnings off, as a library. Where it
  falls short our runtime answers first, since the first answer registered for a name wins: time, `waveOut`, the keyboard
  hook and a few drawing calls for window frames nobody sees. Its clock, its sleeps in `WaitForVerticalBlank` and its
  answer for unknown addresses are renamed at compile time and replaced. The generated C keeps `-Werror`.
- **A call nobody answers stops the game when it is made**, naming it. Battery Check imports a network call that
  pcrecomp lacks; the game starts, and stops only if it ever calls it.
- **The mixer.** Galaxy copies routines into memory and fills in addresses and shift counts. They are lifted at their
  original place, with those values read from memory. A jump into memory is matched against the routines: everything but
  the filled-in bytes must be the same, or the game stops. A single `RET` is an empty mixing stage.
- **One function body, several entries.** pcrecomp writes a routine out again for each of its entries. The lifter joins
  them: Battery Check went from 42 MB of C to 9.4, Jazz Jackrabbit 2 from 170 to 26.
- **The same path on every machine.** The processor is a Pentium MMX, whatever the host is, so the same mixer runs
  everywhere. DirectSound is absent, also through COM, where JJ2 looks for it, so the games use `waveOut`: one looping
  buffer the game mixes ahead into.
- **An 8-bit screen.** `GetSystemPaletteEntries` gives Windows' 20 fixed colours, as Windows does in 8-bit modes. JJ2
  puts them in its palette, and pcrecomp, which answers as a true-colour screen, left them black.
- **Settings** the games keep in the registry are saved in `registry.txt` in the save folder.
- **Your own copy** is never changed: pcrecomp reads and writes through the save folder, but moved and deleted files in the
  game folder, so `runtime/files.c` replaces both.
- **Time** is virtual in scripted runs, as in [jj1-recomp](https://github.com/ArnoldDeRuiter/jj1-recomp): reading the clock moves it 2 µs, a flip moves it to the
  next 1/60 s, and timers run on the game's thread when it waits or flips. Asking for a message moves it 10 µs only when
  there is none: how many messages a window gets depends on the system, not on the game. Live, it is the real clock.
  The date is the one `--date` and `--time` give, or the start of the run, and moves with that clock, in UTC. The
  Christmas Chronicles seeds its snow from it.
- **Drawing stays on the window's thread.** JJ2 starts a thread of its own that waits in `GetMessageA`, and pcrecomp
  pumps the screen from any thread that waits. With OpenGL that moved the window's context to the other thread and
  the window stayed black. The runtime puts guarded hooks in place of pcrecomp's pump and GDI hooks after the window
  opens, so only the window's thread draws.
  Keys reach the keyboard hook when the game takes them from its messages, as on Windows.

**The reference is Wine.** `tools/winetest/` builds a `winmm.dll` that the original loads instead of Windows' own. It
compiles `runtime/time.c` and `script.c` unchanged, so both sides run on the same clock and script, and it hooks the
few other calls in the program's import table. Three things make Wine behave like a PC of the time:

- a virtual desktop, which offers 8-bit screen modes; a bare X server offers only its own, and the game then runs in a
  window;
- Direct3D refused, as the runtime has none;
- the colours taken from what the game asks for, not read back: Wine keeps Windows' own colours in palette slots a
  full-screen game owns on Windows;
- no Alt in scripts. On Windows a lone Alt opens the window's menu and the game stands still until the next key; the
  runtime does not have that menu. The game does not use Alt.

The CPU, Windows version and network the game logs differ; nothing it shows or plays does.

**Game controllers.** The games know four joysticks themselves (`joyGetPosEx`) and give a lone player the first one
beside the keyboard, so in a level `runtime/pad.c` shows a controller as such a joystick. Their settings take joystick
button 1 to fire, 2 to jump, 3 for the next weapon and 7 to run; X or the right trigger, A, Y or the right shoulder,
and B or the left trigger send those, so nothing has to be set up, and the game's own Controls screen can still change
it. The menus do not read a joystick: there the controller presses keys. Which of the two applies follows from
the games: they read a joystick only while a level runs, or in their Controls screen to choose a button. The games look for joysticks
only at the start and as a level begins, so in live play the first is always there, at rest until one is plugged in.
`make wine-test` plays `tests/ID-pad.txt` with the same controller shown to the original in Wine.

**Network play.** `runtime/net.c` answers Winsock with the host's own sockets. pcrecomp's version could neither accept a
call nor send the messages the games wait for (somebody calls, the call was answered, the other side left), and has no
network at all on Windows. A socket's news is posted once and again after the game reacted, as Winsock does. IPX is
refused, as every Windows since Vista does; the menus offer TCP/IP beside it. Names are looked up on a thread of their
own, so the game does not stand still. `make network-test` lets one copy host a battle and another join it.

**Internet Play** works by a list server. A host connects to port 10054 and sends 42 bytes: its port (low byte first, as
everywhere here), its name in 33 bytes, players, most players, the kind of game and the version; two bytes follow whenever
the players change, and it is listed while it stays connected. A player connects to port 10053 and gets entries of a length
byte, the address backwards, the port and the name. `tests/list_server.py` does this; the test runs the games unchanged in a
container where the names of 1998 lead to it. The game's network thread ignores data for a connection its main thread has
not listed yet, and Winsock tells of data only once: a list server that answered within milliseconds was never heard, three
times out of three. `net.c` tells again after 100 ms.

**In a page** there are no sockets. `runtime/net_page.c` offers the few calls `net.c` uses and sends them over one WebSocket to
`scripts/serve.py`, which opens the real ones. It does so only for the page it serves itself (it checks `Origin` and `Host`), as any
site can reach a server on this machine. What arrives is noted in the game's memory, so asking for news costs nothing. The
relay leaves TCP's bundling of small messages on, as the other targets do: with it off, two messages reached the guest in one
piece and the 1998 code never answered.

**Extras (F8).** `runtime/extras.c` holds the lists, `runtime/menu.c` draws them over a copy of the picture, so the game never sees the menu.

- Both games are the same engine; the Christmas program's data lies 0xC0 lower, and three of its functions elsewhere. `programs[]`
  knows them by the program's own name, so any other program has no menu.
- A level opens as the cheat `jjnext` does it: the name of the next level, then the state that ends this one. Levels whose file
  is missing are left out.
- A thing is made as the cheat `jjbird` makes a bird: `add_object`, at a place before the player. A level loads only the sprites it
  uses, so the missing set is loaded first. The game numbers each kind's pictures from where its set landed, and does so only at the
  start of a level; the menu runs those two functions again. Without it most things were made but could not be seen.
- A boss stands still until the player reaches its door in the level; the menu sets the same flag.
- Left out, as the program holds only a shell of them: **Tweedle** and the butterfly (pictures, but their code ends after
  the first step), the bees (an empty function), and the TNT power-up (no picture in the table). Six more numbers from the level
  editor's list have no code at all: Bilsy at Christmas, the frog morph, the laser shield, most ammunition, automatic fire, and the spring on a cord.
- `Arace2` (Spooky Sprint) is not in the list: its set of tiles does not come with the game, which then ends with an error of its own.

**Other targets.** The games build for every target from the same `runtime/`; each target that runs here
(Raspberry Pi and the TV under qemu, Windows under Wine, the browser in Chrome) must give the same pictures and sound as
Ubuntu, byte for byte (`make targets`). What each needed:

- **One kind of function.** A body shared by several entries took its entry as an argument; wasm's tail calls need
  every lifted function to be `void(void)`. The entry now goes through `g_join_entry`, set by the entry's stub just
  before it jumps into the body. One thread runs lifted code at a time (pcrecomp's machine lock), so nothing comes
  between the two.
- **Windows as host.** pcrecomp's `win32hle/win/` gives the POSIX the layer needs (`mmap` on `VirtualAlloc`). Its
  shared globals are weak symbols; in Windows objects each file would keep its own copy, so the processor's flags and
  the import test did not cross between files. They are compiled as `selectany`, which keeps one copy, as MSVC does.
  pcrecomp's overlay only takes paths that start with `/`, so on Windows the games wrote their settings and logs into
  the game folder; `runtime/windows_paths.c` wraps its two path lookups and sends those writes to the save folder.
- **32-bit ARM, the TV.** A guest address is a host address there: the program is position-independent, so it loads
  high and leaves the games' `0x400000` free. x86 reads 64-bit and floating-point values at any address, and 32-bit
  ARM faults on unaligned ones, so `machine.h` gives the lift alignment-free versions of those reads on ARM.
- **The browser.** A guest address is a place in wasm memory, so the program's own data, stack and heap start at
  16 MB (`GLOBAL_BASE`), above the games' images; without it the game's image and the program's stack overlapped, and
  only the Christmas Chronicles showed it. Threads get 4 MB of stack: lifted calls nest deeply, and wasm does not stop
  a stack that overflows.
- **The page stays free.** The game ran on the page's own thread and never returns, so a page with a picture hung; the tests
  had only used `--headless`. It now runs in a worker (`PROXY_TO_PTHREAD`), as in jj3-recomp.
- **The Switch** has no `mmap`. The guest's memory is one 320 MB block from the heap, with the games' own
  reservations kept inside it (`hle_vm_any_hi`); they use under 64 MB. The same block passes the Wine comparison on
  Ubuntu. It cannot be run here: the Switch is on the owner's hardware checklist.
- **macOS** builds off the Mac against a stub of the system's `libobjc` (`cmake/targets/macos-stubs/`): pcrecomp's
  screen asks AppKit for full screen. On a Mac it links the real one.
- **Speed.** pcrecomp has switches, now on for every target (`runtime/CMakeLists.txt`), that keep the x86's registers in
  a function's own variables between calls. The guest's memory starts at a fixed address on 64-bit Linux and at 0 in
  32-bit programs; Windows, macOS and the Switch keep the address in a variable, as a fixed one might be taken there.
  The JJ2 test script, 220 seconds of the game, went from about 21 to 17 seconds of processor time on a laptop.
  `RECOMP_X87_LOCAL` stays off: it needs the floating-point slots written as `_ST(i)`, which `tools/lift.py` does not do,
  and without that the games lose their pictures. With them written so it saved another 3 to 10%, not worth lifting every
  game again.
- **X11 screens smaller than the window.** The games open a 1280x960 window. SDL fences the mouse in on X11 with
  XFixes barriers, and one past the screen's edge is a BadValue that ended the program at once on a 1280x800 screen.
  `runtime/mouse.c` leaves the rectangle out there; the window's grab still holds the mouse.
- **Looking for messages.** `next_message` in pcrecomp's `user32.c` walks through all 2048 windows there can be, 1.7 MB, each time the
  game asks for a message, some 2600 times a second. That was 63% of the processor time of the JJ2 test script. The build now
  compiles a copy of that file with room for 256 windows; the checkout stays as it is. On a laptop the script went from 20.4 to
  9.4 seconds of processor time, with the same pictures and sound.
- **The TV's processor.** The webOS toolchain builds for a Cortex-A9 unless told otherwise. `cmake/targets/webos.cmake` asks for a
  Cortex-A53, which the 64-bit TVs all are or can do; `-DWEBOS_CPU=cortex-a9` gives the old build.
