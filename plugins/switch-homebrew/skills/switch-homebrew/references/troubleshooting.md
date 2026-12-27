# When it does not work on the console

Ask for `switch/NAME/log.txt` first. Each start adds a block, and every line is on the card at once, so the last line is where it stopped.

## What the user sees

| On the console | Likely cause | What to do |
|---|---|---|
| Opened from the album: black screen, the log looks normal and says `applet type 2` | Out of memory: textures loaded, but the drawing buffers did not fit | Use less memory, or start with full memory (`install.md`). Repeat it with `HEAP=0xCC00000 APPLET=2` |
| Full memory: "The software was closed because an error occurred", no file in `atmosphere/crash_reports`. From the album: black | The graphics chip stopped. The system closes the game, so there is no crash report | Log says `NO ANSWER` or `GRAPHICS FAULT` with the drawing step. Run `check-shaders.py`; look at that step's shader first |
| Installed `.nsp`: error 2128-0007, program 0100000000000023 | The applet manager found no memory left, because the game took all of it | `__nx_heap_size` at 1 GB or less. The `.nro` can work while the `.nsp` fails, since the menu decides the memory there |
| Installed `.nsp` does not start, or "corrupted" | Signature patches missing or older than the Atmosphère version; or wrong keys | Update the patches after each system update. Make the `.nsp` again with keys from this console |
| The log has `CRASH` | A fault in the program | See below |
| The log has `STOPPED by svcBreak` | libnx or the C library gave up; `result` says why, `called from` says who | `addr2line` on the address |
| No log at all | The game did not reach `main`, or the file is not in `switch/NAME/` | Copy it again, compare sizes |
| The log shows an old version | The copy failed, or the old file is still there | macOS Finder: see `install.md` |

## Reading a crash

Addresses are offsets into the `.elf` of exactly that version:

    $DEVKITPRO/devkitA64/bin/aarch64-none-elf-addr2line -Cfe build/NAME.elf 0x1234 0x5678

Start with `pc`, then `lr`, then the `stack` lines from the top. `far` is the address it touched: a small number is a null pointer.

## How the hard one was found

Worth remembering when a fault leaves no trace. The game closed with no crash report. Reading the code and running it in the emulator found nothing.
What worked: a log line before every drawing step, `glFinish()` after each, and a second thread that reports when the chip gives no answer for four seconds. The next log
named the step ("menus"), and its compiled shader ended in `RET` instead of `EXIT`. The starter does this for the first three frames by itself: call `step("name")` before each
drawing step, with names that tell the steps apart.

If one more round is needed, make it count: let the build test several guesses in one start, and tell the user exactly what to send back.

## Limits of the emulator

`emulate.py` runs the game's own machine code, the C library and the real graphics driver, but nothing receives the drawing commands. It finds start-up faults, memory, OpenGL errors, bad
shaders and stack size. It does not find speed, wrong pictures, thread races (other threads do not run, the sound is called between frames) or faults in real services.
"IPC not faked, from X" means a console service without a stand-in: add `@hook('functionName')` near the others and return 0 or what the game expects.
In the crash test (`CRASH=1`) the reported address is made up on purpose.
