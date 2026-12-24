# Tasks

- [x] **Battery Check on Ubuntu.** Plays with sound and keys; `make wine-test` matches the original.
- [x] **Jazz Jackrabbit 2: The Secret Files on Ubuntu.** `make wine-test` matches the original.
- [x] **The Christmas Chronicles on Ubuntu.** `make wine-test` matches the original.
- [x] **Every target.** `make targets`: Raspberry Pi, Windows, TV and browser match Ubuntu; Switch and macOS build.
- [ ] **Real machines**, done by the owner: Raspberry Pi, webOS TV, Switch, a Mac.
- [x] **Game controllers**, up to four: the games' own joystick support, and keys in the menus (decisions, section 4).
- [x] **Network play** in JJ2 over TCP/IP: hosting, joining by address and finding a game on the local network
  (`make network-test`; decisions, section 4). Windows and Ubuntu play together.
- [ ] **Internet play.** The game asks a list server of 1998, `list.jazzjackrabbit.com`, for games. Nobody has tried it.
- [ ] **Network play in the browser**: a page cannot open sockets, so the game starts without a network there.
- [x] **CI.** GitHub lifts, builds and plays a stand-in of our own on every target (`tests/stand-in`).
