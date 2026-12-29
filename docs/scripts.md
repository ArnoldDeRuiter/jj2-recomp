# Scripts

`--script` takes items separated by commas, each `MILLISECONDS:WHAT`. Times are the game's own clock, not the wall
clock's: with a script the clock is virtual, so every run gives the same pictures and sound.

| Item | Effect |
|---|---|
| `32000:enter` | Press a key and let go 80 ms later |
| `32000:right*1500` | Hold it for 1500 ms |
| `32000:shot` | Save the next picture |
| `32000:film*500` | Save every picture for 500 ms |
| `32000:poke=004A1C20=02` | Write bytes (hex, in memory order) at a 32-bit address |
| `32000:wait=004A1C20=05` | Hold everything after this item until those bytes are there; fails after a minute |
| `32000:pad=a*200` | Hold a controller's button: `a b x y lb rb lt rt ls rs back start up down left right`; `pad=2a` is the second controller. `make wine-test` gives the original the same controller |
| `32000:end` | Stop |

Keys: `enter space esc up down left right ctrl alt shift tab y n p f1 f2 f3 f8 f10 1 2 3 4`. Leave Alt out of tests
compared with Wine: on Windows a lone Alt opens the window's menu (decisions, section 4).

`--realtime` plays a script on the real clock, with window and sound, to try the live path. `--date YYYY-MM-DD` and
`--time HH:MM:SS` set the clock the game sees; the Christmas Chronicles places its snow by it.
