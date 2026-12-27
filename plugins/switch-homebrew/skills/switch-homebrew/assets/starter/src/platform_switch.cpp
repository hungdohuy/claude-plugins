// Nintendo Switch: memory, log, crash report, window, sound, controllers and rumble through libnx. The game itself is in game.cpp.
#ifdef __SWITCH__
#include <switch.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <sys/stat.h>
#include <malloc.h>
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include "game.h"

const std::string DATA = "romfs:/", SAVE = "sdmc:/switch/" NAME "/";

// An installed game takes all memory (3 GB) by default and leaves none for the system's applet manager, which then crashes (2128-0007).
// Raise this only as far as the game needs. It has no effect in the homebrew menu, which decides by itself.
extern "C" { size_t __nx_heap_size = 0x40000000; extern char *fake_heap_start, *fake_heap_end; }

// ---- Log: sdmc:/switch/NAME/log.txt. Every line is written at once, so the last one tells where the game stopped ----
extern "C" {
extern u8 _start;
alignas(16) u8 __nx_exception_stack[0x8000];
u64 __nx_exception_stack_size = sizeof __nx_exception_stack;
u32 __nx_exception_ignoredebug = 1;
void __libnx_exception_handler(ThreadExceptionDump* c);
}
static Mutex logLock;
static FsFile logFile;
static bool logging = false;
static s64 logAt = 0;
static u64 codeEnd = 0;
static void* mainTls;
static long frameNo = 0;
static const char* volatile now_ = "start";

static void line(const char* f, ...) __attribute__((format(printf, 1, 2)));
static void line(const char* f, ...) {
    if (!logging) return;
    bool got = false;
    for (int i = 0; i < 50 && !(got = mutexTryLock(&logLock)); i++) svcSleepThread(1000000); // a crash must get through even if the lock is stuck
    static char b[512]; va_list a; va_start(a, f); int n = vsnprintf(b, sizeof b - 1, f, a); va_end(a);
    if (n >= 0) { n = std::min(n, (int)sizeof b - 2); b[n++] = '\n'; if (R_SUCCEEDED(fsFileWrite(&logFile, logAt, b, n, FsWriteOption_Flush))) logAt += n; }
    if (got) mutexUnlock(&logLock);
}
static double seconds() { return armTicksToNs(armGetSystemTick()) % 1000000000000ULL / 1e9; }
static u64 info(InfoType t) { u64 v = 0; svcGetInfo(&v, t, CUR_PROCESS_HANDLE, 0); return v; }
static bool fullMemory() { AppletType a = appletGetAppletType(); return a == AppletType_Application || a == AppletType_SystemApplication; }
static void openLog() {
    mainTls = armGetTls(); MemoryInfo m; u32 p; if (R_SUCCEEDED(svcQueryMemory(&m, &p, (u64)&_start))) codeEnd = m.addr + m.size;
    FsFileSystem* sd = fsdevGetDeviceFileSystem("sdmc"); if (!sd) return;
    static char path[FS_MAX_PATH] = "/switch/" NAME "/log.txt"; const u32 how = FsOpenMode_Write | FsOpenMode_Append;
    if (R_SUCCEEDED(fsFsOpenFile(sd, path, how, &logFile))) { // earlier starts stay in the file until it gets long
        if (R_FAILED(fsFileGetSize(&logFile, &logAt)) || logAt > 65536) { fsFileClose(&logFile); fsFsDeleteFile(sd, path); logAt = 0; } else logging = true;
    }
    if (!logging && (R_FAILED(fsFsCreateFile(sd, path, 0, 0)) || R_FAILED(fsFsOpenFile(sd, path, how, &logFile)))) return;
    logging = true; u32 v = hosversionGet();
    line("\n" TITLE " " VERSION ", system %u.%u.%u%s, applet type %d, memory %llu of %llu MB, heap %llu MB, %s", HOSVER_MAJOR(v), HOSVER_MINOR(v), HOSVER_MICRO(v), hosversionIsAtmosphere() ? " Atmosphere" : "", (int)appletGetAppletType(),
        (unsigned long long)info(InfoType_UsedMemorySize) >> 20, (unsigned long long)info(InfoType_TotalMemorySize) >> 20, (unsigned long long)(fake_heap_end - fake_heap_start) >> 20, envIsNso() ? "installed" : "homebrew menu");
}
static void closeLog() { if (logging) fsFileClose(&logFile); logging = false; }

// ---- Crash report. Addresses are offsets: aarch64-none-elf-addr2line -Cfe build/NAME.elf <address> ----
void __libnx_exception_handler(ThreadExceptionDump* c) {
    static bool again = false; if (again) svcExitProcess(); again = true; // returning from here would call the handler forever
    typedef unsigned long long L; const u64 base = (u64)&_start;
    line("CRASH type %x on the %s thread, frame %ld, step %s", c->error_desc, armGetTls() == mainTls ? "main" : "other", frameNo, now_);
    line("pc %llx lr %llx sp %llx far %llx esr %x", (L)(c->pc.x - base), (L)(c->lr.x - base), (L)c->sp.x, (L)c->far.x, c->esr);
    for (int i = 0; i < 28; i += 4) line("x%d %llx %llx %llx %llx", i, (L)c->cpu_gprs[i].x, (L)c->cpu_gprs[i + 1].x, (L)c->cpu_gprs[i + 2].x, (L)c->cpu_gprs[i + 3].x);
    MemoryInfo m; u32 p; if (c->sp.x & 7 || R_FAILED(svcQueryMemory(&m, &p, c->sp.x)) || !(m.perm & Perm_R)) svcExitProcess();
    int n = 0; for (u64 a = c->sp.x; a + 8 <= m.addr + m.size && n < 60; a += 8) { u64 q = *(u64*)a; if (q >= base && q < codeEnd) { line("stack %llx", (L)(q - base)); n++; } }
    svcExitProcess();
}

// ---- The graphics chip. A fault there gives no crash report: the system closes the game, or the screen stays black. So the game looks for it itself ----
static NvGpuChannel* volatile gpu = nullptr;
static volatile bool waiting = false, guarding = false;
static Event sysErr; static bool haveSysErr = false;
static Thread guard;
static void end() __attribute__((noreturn));
static void end() { closeLog(); svcExitProcess(); while (true) {} } // the chip takes no more work after a fault
static bool gpuFault(const char* when) {
    NvGpuChannel* c = gpu; if (!c) return false;
    NvNotification n = {}; Result a = nvGpuChannelGetErrorNotification(c, &n); bool sys = haveSysErr && R_SUCCEEDED(eventWait(&sysErr, 0));
    if (!(R_SUCCEEDED(a) && n.status) && !sys) return false;
    NvError e = {}; nvGpuChannelGetErrorInfo(c, &e); line("GRAPHICS FAULT %s, frame %ld, step %s: notice %u %u %x, type %u, %x %x %x %x", when, frameNo, now_, n.info32, n.info16, n.status, e.type, e.info[0], e.info[1], e.info[2], e.info[3]);
    return true;
}
static void ask() { // waits until the chip has done everything so far, so a fault belongs to the step before
    if (!gpu || armGetTls() != mainTls || !eglGetCurrentContext()) return;
    waiting = true; glFinish(); waiting = false; svcSleepThread(1500000); if (gpuFault("after this step")) end();
}
void note(const char* text) { ask(); now_ = text; line("%8.3f %s", seconds(), text); }
void step(const char* name) { if (frameNo <= 3) { ask(); line("  %s", name); } now_ = name; }

extern "C" { // the linker sends these calls here first (Makefile, WRAP)
Result __real_svcBreak(u32 why, uintptr_t a, uintptr_t n);
Result __real_nvGpuChannelKickoff(NvGpuChannel* c);
Result __wrap_svcBreak(u32 why, uintptr_t a, uintptr_t n) {
    line("STOPPED by svcBreak %x, result %x, frame %ld, step %s, called from %llx", why, a && n == 4 ? *(u32*)a : 0, frameNo, now_, (unsigned long long)((u64)__builtin_return_address(0) - (u64)&_start)); return __real_svcBreak(why, a, n);
}
Result __wrap_nvGpuChannelKickoff(NvGpuChannel* c) {
    gpu = c; Result r = __real_nvGpuChannelKickoff(c);
    if (R_FAILED(r)) { line("STOPPED: the graphics chip refused work, result %x, frame %ld, step %s", r, frameNo, now_); gpuFault("at the refusal"); end(); } // the driver would wait forever
    return r;
}
}
static void watch(void*) {
    for (int stuck = 0; guarding;) { svcSleepThread(20000000); if (gpuFault("seen")) end(); stuck = waiting ? stuck + 1 : 0; if (stuck > 200) { line("NO ANSWER from the graphics chip for 4 s, frame %ld, step %s", frameNo, now_); end(); } }
}
static void openGuard() {
    if (fullMemory()) { appletSetDelayTimeToAbortOnGpuError(30000000000ULL); haveSysErr = R_SUCCEEDED(appletGetGpuErrorDetectedSystemEvent(&sysErr)); } // time to write the log before the system closes the game
    guarding = true; if (R_FAILED(threadCreate(&guard, watch, nullptr, nullptr, 0x8000, 0x2B, 2))) { guarding = false; return; }
    if (R_FAILED(threadStart(&guard))) { threadClose(&guard); guarding = false; }
}
static void closeGuard() { if (guarding) { guarding = false; threadWaitForExit(&guard); threadClose(&guard); } if (haveSysErr) eventClose(&sysErr); haveSysErr = false; }

// ---- Window: 1080p on a television, 720p handheld. From the album there is little memory, so 720p everywhere ----
static EGLDisplay dpy; static EGLContext ctx; static EGLSurface surf;
static bool small = false;
static bool openWindow() {
    small = !fullMemory(); NWindow* w = nwindowGetDefault(); nwindowSetDimensions(w, small ? 1280 : 1920, small ? 720 : 1080);
    dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY); if (!dpy || !eglInitialize(dpy, nullptr, nullptr) || !eglBindAPI(EGL_OPENGL_ES_API)) return false;
    const EGLint A[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE}, C[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 0, EGL_NONE};
    EGLConfig c; EGLint n = 0; if (!eglChooseConfig(dpy, A, &c, 1, &n) || !n) return false;
    surf = eglCreateWindowSurface(dpy, c, w, nullptr); if (!surf) return false;
    ctx = eglCreateContext(dpy, c, EGL_NO_CONTEXT, C); if (!ctx || !eglMakeCurrent(dpy, surf, surf, ctx)) return false;
    eglSwapInterval(dpy, 1); return true;
}
static void closeWindow() {
    if (!dpy) return;
    eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT); if (ctx) eglDestroyContext(dpy, ctx); if (surf) eglDestroySurface(dpy, surf); eglTerminate(dpy); dpy = nullptr; ctx = nullptr; surf = nullptr;
}
static void resize() { // the window keeps its size; handheld shows the top 720 lines of it. GL counts lines from the bottom, so that part starts at y0
    bool dock = !small && appletGetOperationMode() == AppletOperationMode_Console; int w = dock ? 1920 : 1280, h = dock ? 1080 : 720;
    if (w == screen.w && h == screen.h && frameNo > 1) return;
    screen = {w, h, (small ? 720 : 1080) - h}; nwindowSetCrop(nwindowGetDefault(), 0, 0, w, h);
}

// ---- Sound: four short buffers filled by a thread of their own ----
static const int FRAMES = 512, BUFFERS = 4;
static Thread soundThread; static volatile bool playing = false; static int16_t* mem = nullptr; static AudioOutBuffer bufs[BUFFERS];
static void feeder(void*) {
    while (playing) { AudioOutBuffer* b = nullptr; u32 n = 0; if (R_FAILED(audoutWaitPlayFinish(&b, &n, 200000000ULL)) || !n || !b) continue; appMix((int16_t*)b->buffer, FRAMES); armDCacheFlush(b->buffer, FRAMES * 4); audoutAppendAudioOutBuffer(b); }
}
static void closeSound() { if (!mem) return; if (playing) { playing = false; threadWaitForExit(&soundThread); threadClose(&soundThread); } audoutStopAudioOut(); audoutExit(); free(mem); mem = nullptr; }
static bool openSound() {
    if (R_FAILED(audoutInitialize())) return false;
    if (R_FAILED(audoutStartAudioOut()) || !(mem = (int16_t*)memalign(0x1000, 0x1000 * BUFFERS))) { audoutExit(); return false; }
    memset(mem, 0, 0x1000 * BUFFERS); armDCacheFlush(mem, 0x1000 * BUFFERS);
    for (int i = 0; i < BUFFERS; i++) { bufs[i] = {}; bufs[i].buffer = mem + i * 0x800; bufs[i].buffer_size = 0x1000; bufs[i].data_size = FRAMES * 4; audoutAppendAudioOutBuffer(&bufs[i]); }
    if (R_FAILED(threadCreate(&soundThread, feeder, nullptr, nullptr, 0x10000, 0x2B, 1))) { closeSound(); return false; }
    if (R_FAILED(threadStart(&soundThread))) { threadClose(&soundThread); closeSound(); return false; }
    playing = true; return true;
}

// ---- Controllers and rumble ----
static PadState any, dev[PADS];
static struct Motor { HidVibrationDeviceHandle hand[2], dual[2], pro[2], left, right; float k = 0, t = 0; bool on = false; } motor[PADS];
static void openPads() {
    padConfigureInput(8, HidNpadStyleSet_NpadStandard); hidSetNpadJoyHoldType(HidNpadJoyHoldType_Horizontal); padInitializeAny(&any);
    for (int i = 0; i < PADS; i++) {
        HidNpadIdType id = i ? (HidNpadIdType)(HidNpadIdType_No1 + i - 1) : HidNpadIdType_Handheld; Motor& m = motor[i]; padInitialize(&dev[i], id);
        if (!i) { hidInitializeVibrationDevices(m.hand, 2, id, HidNpadStyleTag_NpadHandheld); continue; }
        hidInitializeVibrationDevices(m.dual, 2, id, HidNpadStyleTag_NpadJoyDual); hidInitializeVibrationDevices(m.pro, 2, id, HidNpadStyleTag_NpadFullKey);
        hidInitializeVibrationDevices(&m.left, 1, id, HidNpadStyleTag_NpadJoyLeft); hidInitializeVibrationDevices(&m.right, 1, id, HidNpadStyleTag_NpadJoyRight);
    }
}
void rumble(int pad, float strength, float time) { if (pad < 0 || pad >= PADS) return; Motor& m = motor[pad]; if (m.t <= 0 || strength >= m.k) { m.k = strength; m.t = std::max(m.t, time); } }
static void shake(float dt) {
    for (int i = 0; i < PADS; i++) {
        Motor& m = motor[i]; bool on = m.t > 0; m.t = std::max(0.f, m.t - dt); if (!on && !m.on) continue;
        m.on = on; HidVibrationValue v[2]; for (auto& q : v) { q.amp_low = on ? std::min(m.k, 1.f) * .8f : 0; q.freq_low = 120; q.amp_high = q.amp_low * .5f; q.freq_high = 240; }
        u32 s = padGetStyleSet(&dev[i]);
        if (!i) hidSendVibrationValues(m.hand, v, 2); else if (s & HidNpadStyleTag_NpadFullKey) hidSendVibrationValues(m.pro, v, 2); else if (s & HidNpadStyleTag_NpadJoyDual) hidSendVibrationValues(m.dual, v, 2);
        else if (s & HidNpadStyleTag_NpadJoyLeft) hidSendVibrationValues(&m.left, v, 1); else if (s & HidNpadStyleTag_NpadJoyRight) hidSendVibrationValues(&m.right, v, 1);
    }
}
static void stick(float x, float y, float& ox, float& oy) { x /= 32767.f; y /= 32767.f; float m = sqrtf(x * x + y * y), k = m < .12f ? 0 : (std::min(m, 1.f) - .12f) / .88f / m; ox = x * k; oy = y * k; } // round dead zone
static void tint(Pad& P, HidNpadIdType id) { // the colours of this very controller. A single Joy-Con may have it in either place, and 0 means not known
    HidNpadControllerColor a = {}, b = {}, c = {}; if (R_FAILED(hidGetNpadControllerColorSplit(id, &a, &b))) a = b = {}; if (R_FAILED(hidGetNpadControllerColorSingle(id, &c))) c = {};
    auto rgb = [](u32 c) { return c & 0xFFFFFF ? (c & 255) << 16 | (c & 0xFF00) | (c >> 16 & 255) : NO_TINT; }; u32 one = rgb(c.main); P.tint[0] = P.kind == PK_PRO ? one : rgb(a.main); P.tint[1] = P.kind == PK_PRO ? one : rgb(b.main);
    if (P.kind == PK_LEFT && P.tint[0] == NO_TINT) P.tint[0] = one; if (P.kind == PK_RIGHT && P.tint[1] == NO_TINT) P.tint[1] = one;
}
static void buttons(Pad& P, int n, u64 d, u64 h, u32 s) { // which controller it is, and its buttons by their place
    static const u64 TWO[BUTTONS] = {HidNpadButton_A, HidNpadButton_B, HidNpadButton_X, HidNpadButton_Y, HidNpadButton_L, HidNpadButton_R, HidNpadButton_ZL, HidNpadButton_ZR, HidNpadButton_Up, HidNpadButton_Right, HidNpadButton_Down, HidNpadButton_Left, HidNpadButton_StickL, HidNpadButton_StickR};
    static const u64 ONE[2][9] = {{HidNpadButton_LeftSL, HidNpadButton_LeftSR, HidNpadButton_Right, HidNpadButton_Down, HidNpadButton_Left, HidNpadButton_Up, HidNpadButton_StickL, HidNpadButton_L, HidNpadButton_ZL}, {HidNpadButton_RightSL, HidNpadButton_RightSR, HidNpadButton_Y, HidNpadButton_X, HidNpadButton_A, HidNpadButton_B, HidNpadButton_StickR, HidNpadButton_R, HidNpadButton_ZR}};
    const bool R = s & HidNpadStyleTag_NpadJoyRight; P.kind = P.in.single ? R ? PK_RIGHT : PK_LEFT : s & HidNpadStyleTag_NpadHandheld ? PK_HAND : s & HidNpadStyleTag_NpadJoyDual ? PK_DUAL : PK_PRO;
    const u64* K = P.in.single ? ONE[R] : TWO; for (int b = 0; b < (P.in.single ? 9 : BUTTONS); b++) { P.hold |= (h & K[b] ? 1u : 0u) << b; P.down |= (d & K[b] ? 1u : 0u) << b; }
    static int seen[PADS] = {}, age[PADS] = {}; if (seen[n] != P.kind + 1 || ++age[n] % 60 == 0) { seen[n] = P.kind + 1; tint(P, n ? (HidNpadIdType)(HidNpadIdType_No1 + n - 1) : HidNpadIdType_Handheld); } // again every second: another controller of the same kind may take the place
}
static void poll(int n) {
    PadState& pad = dev[n]; padUpdate(&pad); Pad& P = pads[n]; P.on = padIsConnected(&pad); Input& i = P.in; i = {}; P.hold = P.down = 0; if (!P.on) return;
    const u64 d = padGetButtonsDown(&pad), h = padGetButtons(&pad); const u32 s = padGetStyleSet(&pad); const HidAnalogStickState l = padGetStickPos(&pad, 0), r = padGetStickPos(&pad, 1);
    const bool L = s & HidNpadStyleTag_NpadJoyLeft, R = s & HidNpadStyleTag_NpadJoyRight; i.plus = d & HidNpadButton_Plus; i.minus = d & HidNpadButton_Minus;
    i.single = (L || R) && !(s & (HidNpadStyleTag_NpadJoyDual | HidNpadStyleTag_NpadFullKey | HidNpadStyleTag_NpadHandheld)); buttons(P, n, d, h, s);
    if (!i.single) {
        stick(l.x, l.y, i.x, i.y); stick(r.x, r.y, i.rx, i.ry); i.a = d & HidNpadButton_A; i.b = d & HidNpadButton_B; i.X = d & HidNpadButton_X; i.Y = d & HidNpadButton_Y; i.l = d & HidNpadButton_L; i.r = d & HidNpadButton_R;
        i.aHeld = h & HidNpadButton_A; i.bHeld = h & HidNpadButton_B; i.zl = h & HidNpadButton_ZL; i.zr = h & HidNpadButton_ZR;
        i.up = d & HidNpadButton_AnyUp; i.down = d & HidNpadButton_AnyDown; i.left = d & HidNpadButton_AnyLeft; i.right = d & HidNpadButton_AnyRight; return;
    }
    // One Joy-Con on its side: the console reports it as if it were held upright, so everything is turned a quarter here
    const u64 A = L ? HidNpadButton_Down : HidNpadButton_X, B = L ? HidNpadButton_Left : HidNpadButton_A, X = L ? HidNpadButton_Right : HidNpadButton_Y, Y = L ? HidNpadButton_Up : HidNpadButton_B;
    if (L) stick(-l.y, l.x, i.x, i.y); else stick(r.y, -r.x, i.x, i.y);
    i.a = d & A; i.b = d & B; i.X = d & X; i.Y = d & Y; i.aHeld = h & A; i.bHeld = h & B; i.zl = h & (L ? HidNpadButton_LeftSL : HidNpadButton_RightSL); i.zr = h & (L ? HidNpadButton_LeftSR : HidNpadButton_RightSR);
    i.left = d & (L ? HidNpadButton_StickLUp : HidNpadButton_StickRDown); i.right = d & (L ? HidNpadButton_StickLDown : HidNpadButton_StickRUp); i.up = d & (L ? HidNpadButton_StickLRight : HidNpadButton_StickRLeft); i.down = d & (L ? HidNpadButton_StickLLeft : HidNpadButton_StickRRight);
    i.plus = d & (HidNpadButton_Plus | HidNpadButton_Minus); i.minus = false; // each Joy-Con has only one of the two
}

// ---- Start and main loop ----
static int complain(const std::string& why) { // a start that fails says so on the screen, it never ends in black
    line("could not start: %s", why.c_str()); closeGuard(); closeWindow(); consoleInit(nullptr); printf("\n\n  " TITLE " could not start.\n\n  %s\n", why.c_str());
    if (!fullMemory()) printf("\n  The album gives a game little memory. Hold R while you start any\n  installed game, and open " TITLE " from the menu that appears.\n");
    printf("\n  Press + to go back.\n"); while (appletMainLoop()) { padUpdate(&any); if (padGetButtonsDown(&any) & HidNpadButton_Plus) break; consoleUpdate(nullptr); } consoleExit(nullptr); closeLog(); return 0;
}
int main(int, char**) {
    mkdir("sdmc:/switch", 0777); mkdir("sdmc:/switch/" NAME, 0777); openLog(); openPads();
    if (R_FAILED(romfsInit())) return complain("The game file is damaged. Copy it to the SD card again.");
    note("window"); if (!openWindow()) return complain("The screen could not be opened.");
    openGuard(); resize(); note((const char*)glGetString(GL_RENDERER));
    std::string why; appletSetCpuBoostMode(ApmCpuBoostMode_FastLoad); bool ok = appInit(why); appletSetCpuBoostMode(ApmCpuBoostMode_Normal); if (!ok) return complain(why);
    note(openSound() ? "sound on" : "sound off"); u64 last = armGetSystemTick();
    while (appletMainLoop()) {
        if (appletGetFocusState() != AppletFocusState_InFocus) appPause();
        frameNo++; resize(); for (int i = 0; i < PADS; i++) poll(i);
        u64 t = armGetSystemTick(); float dt = armTicksToNs(t - last) / 1e9f; last = t; const bool say = frameNo <= 3 || frameNo % 3600 == 0; // the first frames and one line a minute
        if (say) note("frame"); if (!appFrame(dt)) break; shake(dt); step("show"); waiting = true; eglSwapBuffers(dpy, surf); waiting = false;
        if (say) { struct mallinfo q = mallinfo(); line("shown, %d x %d, heap used %zu MB, GL error %x", screen.w, screen.h, (size_t)q.uordblks >> 20, glGetError()); }
    }
    closeGuard(); for (Motor& m : motor) m.t = 0; shake(0); closeSound(); appExit(); closeWindow(); romfsExit(); gpu = nullptr; note("closed"); closeLog(); return 0;
}
#endif
