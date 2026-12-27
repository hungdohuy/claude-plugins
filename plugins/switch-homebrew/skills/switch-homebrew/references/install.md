# Copying, starting, installing: words for the user

Keep it to one way at a time, in short numbered steps.

**Try the `.nro`.** Unzip to the SD card so the game is at `switch/NAME/NAME.nro`. Start any installed game while **holding R** until the homebrew menu opens, then choose the
game. That gives it full memory (3 GB). Opening the menu through the album gives it only about 200 MB. The log tells which it was: `applet type 0` is full, `2` is the album.

**Copying from a Mac.** Finder can fail on the SD card with error -36, because of the extra data it writes. In Terminal: `cp -X file.nro /Volumes/NAME_OF_CARD/switch/NAME/`, then eject the card.

**Make the `.nsp`.** On the user's own computer, with the `prod.keys` dumped from their own console:

    python3 make-nsp.py path/to/prod.keys path/to/game.nro

It needs only Python 3.8 or newer and no internet. The file does not contain the keys. One script serves every game and version, so do not put version numbers into its name.
Users like the version in the names of the files it makes, and it does that. `[v0]` in the name is the console's own update number, 0 for a full game; the game's version is the part before it.

**Install the `.nsp`.** Copy it to the SD card and install it with DBI's file browser, or over USB with DBI's MTP mode. MTP depends on the computer's program; when it
fails, the SD card works. A new version installs over the old one as long as the title ID is the same. The console needs signature patches that match its Atmosphère version.

**Trying it on a computer.** Desktop Switch emulators open an `.nro` too, but their graphics are more forgiving than the console's: "works there" proves little. For checks here use `emulate.py`.

**Releases on GitHub.** A Claude cloud session may not be allowed to create releases or push tags (403). Then prepare the text and files and give the user a prefilled link:
`https://github.com/OWNER/REPO/releases/new?tag=TAG&target=main&title=TITLE`. A private repository's release is private too.

## What this was proven on (December 2026)

Switch OLED, system 22.5.0, Atmosphère 1.11.2 started from Hekate. A full 3D game with this start-up, memory, screen, sound and handheld code ran there both as an installed `.nsp` and as an
`.nro` started with R. Its `.nsp` had the same permissions and layout as the ones `make-nsp.py` makes.
