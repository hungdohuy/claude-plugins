#include "controls.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

// ---- The table: a button has one action, and every action keeps at least one button ----
void Keys::reset(int l) { for (int b = 0; b < BUTTONS; b++) { of[l][b] = 0; for (int a = 0; a < ACTION_COUNT; a++) if ((l ? ACTIONS[a].one : ACTIONS[a].two) >> b & 1) of[l][b] = a + 1; } }
bool Keys::standard(int l) const { Keys k; return std::equal(of[l], of[l] + BUTTONS, k.of[l]); }
int Keys::find(int l, int a) const { for (int b = buttonsOf(l); b--;) if (of[l][b] == a + 1) return b; return -1; }
bool Keys::whole(int l) const {
    for (int b = 0; b < BUTTONS; b++) if (of[l][b] && (b >= buttonsOf(l) || of[l][b] > ACTION_COUNT || !offered(l, of[l][b] - 1))) return false;
    for (int a = 0; a < ACTION_COUNT; a++) if (offered(l, a) && find(l, a) < 0) return false; return true;
}
void Keys::set(int l, int a, int b) {
    if (a < 0 || a >= ACTION_COUNT || !offered(l, a) || b < 0 || b >= buttonsOf(l)) return; int was = of[l][b], old = -1; if (was == a + 1) return;
    for (int i = 0; i < buttonsOf(l); i++) if (of[l][i] == a + 1) { of[l][i] = 0; old = i; }
    of[l][b] = a + 1; if (was && old >= 0 && find(l, was - 1) < 0) of[l][old] = was;
}
static bool any(const Keys& k, const Pad& p, uint32_t bits, int a) { if (!p.on) return false; int l = layoutOf(p.kind); for (int b = 0; b < buttonsOf(l); b++) if (bits >> b & 1 && k.of[l][b] == a + 1) return true; return false; }
bool Keys::held(const Pad& p, int a) const { return any(*this, p, p.hold, a); }
bool Keys::pressed(const Pad& p, int a) const { return any(*this, p, p.down, a); }
// The number of actions stands in the line, so a file from a version with other actions is ignored. After changing only their ORDER, rename "keys" in both functions
std::string Keys::save(int player) const { std::string s; for (int l = 0; l < 3; l++) if (!standard(l)) { s += "keys " + std::to_string(player) + " " + std::to_string(l) + " " + std::to_string(ACTION_COUNT); for (int v : of[l]) s += " " + std::to_string(v); s += "\n"; } return s; }
bool readKeys(const char* line, Keys* players, int count) {
    int p, l, n, at = 0; if (sscanf(line, "keys %d %d %d%n", &p, &l, &n, &at) != 3 || p < 0 || p >= count || l < 0 || l > 2 || n != ACTION_COUNT) return false; Keys k; line += at;
    for (int b = 0; b < BUTTONS; b++) { int v; if (sscanf(line, " %d%n", &v, &at) != 1 || v < 0 || v > ACTION_COUNT) return false; k.of[l][b] = v; line += at; }
    if (!k.whole(l)) return false; std::copy(k.of[l], k.of[l] + BUTTONS, players[p].of[l]); return true;
}
Asking::Result Asking::step(Keys& k, const Pad& p, float dt) { // + and - call it off, and so does a controller that is gone or eight seconds without an answer
    int l = layoutOf(p.kind), a = action; t += dt; if (p.on) for (int b = 0; b < buttonsOf(l); b++) if (p.down >> b & 1) { k.set(l, a, b); action = -1; t = 0; return SET; }
    if (!p.on || p.in.plus || p.in.minus || t > 8 || !Keys::offered(l, a)) { action = -1; t = 0; return OFF; } return WAIT;
}

// ---- Labels ----
static const uint32_t INK = 0x201A25, PAPER = 0xFFF1D2, GOLD = 0xFFBE1F, RED = 0xEF3618, TEAL = 0x35C9BF, GREY = 0xA79C8C, LINE = 0x8A8296, DIM = 0x8F8779, FREE = 0xB9AE9E;
static const char* const TWO[BUTTONS] = {"A", "B", "X", "Y", "L", "R", "ZL", "ZR", "UP", "RIGHT", "DOWN", "LEFT", "LS", "RS"};
static const char* const ONE[2][9] = {{"SL", "SR", "TOP", "RIGHT", "BOTTOM", "LEFT", "STICK", "L", "ZL"}, {"SL", "SR", "TOP", "RIGHT", "BOTTOM", "LEFT", "STICK", "R", "ZR"}};
const char* buttonName(int kind, int b) { return b < 0 ? "" : kind < PK_LEFT ? TWO[b] : ONE[kind == PK_RIGHT][b]; }
static const int DX[4] = {0, 1, 0, -1}, DY[4] = {-1, 0, 1, 0}; // top, right, bottom, left
static void arrow(Pen& g, float x, float y, float r, int d, uint32_t c) { float p[6] = {x + DX[d] * r, y + DY[d] * r, x - DX[d] * r * .6f + DY[d] * r * .85f, y - DY[d] * r * .6f + DX[d] * r * .85f, x - DX[d] * r * .6f - DY[d] * r * .85f, y - DY[d] * r * .6f - DX[d] * r * .85f}; g.triangle(p, c); }
static void stick(Pen& g, float x, float y, float r, uint32_t c, bool press) { g.disc(x, y, r, INK); g.disc(x, y, r * .8f, 0x4A4256); g.disc(x, y, r * .6f, c); if (press) g.disc(x, y, r * .26f, INK); }
void keyCap(Pen& g, int kind, int b, float x, float y, float s) {
    if (b < 0) return; int d = kind < PK_LEFT ? b >= B_UP && b <= B_LEFT ? b - B_UP : -1 : b >= S_TOP && b <= S_LEFT ? b - S_TOP : -1; bool click = kind >= PK_LEFT && b == S_CLICK;
    if (d >= 0 || click) { g.disc(x, y, 16 * s, INK); g.disc(x, y, 14 * s, PAPER); }
    if (click) stick(g, x, y, 10 * s, RED, true);
    else if (d >= 0 && kind < PK_LEFT) { g.box(x - 9.5f * s, y - 3.5f * s, 19 * s, 7 * s, 1, GREY); g.box(x - 3.5f * s, y - 9.5f * s, 7 * s, 19 * s, 1, GREY); arrow(g, x + DX[d] * 6 * s, y + DY[d] * 6 * s, 6.5f * s, d, RED); }
    else if (d >= 0) for (int i = 0; i < 4; i++) g.disc(x + DX[i] * 7.5f * s, y + DY[i] * 7.5f * s, (i == d ? 4.8f : 3) * s, i == d ? RED : GREY); // four dots: the letters printed on a sideways Joy-Con are in other places
    else { const char* t = buttonName(kind, b); float w = std::max(28 * s, g.width(t, 17 * s) + 14 * s); g.box(x - w / 2 - 2 * s, y - 16 * s, w + 4 * s, 32 * s, 16 * s, INK); g.box(x - w / 2, y - 14 * s, w, 28 * s, 14 * s, PAPER); g.text(t, x, y, 17 * s, INK, 0); }
}

// ---- The controller: one drawing for everything held with two hands, one for a Joy-Con on its side ----
void padPicture(Pen& g, const Pad& p, const Keys& k, float X, float Y, float s, float now, int action, bool ask) {
    const int kind = p.kind, l = layoutOf(kind); const bool mini = l > 0, right1 = kind == PK_RIGHT, blink = fmodf(now, .5f) < .28f; const uint8_t* of = k.of[l]; uint32_t skin[2];
    for (int i = 0; i < 2; i++) skin[i] = p.tint[i] != NO_TINT ? p.tint[i] : kind == PK_PRO ? 0x3C3A42 : i ? 0xFF4B3E : 0x19B4DC;
    // Where everything is. A row is a label at the side; fixed: a part that never changes
    enum { STICK = 90, STICK2, PLUS, MINUS }; struct At { float x, y; }; struct Row { float x, y; int b; const char* fixed; }; std::vector<Row> rows[2]; At at[BUTTONS] = {}, st[2] = {}, pm[2] = {}; const float off = mini ? 23 : 18;
    auto row = [&](int side, int b) { rows[side].push_back({at[b].x, at[b].y, b, nullptr}); }; auto fixed = [&](int side, At a, int b, const char* t) { rows[side].push_back({a.x, a.y, b, t}); };
    auto group = [&](float x, float y, int top, int rt, int bottom, int lf) { int q[4] = {top, rt, bottom, lf}; for (int i = 0; i < 4; i++) at[q[i]] = {x + DX[i] * off, y + DY[i] * off}; };
    if (!mini) {
        st[0] = at[B_LS] = {226, 152}; st[1] = at[B_RS] = {366, 212}; group(274, 212, B_UP, B_RIGHT, B_DOWN, B_LEFT); group(414, 152, B_X, B_A, B_B, B_Y); at[B_ZL] = {232, 62}; at[B_L] = {232, 84}; at[B_ZR] = {408, 62}; at[B_R] = {408, 84}; pm[0] = {288, 128}; pm[1] = {352, 128};
        row(0, B_ZL); row(0, B_L); fixed(0, pm[0], MINUS, "PAUSE"); fixed(0, st[0], STICK, "MOVE"); for (int b : {B_LS, B_UP, B_LEFT, B_RIGHT, B_DOWN}) row(0, b);
        row(1, B_ZR); row(1, B_R); fixed(1, pm[1], PLUS, "PAUSE"); for (int b : {B_X, B_A, B_Y, B_B, B_RS}) row(1, b); fixed(1, st[1], STICK2, "RIGHT STICK");
    } else {
        at[S_SL] = {258, 142}; at[S_SR] = {382, 142}; if (right1) { st[0] = {306, 200}; group(396, 200, S_TOP, S_RIGHT, S_BOTTOM, S_LEFT); at[S_SHOULDER] = {467, 200}; at[S_TRIGGER] = {476, 200}; pm[1] = {443, 171}; } else { st[0] = {244, 200}; group(336, 200, S_TOP, S_RIGHT, S_BOTTOM, S_LEFT); at[S_SHOULDER] = {173, 200}; at[S_TRIGGER] = {164, 200}; pm[0] = {197, 171}; } at[S_CLICK] = st[0];
        row(0, S_SL); if (!right1) { fixed(0, pm[0], MINUS, "PAUSE"); row(0, S_TRIGGER); row(0, S_SHOULDER); } fixed(0, st[0], STICK, "MOVE"); row(0, S_CLICK);
        row(1, S_SR); row(1, S_TOP); if (right1) { fixed(1, pm[1], PLUS, "PAUSE"); row(1, S_TRIGGER); row(1, S_SHOULDER); } for (int b : {S_RIGHT, S_BOTTOM, S_LEFT}) row(1, b);
    }
    auto box = [&](float x, float y, float w, float h, float r, uint32_t c) { g.box(X + x * s, Y + y * s, w * s, h * s, r * s, c); }; auto disc = [&](float x, float y, float r, uint32_t c) { g.disc(X + x * s, Y + y * s, r * s, c); }; auto line = [&](float x0, float y0, float x1, float y1, float w, uint32_t c) { g.line(X + x0 * s, Y + y0 * s, X + x1 * s, Y + y1 * s, w * s, c); };
    auto chosen = [&](int b) { return action >= 0 && b < BUTTONS && of[b] == action + 1; }; auto fill = [&](int b) -> uint32_t { return p.on && p.hold >> b & 1 ? TEAL : chosen(b) ? blink || !ask ? GOLD : PAPER : ask && blink ? 0xFFE9A8 : of[b] ? PAPER : FREE; };
    // Shoulders behind, then the body
    auto shoulder = [&](int b, float w, float h, float r) { box(at[b].x - w / 2 - 3, at[b].y - h / 2 - 3, w + 6, h + 6, r + 3, INK); box(at[b].x - w / 2, at[b].y - h / 2, w, h, r, fill(b)); };
    if (!mini) {
        for (int b : {B_ZL, B_ZR}) shoulder(b, 70, 22, 9); for (int b : {B_L, B_R}) shoulder(b, 84, 20, 8);
        for (int t = 0; t < 2; t++) { // first the dark outline, then the colours; Joy-Con show both of theirs
            float e = t ? 0 : 5; for (int d = 0; d < 2; d++) { float q = d ? 1 : -1; uint32_t c = t ? skin[d] : INK; line(320 + q * 106, 170, 320 + q * 126, 292, 62 + e * 2, c); disc(320 + q * 126, 292, 31 + e, c); }
            box(174 - e, 96 - e, 292 + e * 2, 158 + e * 2, 52, t ? skin[0] : INK); if (t) { box(320, 96, 146, 158, 52, skin[1]); box(320, 96, 70, 158, 0, skin[1]); }
        }
    } else {
        shoulder(S_TRIGGER, 12, 50, 5); shoulder(S_SHOULDER, 12, 72, 5); for (int b : {S_SL, S_SR}) shoulder(b, 54, 22, 6);
        for (int t = 0; t < 2; t++) { float e = t ? 0 : 5; uint32_t c = t ? skin[right1] : INK; box(180 - e, 152 - e, 280 + e * 2, 96 + e * 2, 44, c); box(180 - e, 152 - e, 280 + e * 2, 48, 12, c); }
        if (right1) { disc(236, 178, 9, INK); disc(236, 178, 5, GREY); } else box(400, 170, 16, 16, 2, INK);
    }
    // Lines from the labels, the chosen ones last, then the buttons over them
    auto rowY = [&](int side, int i) { return mini ? 200 + (i - ((int)rows[side].size() - 1) / 2.f) * 43 : 22 + i * 43.f; };
    for (int t = 0; t < 2; t++) for (int d = 0; d < 2; d++) for (int i = 0; i < (int)rows[d].size(); i++) {
        const Row& q = rows[d][i]; bool on = !q.fixed && chosen(q.b); if (on != (t > 0)) continue; float out = d ? 1 : -1, x0 = d ? 490 : 150, ex = q.x, ey = q.y; std::vector<At> path = {{x0, rowY(d, i)}};
        if (q.fixed) {} else if (!mini && (q.b == B_L || q.b == B_R)) ex += out * 42; else if (!mini && (q.b == B_ZL || q.b == B_ZR)) ex += out * 35; else if (mini && q.b <= S_SR) ey = 128; else if (mini && q.b == S_SHOULDER) ex += out * 6, ey += 24; else if (mini && q.b == S_TRIGGER) ex += out * 6, ey -= 6; else if (mini && q.b == S_LEFT) path.push_back({ex, 242}); // round the button beside it
        path.push_back({ex, ey}); for (int w = on ? 0 : 1; w < 2; w++) for (size_t j = 1; j < path.size(); j++) line(path[j - 1].x, path[j - 1].y, path[j].x, path[j].y, w ? on ? 3.5f : 2.5f : 7, w ? on ? GOLD : LINE : INK);
    }
    if (!mini) { box(245, 201, 58, 22, 4, INK); box(263, 183, 22, 58, 4, INK); }
    for (int i = 0; i < (mini ? 1 : 2); i++) stick(g, X + st[i].x * s, Y + st[i].y * s, (mini ? 26 : 23) * s, fill(mini ? (int)S_CLICK : B_LS + i), true);
    for (int i = 0; i < 2; i++) if (pm[i].x > 0) { float x = pm[i].x, y = pm[i].y; box(x - 7, y - 2.5f, 14, 5, 1, INK); if (i) box(x - 2.5f, y - 7, 5, 14, 1, INK); if (!mini) { box(x - 6, y - 1.5f, 12, 3, 1, PAPER); if (i) box(x - 1.5f, y - 6, 3, 12, 1, PAPER); } }
    for (int b = 0; b < buttonsOf(l); b++) {
        float x = at[b].x, y = at[b].y; if (mini ? b >= S_TOP && b <= S_LEFT : b <= B_Y) {
            float r = mini ? 12.5f : 10; disc(x, y, r + 2.5f, INK); disc(x, y, r, fill(b)); static const char* const PRINTED[4] = {"Y", "X", "A", "B"}; if (kind == PK_LEFT) arrow(g, X + x * s, Y + y * s, r * .62f * s, b - S_TOP, INK); else g.text(mini ? PRINTED[b - S_TOP] : TWO[b], X + x * s, Y + y * s, r * 1.5f * s, INK, 0);
        } else if (!mini && b >= B_UP && b <= B_LEFT) { box(x - 9, y - 9, 18, 18, 3, fill(b)); arrow(g, X + x * s, Y + y * s, 6.2f * s, b - B_UP, INK); }
        else if (mini ? b <= S_SR : b >= B_L && b <= B_ZR) g.text(buttonName(kind, b), X + x * s, Y + (y - (!mini && b >= B_ZL ? 3 : 1)) * s, 14 * s, INK, 0);
    }
    // What they do
    for (int d = 0; d < 2; d++) for (int i = 0; i < (int)rows[d].size(); i++) {
        const Row& q = rows[d][i]; bool on = !q.fixed && chosen(q.b), idle = !q.fixed && !of[q.b]; float y = Y + rowY(d, i) * s, x = X + (d ? 510 : 130) * s; std::string t = q.fixed ? q.fixed : idle ? "NOT USED" : ACTIONS[of[q.b] - 1].name; float w = g.width(t, 17 * s) + 52 * s;
        if (on) g.box(d ? x - 18 * s : x + 18 * s - w, y - 17 * s, w, 34 * s, 17 * s, GOLD);
        if (!q.fixed) keyCap(g, kind, q.b, x, y, s); else { g.disc(x, y, 16 * s, INK); g.disc(x, y, 14 * s, PAPER); if (q.b < PLUS) { stick(g, x, y, 9 * s, GREY, false); for (int a = 0; a < 4; a++) if (q.b == STICK || a % 2) arrow(g, x + DX[a] * 11 * s, y + DY[a] * 11 * s, 4 * s, a, INK); } else { g.box(x - 7 * s, y - 2 * s, 14 * s, 4 * s, 1, INK); if (q.b == PLUS) g.box(x - 2 * s, y - 7 * s, 4 * s, 14 * s, 1, INK); } }
        g.text(t, x + (d ? 23 : -23) * s, y, 17 * s, idle || q.fixed ? DIM : INK, d ? -1 : 1);
    }
    if (mini) g.text(right1 ? "RIGHT JOY-CON, SIDEWAYS" : "LEFT JOY-CON, SIDEWAYS", X + 320 * s, Y + 300 * s, 18 * s, RED, 0);
}
