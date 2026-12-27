# Making the game

Contents: Memory · Graphics · Split screen · Controllers · Sound · Online play · Porting a web game · Tile · Checks that paid off

## Memory
The empty starter already uses about 100 MB at 720p and 126 MB at 1080p, nearly all of it the graphics driver and its buffers. From the album that leaves about 100 MB for the game. What helped: textures made with `glTexStorage2D` and
filled in strips, not unpacked whole; 720p and 2 samples of edge smoothing when `fullMemory()` is false; one drawing buffer shared by all split-screen views.
The emulator's `MEM=1` names whoever asks for a lot, and "heap top touched" is the highest use.

## Graphics
- OpenGL ES 3.0 through Mesa. WebGL 2 shaders carry over nearly unchanged with `#version 300 es`. Desktop OpenGL and Vulkan are not there.
- The window has a fixed size of 1920×1080 and handheld mode shows its top 1280×720. OpenGL counts from the bottom, so draw at `screen.y0`. Forgetting it shifts the picture only in handheld mode: check with `SIZE=360 build/pc/NAME shots <folder>`.
- The processor is slow, so draw calls cost more than triangles. Merge what stands still. 200 to 250 calls a frame alone and up to 900 with four views were planned for; the real speed is not measured yet.
- Lower the drawing scale by itself when frames take too long, and enlarge at the end.
- Leave out things small on the screen in quarter views.

## Split screen
Decide early, since adding it later meant touching every file. Give each player their own camera, input, weapons, lives and messages; share the enemies, shots and score. Search for every place that assumes "the player".
Layout: full, two halves stacked, quarters; with three players the free quarter shows a shared map. The world moves once per frame and is then drawn once per view. Menus: the first player leads, others join with A.
A controller that goes to sleep must pause that player, not steer into a wall.

## Controllers
The starter covers handheld, two Joy-Con, Pro Controller and one Joy-Con on its side for eight wireless players. The console reports a sideways Joy-Con as if it were upright; `poll()` turns it. One Joy-Con has a single stick and
SL/SR in place of ZL/ZR, so every action needs a place there too. `hidLaShowControllerSupport` opens the system's pairing screen, `swkbd` the keyboard.

## Sound
48 kHz stereo in blocks of 512 from a thread of its own. Share data with the game only through a lock or atomics, and never wait in there. Make sounds in advance; computing `sinf` for every sample of several voices is slow.

## Online play
`assets/online/` is a WebSocket client with a small JSON reader and writer. It was checked between PC builds, a web page and a live server, and compiles for the console; **no real console has connected with it yet**.
1. Copy the files into `src/`. In `platform_switch.cpp`, include `<cerrno>`, `"link.h"`, `"roots.h"`, `"sock.inc"`, define `SERVER`, and include `sock_switch.inc` before the main loop. In `platform_linux.cpp`, the same with `<mutex>`, `<thread>`, `<chrono>` and `sock_linux.inc`.
2. `wire::open("/room/CODE")`, `wire::send(text)`, `wire::next(news)` in every frame, `wire::quit()` before the end of the program. It sends the text `ping` every 20 seconds. `wire::look()` asks `/rooms` over plain HTTPS.
3. The PC build talks without encryption to `SERVER=127.0.0.1:port`, so two of them can meet on a local server.

The console checks the server's certificate and name; `roots.h` adds public root certificates it may lack. Do not switch those checks off when a connection fails: the usual cause is a wrong date on the console. The log says which step failed.
A console sends no `Origin` header, so a server that only accepts its own web page would refuse it. Speaking the same messages as the web version lets both play together. A server that only passes messages on, with one player's machine as the host, keeps it
simple (a Cloudflare Worker with a Durable Object per room did the job). Online, pausing must not stop the world.

## Porting a web game
- Running the JavaScript on the console is too slow, since there is no fast engine for it. Rewrite the rules in C++, one source file at a time, with the same names, so later changes are easy to carry over.
- Do not redo the art. Run the original page in a headless browser and write its models, textures, fonts and sounds into one file in `romfs/`; run that step again when the web game changes.
- Keep the original's order of random numbers and fixed time step. Then the same seed plays the same game, and a comparison of old and new shows every slip.
- Three.js: note which objects use the rotation order YXZ, and that its matrices are column by column.

## Tile
256×256 baseline JPEG without progressive mode, at most 128 KB. Draw it large and shrink it. Put the name inside, large, and look at it at 100 pixels: that is how the HOME menu shows it. The same picture can serve the web version, with extra
margin for round phone icons.

## Checks that paid off
- A test pilot flying every mission, level and player count with fixed seeds, comparing results between versions.
- Random buttons with controllers coming and going (`soak`), also in the memory-checked build.
- Pictures of every screen at three sizes, looked at one by one.
- For online: both sides as host, late joining, the host leaving, the server stopping, a full room.
