// Checks for controls.cpp on a PC, and a picture of every controller:
//   g++ -std=gnu++20 -I../starter/src -I. test.cpp controls.cpp -o /tmp/controls-test && /tmp/controls-test /tmp/controls.svg
#include "controls.h"
#include <cstdio>
#include <cstdlib>
const Action ACTIONS[] = {{"FIRE", 1 << B_ZR, 1 << S_SR}, {"SPECIAL", 1 << B_R, 1 << S_LEFT}, {"BOOST", 1 << B_ZL, 1 << S_SL}, {"JUMP", 1 << B_A, 1 << S_RIGHT}, {"SHIELD", 1 << B_B | 1 << B_L, 1 << S_BOTTOM}, {"NEXT ITEM", 1 << B_X, 1 << S_TOP}, {"MAP", 1 << B_UP, 0}}; const int ACTION_COUNT = 7;
struct Svg : Pen {
    FILE* f; explicit Svg(const char* p) : f(fopen(p, "w")) { fputs("<svg xmlns='http://www.w3.org/2000/svg' width='1320' height='1260'><rect width='1320' height='1260' fill='#fff1d2'/>", f); } ~Svg() override { fputs("</svg>", f); fclose(f); }
    void line(float a, float b, float c, float d, float w, uint32_t k) override { fprintf(f, "<path d='M%g %gL%g %g' stroke='#%06x' stroke-width='%g' stroke-linecap='round'/>", a, b, c, d, k, w); }
    void disc(float x, float y, float r, uint32_t k) override { fprintf(f, "<circle cx='%g' cy='%g' r='%g' fill='#%06x'/>", x, y, r, k); }
    void box(float x, float y, float w, float h, float r, uint32_t k) override { fprintf(f, "<rect x='%g' y='%g' width='%g' height='%g' rx='%g' fill='#%06x'/>", x, y, w, h, r, k); }
    void triangle(const float* p, uint32_t k) override { fprintf(f, "<path d='M%g %gL%g %gL%g %gZ' fill='#%06x'/>", p[0], p[1], p[2], p[3], p[4], p[5], k); }
    void text(const std::string& t, float x, float y, float z, uint32_t k, int a) override { fprintf(f, "<text x='%g' y='%g' font-family='sans-serif' font-weight='bold' font-size='%g' fill='#%06x' text-anchor='%s'>%s</text>", x, y + z * .32f, z * .8f, k, a < 0 ? "start" : a ? "end" : "middle", t.c_str()); }
    float width(const std::string& t, float z) override { return t.size() * z * .56f; }
};
static int bad = 0; static void ok(bool c, const char* t) { if (!c) { printf("WRONG: %s\n", t); bad++; } }
static Pad pad(int kind, int b = -1) { Pad p; p.on = true; p.kind = kind; p.hold = p.down = b < 0 ? 0 : 1u << b; return p; }
int main(int n, char** v) {
    Keys k; for (int l = 0; l < 3; l++) ok(k.whole(l) && k.standard(l), "standard buttons are complete"); ok(k.save(0).empty(), "nothing to save while standard");
    for (int i = 0; i < 300000; i++) { int l = i % 3; k.set(l, rand() % (ACTION_COUNT + 2) - 1, rand() % (BUTTONS + 2) - 1); if (!k.whole(l)) { ok(false, "every action keeps a button"); break; } }
    Keys two[2]; std::string s = k.save(1); for (size_t a = 0, e; (e = s.find('\n', a)) != std::string::npos; a = e + 1) ok(readKeys(s.substr(a, e - a).c_str(), two, 2), "a saved line is read"); ok(two[1].save(1) == s && two[0].save(0).empty(), "saved and read is the same");
    for (const char* t : {"keys 0 0 7 1 1 1 1 1 1 1 1 1 1 1 1 1 1", "keys 0 0 7 1 2", "keys 9 0 7", "keys 0 5 7", "keys 0 0 6 1", "keys 0 1 7 7 1 2 3 4 5 6 0 0 0 0 0 0 0", "volume 3", ""}) ok(!readKeys(t, two, 2), "a damaged line changes nothing"); ok(two[0].save(0).empty(), "still standard");
    k = Keys(); k.set(0, 0, B_B); ok(k.of[0][B_B] == 1 && !k.of[0][B_ZR] && k.find(0, 4) == B_L, "FIRE on B: SHIELD still has L, ZR is free"); k.reset(0); k.set(0, 0, B_A); ok(k.held(pad(PK_PRO, B_A), 0) && k.pressed(pad(PK_HAND, B_ZR), 3), "FIRE and JUMP swap");
    Asking q; q.action = 2; ok(q.step(k, pad(PK_DUAL), .1f) == Asking::WAIT && q.step(k, pad(PK_DUAL, B_RS), .1f) == Asking::SET && k.find(0, 2) == B_RS && q.action < 0, "the next button is taken"); Pad p = pad(PK_DUAL); p.in.plus = true; q.action = 2; ok(q.step(k, p, .1f) == Asking::OFF && k.find(0, 2) == B_RS, "+ calls it off"); q.action = 2; int w = 0; while (q.step(k, pad(PK_DUAL), .1f) == Asking::WAIT) w++; ok(w > 70 && w < 90, "eight seconds"); p.on = false; q.action = 1; ok(q.step(k, p, .1f) == Asking::OFF, "controller gone");
    if (n > 1) { Svg g(v[1]); Keys z; for (int i = 0; i < 5; i++) { p = pad(i); if (i == 1) p.tint[0] = p.tint[1] = 0xF4F4F4, p.hold = 1 << B_ZL | 1 << B_DOWN; padPicture(g, p, z, 10 + i % 2 * 660, 10 + i / 2 * 420, 1, 0, i == 3 ? 1 : 0, i == 2); } }
    printf("controls: %s\n", bad ? "FAILED" : "ok"); return bad;
}
