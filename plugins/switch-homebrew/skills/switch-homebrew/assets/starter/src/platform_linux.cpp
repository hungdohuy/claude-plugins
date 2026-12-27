// The same game on a PC without a window, for checks: pictures of every player count, and random buttons for a while.
#ifndef __SWITCH__
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <zlib.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "game.h"

const std::string DATA = "romfs/", SAVE = "build/";
void note(const char* t) { if (getenv("LOG")) printf("%s\n", t); }
void step(const char*) {}
void rumble(int, float, float) {}

static bool openGl() { // a surface as large as on the console: SIZE=1080 television, SIZE=360 handheld part of a 1080p window
    const char* s = getenv("SIZE"); if (s && atoi(s) == 1080) screen = {1920, 1080, 0}; if (s && atoi(s) == 360) screen = {1280, 720, 360};
    EGLDisplay d = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr); if (!d || !eglInitialize(d, nullptr, nullptr) || !eglBindAPI(EGL_OPENGL_ES_API)) return false;
    const EGLint A[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE};
    const EGLint C[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 0, EGL_NONE}, W[] = {EGL_WIDTH, screen.w, EGL_HEIGHT, screen.h + screen.y0, EGL_NONE};
    EGLConfig c; EGLint n = 0; if (!eglChooseConfig(d, A, &c, 1, &n) || !n) return false;
    EGLContext x = eglCreateContext(d, c, EGL_NO_CONTEXT, C); EGLSurface f = eglCreatePbufferSurface(d, c, W); return x && f && eglMakeCurrent(d, f, f, x);
}
static void png(const std::string& path) {
    int w = screen.w, h = screen.h; std::vector<uint8_t> p(w * h * 4), r; glReadPixels(0, screen.y0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, p.data());
    for (int y = h; y--;) { r.push_back(0); for (int x = 0; x < w; x++) r.insert(r.end(), &p[(y * w + x) * 4], &p[(y * w + x) * 4] + 3); }
    uLongf n = compressBound(r.size()); std::vector<uint8_t> z(n); compress2(z.data(), &n, r.data(), r.size(), 4); FILE* f = fopen(path.c_str(), "wb"); if (!f) { printf("cannot write %s\n", path.c_str()); return; }
    auto be = [](uint8_t* o, uint32_t v) { for (int i = 0; i < 4; i++) o[i] = v >> (24 - i * 8); };
    auto chunk = [&](const char* t, const uint8_t* d, uint32_t l) { uint8_t b[4]; be(b, l); fwrite(b, 1, 4, f); fwrite(t, 1, 4, f); if (l) fwrite(d, 1, l, f); uint32_t c = crc32(0, (const Bytef*)t, 4); if (l) c = crc32(c, d, l); be(b, c); fwrite(b, 1, 4, f); };
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f); uint8_t H[13] = {}; be(H, w); be(H + 4, h); H[8] = 8; H[9] = 2; chunk("IHDR", H, 13); chunk("IDAT", z.data(), n); chunk("IEND", nullptr, 0); fclose(f); printf("%s\n", path.c_str());
}
static bool tick(float dt = 1 / 60.f) { static int16_t sound[1600]; bool go = appFrame(dt); appMix(sound, 800); return go; }
static void clearPads() { for (auto& p : pads) p.in = {}; }

int main(int n, char** v) {
    std::string mode = n > 1 ? v[1] : "", why; if (!openGl()) { puts("no EGL"); return 2; } if (!appInit(why)) { printf("could not start: %s\n", why.c_str()); return 1; }
    if (mode == "shots" && n > 2) { // shots <folder>: one picture for each number of players
        for (int k = 0; k < PLAYERS; k++) { clearPads(); pads[k].on = true; pads[k].in.a = true; tick(); clearPads(); for (int i = 0; i <= k; i++) pads[i].in.x = .7f, pads[i].in.y = i % 2 ? .5f : -.5f; for (int i = 0; i < 90; i++) tick(); png(std::string(v[2]) + "/" + std::to_string(k + 1) + ".png"); }
    } else if (mode == "soak") { // soak <seconds> <seed>: pads come and go and press anything, except the button that leaves the game
        srand(n > 3 ? atoi(v[3]) : 1); auto one = [](int k) { return rand() % k == 0; }; auto axis = [] { return rand() / (float)RAND_MAX * 2 - 1; };
        for (int f = 0; f < (n > 2 ? atoi(v[2]) : 60) * 60; f++) { for (auto& p : pads) { if (one(400)) p.on = !p.on; Input& i = p.in; float x = i.x, y = i.y; i = {}; i.x = one(20) ? axis() : x; i.y = one(20) ? axis() : y; for (bool* b : {&i.a, &i.b, &i.X, &i.Y, &i.l, &i.r, &i.up, &i.down, &i.left, &i.right, &i.minus}) *b = one(25); i.zr = one(3); i.zl = one(3); } if (one(900)) appPause(); if (!tick()) { puts("the game ended by itself"); return 1; } }
    } else { puts("use: shots <folder> | soak <seconds> <seed>"); return 2; }
    GLenum e = glGetError(); printf("GL error %x\n", e); appExit(); return e ? 1 : 0;
}
#endif
