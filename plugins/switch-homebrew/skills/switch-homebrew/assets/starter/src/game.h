// The border between the game (game.cpp, the same code on every machine) and the machine (platform_*.cpp).
#pragma once
#include <cstdint>
#include <string>

const int PADS = 9, PLAYERS = 4; // pad 0 is the attached Joy-Con (handheld), 1 to 8 the wireless players

struct Input {
    float x = 0, y = 0, rx = 0, ry = 0;                              // sticks, -1 to 1, y points up
    bool a = 0, b = 0, X = 0, Y = 0, l = 0, r = 0;                   // pressed in this frame
    bool up = 0, down = 0, left = 0, right = 0, plus = 0, minus = 0; // pressed in this frame, d-pad or stick
    bool aHeld = 0, bHeld = 0, zl = 0, zr = 0;                       // held (a single Joy-Con gives zl and zr with SL and SR)
    bool single = false;                                             // one Joy-Con on its side: it has only one stick and no l or r
};
enum PadKind { PK_HAND /* on the console */, PK_DUAL /* Joy-Con pair */, PK_PRO, PK_LEFT, PK_RIGHT /* one Joy-Con on its side */ };
const int BUTTONS = 14; const uint32_t NO_TINT = ~0u;
struct Pad {
    bool on = false; int kind = PK_PRO;
    uint32_t hold = 0, down = 0; // every button by its place, for games whose buttons can be changed (assets/controls). Two hands: A B X Y L R ZL ZR, d-pad up right down left, stick clicks. One Joy-Con: SL SR, top right bottom left, stick click, L or R, ZL or ZR
    uint32_t tint[2] = {NO_TINT, NO_TINT}; // colours of the left and right part, 0xRRGGBB
    Input in;
};
struct Screen { int w = 1280, h = 720, y0 = 0; }; // draw into (0, y0, w, h); y0 is not 0 in handheld mode, see platform_switch.cpp

extern Pad pads[PADS];
extern Screen screen;

// ---- Given by the game ----
bool appInit(std::string& why);              // false: why says in plain words what is wrong
bool appFrame(float dt);                     // reads pads, moves, draws; false ends the game
void appPause();                             // the player opened the HOME menu
void appMix(int16_t* stereo, int frames);    // 48 kHz; runs on the SOUND THREAD, so share data only through atomics or a lock
void appExit();

// ---- Given by the machine ----
void note(const char* text);                 // one line in the log on the SD card
void step(const char* name);                 // names the drawing step that starts now: if the graphics chip stops, the log names it
void rumble(int pad, float strength, float seconds);
extern const std::string DATA, SAVE;         // folder of romfs/ and the writable folder, both end with /
