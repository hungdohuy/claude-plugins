---
name: switch-homebrew
description: Build, port, test, package and debug games for Nintendo Switch homebrew (Atmosphère, .nro and .nsp), with a working starter game, a compiler downloader, an emulator for checks and an .nsp maker. Use this whenever the user wants a game or app on their Switch, mentions .nro, .nsp, Atmosphère, Hekate, hbmenu, DBI, libnx, devkitPro or prod.keys, wants to port a web or PC game to the Switch, or reports that a homebrew game shows a black screen, closes, or gives an error such as 2128-0007, even if they do not say "homebrew".
---

# Games for Nintendo Switch homebrew

This comes from a finished project: a 3D web game rebuilt in C++ for a real Switch, with four-player split screen and online play. The first
version took six rounds with the user before it ran, because each fault only showed on the console. The starter game holds all those fixes, so begin with it.

| Need | Where |
|---|---|
| A game that already runs: log, crash report, memory limit, screen, sound, all controllers, 1 to 4 player split screen | `assets/starter/` |
| The compiler, when devkitPro's site is blocked | `scripts/get-toolchain.py` |
| Run the real console program on a PC | `scripts/emulate.py`, `scripts/check-shaders.py` |
| Installable `.nsp` from any `.nro` | `scripts/make-nsp.py` |
| Buttons the player can change, with a drawing of their controller | `assets/controls/`, see `references/game-guide.md` |
| Online play: WebSocket, JSON, encrypted connection | `assets/online/`, see `references/game-guide.md` |
| Black screen, crash, error number, reading `log.txt` | `references/troubleshooting.md` |
| Telling the user how to copy, start and install | `references/install.md` |
| Memory, graphics, split screen, controllers, porting a web game, tile | `references/game-guide.md` |

## Way of working

1. **Start from the starter.** Copy `assets/starter/` into the project (a folder like `switch/` when it is a port). Set `NAME`, `TITLE`, `AUTHOR`,
   `VERSION` and `TITLE_ID` in the Makefile. Pick ten random hex digits for the ID and never change it after the first release: the console knows the
   game by it. Replace `icon.jpg` (256×256 baseline JPEG, the name readable at small size).
2. **Get the compiler** unless `$DEVKITPRO` is set: `python3 scripts/get-toolchain.py <folder outside the repository>`, about a minute.
3. **Write the game in `game.cpp` and new files beside it**, against the small interface in `game.h`. Keep everything that touches the console in
   `platform_switch.cpp`. The same game code then runs on Linux, where a check takes seconds instead of a round with the user.
4. **Check on the PC first** (`apt-get install libegl-dev libgles-dev zlib1g-dev` if headers are missing): `make -j4 linux asan`, then `shots` and look at the
   pictures, then `soak` in both builds (ASAN_OPTIONS=detect_leaks=0 if a pool stays alive at exit). Extend `platform_linux.cpp` as the game grows: a test pilot that plays every level is worth its cost.
5. **Check the console program**, before every version the user gets:

       pip install unicorn pyelftools
       HEAP=0xCC00000 APPLET=2 python3 scripts/emulate.py build/NAME.elf romfs 60            # opened from the album: little memory
       NSO=1 DOCK=1 PRESS=4 SHADERS=sh python3 scripts/emulate.py build/NAME.elf romfs 60    # installed, television, four players
       python3 scripts/check-shaders.py sh
       KEYS=1 python3 scripts/emulate.py build/NAME.elf romfs 40                             # every button on five kinds of controller, after changes to poll()

   Good is `END exit`, `gl errors 0`, and no bad shader. This finds nearly every fault that cost a round with the user last time.
6. **Hand over** the `.nro` first (quickest to try), then the `.nsp`. Raise `VERSION` for every build the user gets, since the log shows it and otherwise
   nobody knows which build ran. Keep the `.elf` of each one: crash addresses only make sense with it.
7. **When something fails on the console, ask for `log.txt`** (`switch/NAME/log.txt` on the SD card, a photo is fine) before guessing.

## Rules that prevent the known faults

- **No early `return` in a shader's `main()`.** The console's compiler turns it into an instruction that hangs the graphics chip. PCs and emulators draw it without complaint, so only `check-shaders.py` shows it.
- **Never take the whole memory.** An installed game gets 3 GB by default and the system's applet manager then crashes (2128-0007). The starter sets `__nx_heap_size` to 1 GB.
- **Opened from the album a game has about 200 MB**, and the graphics driver with its window uses about half. Fit in it, or say on the screen how to start with full memory.
- **Check every framebuffer and texture for errors when it is made.** Out of memory gives a silent black screen, not a crash.
- **Say on the screen why a start failed.** `appInit` returns a sentence for the player; the starter shows it.
- **Online play stays on a thread of its own**, so a slow network never holds up a frame.

## Keys, and what not to do

An `.nsp` has to be encrypted with keys from the user's own console. Never fetch or supply Nintendo keys, and never ask the user to send `prod.keys`: give them
`make-nsp.py`, which runs on their computer and keeps the keys there. Check the package here with made-up keys. This skill is for the user's own games, not for
copies of commercial ones, and a port needs the right to use the original's art and code.

## Being honest about what is checked

A PC build, the emulator and hash checks do not prove that a game works on a console. Say plainly what ran where. Never seen on a real console so far: this
starter as it is, online play, and the page for changing buttons. The full game with the same start-up, memory, screen, sound and handheld code does run on one (see `references/install.md`).
Speed, rumble, the sideways Joy-Con and television output still need the user's eyes.

## Keep this skill growing

This skill is kept in the repository `hungdohuy/claude-plugins`, under `plugins/switch-homebrew/`. An installed copy is replaced by updates, so change it there and raise `version` in `plugin.json`.
That repository is public: leave out anything about the user, their console or a private project. When a new game teaches something, add it: a symptom and its cause to `references/troubleshooting.md`, a fix to the starter, "seen on a real console" where it now is.
