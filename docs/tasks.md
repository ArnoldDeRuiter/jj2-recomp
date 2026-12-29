# Tasks

- [x] **Battery Check on Ubuntu.** Plays with sound and keys; `make wine-test` matches the original.
- [x] **Jazz Jackrabbit 2: The Secret Files on Ubuntu.** `make wine-test` matches the original.
- [x] **The Christmas Chronicles on Ubuntu.** `make wine-test` matches the original.
- [x] **Every target.** `make targets`: Raspberry Pi, Windows, TV and browser match Ubuntu; Switch and macOS build.
- [ ] **Real machines**, done by the owner: Raspberry Pi, webOS TV, Switch, a Mac.
  On the TV also the USB stick, and Homebrew Channel linking it into the app's folder when the app does not see it (rooted TV).
- [x] **Game controllers**, up to four: the games' own joystick support, and keys in the menus (decisions, section 4).
- [x] **Network play** in JJ2 over TCP/IP: hosting, joining by address and finding a game on the local network
  (`make network-test`; decisions, section 4). Windows and Ubuntu play together.
- [x] **Internet play** through a list server of our own (`tests/list_server.py`, `make network-test`).
- [x] **The real list server**, `list.jazzjackrabbit.com`, still answers (2026-12-29): the game shows its list. Joining a game found there is not tried.
- [x] **Network play in the browser**, through `scripts/serve.py` (`make browser-network-test`).
- [x] **CI.** GitHub lifts, builds and plays a stand-in of our own on every target (`tests/stand-in`).
