// Buttons the player can change: one table for each player and way of holding a controller, and a drawing of the controller that shows it.
// Copy controls.h and controls.cpp into src/. The game defines ACTIONS and ACTION_COUNT, and a Pen that draws with its own code.
#pragma once
#include <string>
#include "game.h"

// Bits of the buttons, in the order of Pad::hold and Pad::down
enum TwoHands { B_A, B_B, B_X, B_Y, B_L, B_R, B_ZL, B_ZR, B_UP, B_RIGHT, B_DOWN, B_LEFT, B_LS, B_RS };
enum OneJoyCon { S_SL, S_SR, S_TOP, S_RIGHT, S_BOTTOM, S_LEFT, S_CLICK, S_SHOULDER /* L or R */, S_TRIGGER /* ZL or ZR */ };
inline int layoutOf(int kind) { return kind == PK_LEFT ? 1 : kind == PK_RIGHT ? 2 : 0; }
inline int buttonsOf(int layout) { return layout ? 9 : BUTTONS; }

// What the game can do, most important first, at most 11 with a Joy-Con pair and 9 with one Joy-Con. two, one: the standard buttons as bits, like 1 << B_ZR | 1 << B_A. one = 0: not offered on a single Joy-Con
struct Action { const char* name; uint16_t two, one; };
extern const Action ACTIONS[]; extern const int ACTION_COUNT;

struct Keys {
    uint8_t of[3][BUTTONS]; // for each layout and button: 0 nothing, else 1 + the action
    Keys() { for (int l = 0; l < 3; l++) reset(l); }
    void reset(int layout); bool standard(int layout) const; bool whole(int layout) const; // whole: every action has a button
    static bool offered(int layout, int action) { return !layout || ACTIONS[action].one; }
    int find(int layout, int action) const;            // a button for this action, for labels
    void set(int layout, int action, int button);      // the action moves to this button; one that would lose its last button takes the old one
    bool held(const Pad& p, int action) const, pressed(const Pad& p, int action) const;
    std::string save(int player) const;                // lines for the save file, empty while everything is standard
};
bool readKeys(const char* line, Keys* players, int count); // takes a line of save(); false: not one, or damaged, and nothing changed

// Waiting for the new button. Call step() from the frame AFTER the one that chose the action, or the choosing A is taken as the answer
struct Asking { int action = -1; float t = 0; enum Result { WAIT, SET, OFF }; Result step(Keys& k, const Pad& p, float dt); };

// ---- Drawing. Colours are 0xRRGGBB, y points down ----
struct Pen {
    virtual void line(float x0, float y0, float x1, float y1, float width, uint32_t c) = 0; virtual void disc(float x, float y, float r, uint32_t c) = 0;
    virtual void box(float x, float y, float w, float h, float round, uint32_t c) = 0; virtual void triangle(const float* xy, uint32_t c) = 0;
    virtual void text(const std::string& s, float x, float y, float size, uint32_t c, int align) = 0; // y is the middle of the letters; align: -1 starts at x, 0 centred, 1 ends at x
    virtual float width(const std::string& s, float size) = 0; virtual ~Pen() = default;
};
const char* buttonName(int kind, int button);
void keyCap(Pen& pen, int kind, int button, float x, float y, float s = 1);  // a round label, 32 high at scale 1: a letter, or a picture of where the button is
// The controller and what every button does, 640 x 392 at scale 1. now: seconds, also running while the game is paused. action: shown in gold, -1 none. ask: waiting for a new button
void padPicture(Pen& pen, const Pad& p, const Keys& k, float x, float y, float s, float now, int action = -1, bool ask = false);
