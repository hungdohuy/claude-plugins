// The line to the room server: a WebSocket kept by a thread of its own, so a slow network never holds up a frame.
#pragma once
#include <string>

// ---- Given by the platform layer ----
struct Socket;
Socket* sockOpen(const std::string& host, int port, bool tls, bool (*stop)(), std::string& why); // nullptr: why says what is wrong in words for the player
int sockRead(Socket* s, void* p, int n, int ms); // bytes read, 0 nothing arrived in time, -1 closed or broken
bool sockWrite(Socket* s, const void* p, int n);
void sockClose(Socket* s);
bool threadRun(void (*f)()); void threadJoin(); void threadSleep(int ms); void netExit(); // netExit: give the network services back
struct Lock { Lock(); ~Lock(); }; // the one lock around everything both threads touch
std::string serverHost(int& port, bool& tls);

struct News { // one thing that happened on the line
    enum { TEXT, CLOSED } what = TEXT; std::string text; int code = 0;
};
namespace wire {
    void open(const std::string& path); // drops the old line, if any
    void close();
    void send(const std::string& s);
    bool next(News& l);
    void look();                         // ask for the places taken; the answer comes with looked()
    bool looked(std::string& json);
    void quit();
}

// ---- JSON as the web game writes it ----
#include <vector>
struct Json {
    enum Kind { NONE, NUL, BOOL, NUM, STR, ARR, OBJ } k = NONE; double n = 0; std::string s; std::vector<Json> a; std::vector<std::string> keys;
    static bool parse(const std::string& s, size_t from, Json& out);
    const Json& operator[](const char* key) const; const Json& operator[](size_t i) const; const Json& operator[](int i) const { return (*this)[(size_t)i]; }
    explicit operator bool() const { return k == BOOL || k == NUM ? n != 0 : k == STR ? !s.empty() : k == ARR || k == OBJ; }
    bool has() const { return k != NONE; } bool arr() const { return k == ARR; } bool str() const { return k == STR; } size_t size() const { return a.size(); }
    float f(float lo = -1e6f, float hi = 1e6f) const; int i(int lo = -1000000, int hi = 1000000) const { return (int)f(lo, hi); } double big() const { return k == NUM && n > 0 && n < 1e12 ? n : 0; }
    std::string text(size_t max) const; // for the screen: at most this many letters
};
struct Out { // builds one message
    std::string s; bool first = true;
    void sep() { if (!first) s += ','; first = false; } Out& open(char c) { sep(); s += c; first = true; return *this; } Out& close(char c) { s += c; first = false; return *this; }
    Out& key(const char* k) { sep(); s += '"'; s += k; s += "\":"; first = true; return *this; }
    Out& num(double v, int digits = 0); Out& str(const std::string& t); Out& raw(const std::string& t) { sep(); s += t; return *this; }
};
