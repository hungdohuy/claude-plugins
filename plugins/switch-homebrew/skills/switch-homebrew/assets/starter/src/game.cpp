// A tiny game to replace: up to four ships, a split screen, a sound. Press A to join, fly with the stick, hold ZR to speed up, + to leave.
#include "game.h"
#include <GLES3/gl3.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

Pad pads[PADS];
Screen screen;

struct Color { float r, g, b; };
struct Vertex { float x, y, r, g, b; };
struct Ship { int pad = -1; float x = 0, y = 0, angle = 1.57f, speed = 0; };

static const Color COLORS[PLAYERS] = {{.29f, .64f, .94f}, {.61f, .91f, .29f}, {1, .6f, .16f}, {.88f, .44f, .88f}};
static Ship ships[PLAYERS];
static int players = 0;
static bool paused = false;
static std::vector<Vertex> batch;
static GLuint program, vao, vbo;
static GLint uView;
static std::atomic<int> beep{0};

// Leave main() only at its end: an early return in a shader can hang the console's graphics chip (see the skill's lessons)
static const char* VS = R"(#version 300 es
precision highp float;
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec3 aColor;
uniform vec4 uView; // centre, scale
out vec3 vColor;
void main() { vColor = aColor; gl_Position = vec4((aPos - uView.xy) * uView.zw, 0.0, 1.0); }
)";
static const char* FS = R"(#version 300 es
precision highp float;
in vec3 vColor;
layout(location = 0) out vec4 oColor;
void main() { oColor = vec4(vColor, 1.0); }
)";

static GLuint shader(GLenum type, const char* text, std::string& why) {
    GLuint s = glCreateShader(type); glShaderSource(s, 1, &text, nullptr); glCompileShader(s);
    GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[512] = ""; glGetShaderInfoLog(s, sizeof log, nullptr, log); why = std::string("A shader does not compile: ") + log; }
    return s;
}

bool appInit(std::string& why) {
    std::string path = DATA + "hello.txt"; char hello[64] = ""; // files in romfs/ travel inside the .nro
    FILE* f = fopen(path.c_str(), "r"); if (!f || !fgets(hello, sizeof hello, f)) { why = "The game data is missing."; if (f) fclose(f); return false; }
    fclose(f); hello[strcspn(hello, "\n")] = 0; note(hello);
    program = glCreateProgram(); GLuint v = shader(GL_VERTEX_SHADER, VS, why), p = shader(GL_FRAGMENT_SHADER, FS, why); if (!why.empty()) return false;
    glAttachShader(program, v); glAttachShader(program, p); glLinkProgram(program); glDeleteShader(v); glDeleteShader(p);
    GLint ok = 0; glGetProgramiv(program, GL_LINK_STATUS, &ok); if (!ok) { why = "The shaders do not fit together."; return false; }
    uView = glGetUniformLocation(program, "uView");
    glGenVertexArrays(1, &vao); glBindVertexArray(vao); glGenBuffers(1, &vbo); glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)8);
    if (GLenum e = glGetError()) { char b[64]; snprintf(b, sizeof b, "The graphics could not start (%x).", e); why = b; return false; } // out of memory shows up here, not as a crash
    return true;
}

static void triangle(float x, float y, float angle, float size, Color c) {
    const float P[3][2] = {{1, 0}, {-.7f, .6f}, {-.7f, -.6f}}; float s = sinf(angle) * size, k = cosf(angle) * size;
    for (auto& p : P) batch.push_back({x + p[0] * k - p[1] * s, y + p[0] * s + p[1] * k, c.r, c.g, c.b});
}

static void join() { // a pad nobody uses yet presses A
    for (int i = 0; i < PADS; i++) {
        if (!pads[i].on || !pads[i].in.a || players == PLAYERS) continue;
        bool used = false; for (int s = 0; s < players; s++) used |= ships[s].pad == i;
        if (used) continue;
        ships[players] = {i, players * 3.f, 0}; players++; beep = 6000; rumble(i, .5f, .15f);
    }
}

bool appFrame(float dt) {
    if (dt > .1f) dt = .1f; // after a pause the game does not jump
    join();
    for (auto& p : pads) if (p.on && p.in.plus) return false;
    for (auto& p : pads) if (p.on && (p.in.a || p.in.b)) paused = false;
    if (!paused) for (int i = 0; i < players; i++) {
        Ship& s = ships[i]; const Input in = pads[s.pad].on ? pads[s.pad].in : Input(); // a pad that went to sleep steers nothing
        s.speed += ((in.zr ? 14 : 6) * hypotf(in.x, in.y) - s.speed) * (1 - expf(-3 * dt));
        if (hypotf(in.x, in.y) > .2f) s.angle += remainderf(atan2f(in.y, in.x) - s.angle, 6.2831853f) * (1 - expf(-8 * dt));
        s.x += cosf(s.angle) * s.speed * dt; s.y += sinf(s.angle) * s.speed * dt;
    }

    batch.clear();
    for (int x = -20; x <= 20; x++) for (int y = -20; y <= 20; y++) triangle(x * 4, y * 4, 1.57f, .12f, {.35f, .33f, .45f});
    for (int i = 0; i < players; i++) triangle(ships[i].x, ships[i].y, ships[i].angle, 1, COLORS[i]);

    step("clear");
    glBindFramebuffer(GL_FRAMEBUFFER, 0); glDisable(GL_SCISSOR_TEST); glClearColor(.1f, .08f, .14f, 1); glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(program); glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, batch.size() * sizeof(Vertex), batch.data(), GL_STREAM_DRAW);
    const int views = players < 2 ? 1 : players, across = views > 2 ? 2 : 1, down = views > 1 ? 2 : 1; // full, halves, quarters
    for (int i = 0; i < views; i++) {
        step("view");
        const int w = screen.w / across, h = screen.h / down, x = i % across * w, y = screen.y0 + (down - 1 - i / across) * h;
        glViewport(x, y, w, h); glEnable(GL_SCISSOR_TEST); glScissor(x + 2, y + 2, w - 4, h - 4);
        const float tall = 10, sy = 1 / tall, sx = sy * h / w; glUniform4f(uView, ships[i].x, ships[i].y, sx, sy);
        glDrawArrays(GL_TRIANGLES, 0, (GLsizei)batch.size());
    }
    glDisable(GL_SCISSOR_TEST);
    return true;
}

void appPause() { paused = true; }

void appMix(int16_t* out, int frames) {
    static float phase = 0; int left = beep.exchange(0); static int playing = 0; if (left) playing = left;
    for (int i = 0; i < frames; i++) {
        float v = 0; if (playing > 0) { playing--; phase += 660 * 6.2831853f / 48000; v = sinf(phase) * .25f * fminf(1, playing / 2000.f); }
        out[i * 2] = out[i * 2 + 1] = (int16_t)(v * 32767);
    }
}

void appExit() { glDeleteBuffers(1, &vbo); glDeleteVertexArrays(1, &vao); glDeleteProgram(program); }
