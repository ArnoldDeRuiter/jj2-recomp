# Census: Battery Check and Jazz Jackrabbit 2

Recorded in jj1-recomp on 17 December 2026, before the split.

## Where it stands

| | Battery Check | The Secret Files | Christmas Chronicles |
|---|---|---|---|
| Lifted by `scripts/decompile.sh` | yes, 9.4 MB of C | yes, 26 MB | yes, 26 MB |
| Compiles with `-Werror` | yes | yes | yes |
| Plays on Ubuntu | yes, with sound | yes, with sound | yes, with sound |
| Same as the original in Wine | 360 pictures and 90 s of sound, to the byte | 365 pictures and 220 s of sound, to the byte | the same |
| Other targets | all build; Pi, Windows, TV and browser match Ubuntu | the same | the same |

Items 1 to 4, 6 and 9 of the list below are done for all three, and 7 did not come back with the new lifting driver.

Trial of 17 December 2026, before any permanent work. Everything ran from copies, with a throwaway host outside this repo.

## The programs

| | Battery Check | JJ2 The Secret Files | JJ2 Christmas Chronicles '99 |
|---|---|---|---|
| Program | `Battery.exe` | `Jazz2_NonPlus.exe` | `Jazz2.exe` |
| Kind | 32-bit Windows, 1998 | 32-bit Windows, 1999 | 32-bit Windows, 1999 |
| Code | 282 KB | 786 KB | 786 KB |
| Functions lifted | 2,024 | 6,273 | 6,226 |
| Instructions not translated | 0 | 0 | 0 |
| Music library | Galaxy 4.00 | Galaxy 5.0a | Galaxy 5.0a |

All three are built on one engine, which calls itself GRADE. JJ2+ is out of scope: it patches the running program.

## What the trial showed

pcrecomp's 32-bit lifter and its Windows layer (`runtime/win32hle`, on SDL2) were used at the pinned commit, as a 64-bit
Linux program.

- Battery Check reaches its menu, starts the first level and plays with scripted keys. Its log has the lines the same
  program wrote on Windows.
- The Secret Files shows its whole intro. Its menu and levels were not reached.
- Christmas Chronicles was lifted, not compiled or started.
- There was no sound in either, and nothing has been compared with the original yet.

## What is missing

1. **The mixer.** Galaxy copies ready-made routines out of the program into memory, fills in table addresses, and jumps
   there. The routines are fixed, so they can be lifted ahead of time, with the filled-in addresses read from the copy. A copy
   that differs from what was lifted must stop the program. JJ2's 5.0a needs the same for its own routines.
2. **Windows calls.** 17 of Battery Check's are missing, and JJ2 needs two more. The keyboard hook is accepted but never
   called, and both games read all their keys through it.
3. **Processor identity.** CPUID answers garbage outside Windows, and the games pick their mixer by it. It must be fixed, so
   every target runs the same routines.
4. **Size.** Battery Check gives 42 MB of C and JJ2 170 MB, because a routine with many entries is written out once for each.
   One body with several entries is needed before the Raspberry Pi, TV and browser can build it.
5. **Memory.** The layer reserves 4 GB of address space. The TV and the browser are 32-bit and need a smaller block.
6. **Warnings.** The generated C was compiled with warnings off. The `-Werror` rule still has to be met.
7. **Function finder.** One JJ2 call leads outside the program: data taken for code.
8. **Floating point.** The x87 is 80-bit and the lift uses 64-bit. Whether that shows is for the comparison to tell. So
   far it does not: x87 `fsin` and `fcos` in place of the C library's change nothing in the tests.
9. **Time.** The games read the real clock. Comparing needs a virtual one, as in jj1-recomp.

## The reference

The original runs in Wine 8 in a container without network (`tools/winetest/`): see decision 4. `make wine-test` plays
`tests/battery-check.txt` in both and compares every picture and the sound.

## Still open

- **Joining a game found on the real list server** is not tried. The list itself, play on a local network, and through a list server of our own, work.
