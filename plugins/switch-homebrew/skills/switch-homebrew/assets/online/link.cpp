#include "link.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <algorithm>

// ---- JSON ----
static const Json NOTHING;
const Json& Json::operator[](const char* key) const { if (k == OBJ) for (size_t i = 0; i < keys.size(); i++) if (keys[i] == key) return a[i]; return NOTHING; }
const Json& Json::operator[](size_t i) const { return k == ARR && i < a.size() ? a[i] : NOTHING; }
float Json::f(float lo, float hi) const { if (k != NUM || !std::isfinite(n)) return lo > 0 ? lo : hi < 0 ? hi : 0; return (float)(n < lo ? lo : n > hi ? hi : n); }
std::string Json::text(size_t max) const {
    std::string o; size_t n = 0; for (size_t i = 0; i < s.size() && n < max; n++) { unsigned char c = s[i]; int l = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4; if (l == 1 && c < 32) o += ' '; else o.append(s, i, l); i += l; } return o;
}
struct Reader {
    const char *p, *e; int left = 6000; // values allowed in one message, so nobody can fill the memory
    void ws() { while (p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++; }
    bool word(const char* w) { size_t n = strlen(w); if ((size_t)(e - p) < n || memcmp(p, w, n)) return false; p += n; return true; }
    static void utf(std::string& o, unsigned c) { if (c < 0x80) o += (char)c; else if (c < 0x800) { o += (char)(0xC0 | c >> 6); o += (char)(0x80 | (c & 63)); } else if (c < 0x10000) { o += (char)(0xE0 | c >> 12); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); } else { o += (char)(0xF0 | c >> 18); o += (char)(0x80 | (c >> 12 & 63)); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); } }
    bool hex4(unsigned& v) { if (e - p < 4) return false; v = 0; for (int i = 0; i < 4; i++) { char c = *p++; int d = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; if (d < 0) return false; v = v * 16 + d; } return true; }
    bool string(std::string& o) {
        if (p >= e || *p != '"') return false; p++; while (p < e && *p != '"') { if (*p != '\\') { o += *p++; continue; } if (++p >= e) return false; char c = *p++; switch (c) { case 'n': o += '\n'; break; case 't': o += '\t'; break; case 'r': case 'b': case 'f': break; case 'u': { unsigned v, w; if (!hex4(v)) return false; if (v >= 0xD800 && v < 0xDC00 && e - p >= 6 && p[0] == '\\' && p[1] == 'u') { p += 2; if (!hex4(w)) return false; v = 0x10000 + ((v - 0xD800) << 10) + (w - 0xDC00); if (v > 0x10FFFF) v = '?'; } utf(o, v); break; } default: o += c; } } if (p >= e) return false; p++; return true;
    }
    bool value(Json& o, int deep) {
        ws(); if (p >= e || deep > 12 || --left < 0) return false;
        if (*p == '"') { o.k = Json::STR; return string(o.s); } if (word("null")) { o.k = Json::NUL; return true; } if (word("true")) { o.k = Json::BOOL; o.n = 1; return true; } if (word("false")) { o.k = Json::BOOL; return true; }
        if (*p == '[' || *p == '{') { bool ob = *p == '{'; char end = ob ? '}' : ']'; o.k = ob ? Json::OBJ : Json::ARR; p++; ws(); if (p < e && *p == end) { p++; return true; } while (true) { if (ob) { ws(); o.keys.emplace_back(); if (!string(o.keys.back())) return false; ws(); if (p >= e || *p++ != ':') return false; } o.a.emplace_back(); if (!value(o.a.back(), deep + 1)) return false; ws(); if (p >= e) return false; if (*p == ',') { p++; continue; } if (*p != end) return false; p++; return true; } }
        char b[40]; size_t n = 0; while (p < e && n < sizeof b - 1 && strchr("+-0123456789.eE", *p) && *p) b[n++] = *p++; b[n] = 0; char* q; o.n = strtod(b, &q); o.k = Json::NUM; return n && !*q;
    }
};
bool Json::parse(const std::string& s, size_t from, Json& out) { if (from > s.size()) return false; Reader r{s.data() + from, s.data() + s.size()}; out = {}; if (!r.value(out, 0)) { out = {}; return false; } r.ws(); return r.p == r.e; }
Out& Out::num(double v, int d) { sep(); if (!std::isfinite(v)) v = 0; char b[40]; int n = snprintf(b, sizeof b, "%.*f", d, v); if (d) { while (n > 1 && b[n - 1] == '0') n--; if (b[n - 1] == '.') n--; } s.append(!strncmp(b, "-0", n) && n == 2 ? "0" : std::string(b, n)); return *this; }
Out& Out::str(const std::string& t) { sep(); s += '"'; for (unsigned char c : t) { if (c == '"' || c == '\\') { s += '\\'; s += (char)c; } else if (c < 32) s += ' '; else s += (char)c; } s += '"'; return *this; }

// ---- What both threads share ----
namespace {
    unsigned want = 0, have = 0; bool on = false, done = false, running = false, ask = false; std::string path, answer; bool answered = false; std::deque<std::string> outq; std::deque<News> inq; size_t held = 0; unsigned now = 0;
    bool stopped() { Lock l; return done || !on || want != now; }
    bool never() { Lock l; return done || on; } // asking for the places taken gives way to joining a room
    void post(int what, std::string s, int code) { Lock l; if (want != now || !on) return; held += s.size(); News q; q.what = (decltype(q.what))what; q.text = std::move(s); q.code = code; inq.push_back(std::move(q)); if (what == News::CLOSED) on = false; }
    unsigned seed = 0x5bd1e995; unsigned roll() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
    bool frame(Socket* s, int op, const std::string& t) { // clients must mask what they send
        std::string b; b += (char)(0x80 | op); size_t n = t.size(); if (n < 126) b += (char)(0x80 | n); else if (n < 65536) { b += (char)(0x80 | 126); b += (char)(n >> 8); b += (char)n; } else return false; unsigned m = roll(); char k[4]; memcpy(k, &m, 4); b.append(k, 4); size_t at = b.size(); b += t; for (size_t i = 0; i < n; i++) b[at + i] ^= k[i & 3]; return sockWrite(s, b.data(), (int)b.size());
    }
    // Head of an answer up to the empty line; what follows stays in buf
    bool head(Socket* s, std::string& buf, std::string& h, bool (*stop)()) { char b[2048]; for (int t = 0; t < 400; t++) { size_t e = buf.find("\r\n\r\n"); if (e != std::string::npos) { h = buf.substr(0, e); buf.erase(0, e + 4); return true; } if (buf.size() > 16384 || stop()) return false; int n = sockRead(s, b, sizeof b, 25); if (n < 0) return false; buf.append(b, n); } return false; }
    std::string request(const std::string& p, const char* more) { int port; bool tls; std::string h = serverHost(port, tls); if (port != (tls ? 443 : 80)) h += ":" + std::to_string(port); return "GET " + p + " HTTP/1.1\r\nHost: " + h + "\r\nUser-Agent: " NAME "-switch\r\n" + more + "\r\n"; }
    void session(const std::string& p) {
        int port; bool tls; std::string host = serverHost(port, tls), why; Socket* s = sockOpen(host, port, tls, stopped, why); if (!s) return post(News::CLOSED, why, 0);
        static const char* A = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; std::string key; for (int i = 0; i < 21; i++) key += A[roll() >> 8 & 63]; key += 'A'; key += "=="; // 16 random bytes in base 64
        std::string r = request(p, ("Upgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: " + key + "\r\n").c_str()), buf, h; if (!sockWrite(s, r.data(), (int)r.size()) || !head(s, buf, h, stopped) || h.compare(0, 12, "HTTP/1.1 101")) { sockClose(s); return post(News::CLOSED, h.size() < 12 ? "The game server did not answer. Try again." : "The game server is not available right now (" + h.substr(9, 3) + ").", 0); }
        std::string msg; int kind = 0, code = 1006, beat = 0; char b[4096]; bool open = true; 
        while (open) {
            std::deque<std::string> q; { Lock l; q.swap(outq); if (want != now) q.clear(); } if (stopped()) { frame(s, 8, std::string("\x03\xE8", 2)); break; } for (auto& t : q) if (!frame(s, 1, t)) { open = false; break; } if (!open) break;
            int n = sockRead(s, b, sizeof b, 5); if (n < 0) break; if ((beat += n ? 1 : 5) > 20000) { beat = 0; if (!frame(s, 1, "ping")) break; } buf.append(b, n); size_t at = 0;
            while (open && buf.size() - at >= 2) {
                unsigned char c0 = buf[at], c1 = buf[at + 1]; size_t len = c1 & 127, hd = 2; if (len == 126) { if (buf.size() - at < 4) break; len = (unsigned char)buf[at + 2] << 8 | (unsigned char)buf[at + 3]; hd = 4; } else if (len == 127) { if (buf.size() - at < 10) break; len = 0; for (int i = 0; i < 8; i++) len = len << 8 | (unsigned char)buf[at + 2 + i]; hd = 10; } if (c1 & 128 || len > 262144) { code = 1002; open = false; break; } if (buf.size() - at < hd + len) break;
                std::string t = buf.substr(at + hd, len); at += hd + len; int op = c0 & 15; if (op == 8) { code = len >= 2 ? (unsigned char)t[0] << 8 | (unsigned char)t[1] : 1005; frame(s, 8, t.substr(0, 2)); open = false; } else if (op == 9) { if (!frame(s, 10, t)) open = false; } else if (op == 10) {} else { if (op) { kind = op; msg.clear(); } msg += t; if (msg.size() > 262144) { code = 1009; open = false; break; } if (c0 & 128) { bool full; { Lock l; full = held > 2000000; } if (full) { open = false; break; } if (kind == 1) post(News::TEXT, std::move(msg), 0); msg.clear(); } }
            } buf.erase(0, at);
        } sockClose(s); post(News::CLOSED, "", code);
    }
    void rooms() { // one small web request
        int port; bool tls; std::string host = serverHost(port, tls), why, buf, h, r = request("/rooms", "Connection: close\r\n"); Socket* s = sockOpen(host, port, tls, never, why); if (s) { char b[1024]; if (sockWrite(s, r.data(), (int)r.size()) && head(s, buf, h, never)) for (int t = 0; t < 200 && buf.size() < 8192 && (buf.find("}}") == std::string::npos) && !never(); t++) { int n = sockRead(s, b, sizeof b, 25); if (n < 0) break; buf.append(b, n); } sockClose(s); }
        size_t a = buf.find('{'), e = buf.rfind('}'); Lock l; answer = a != std::string::npos && e != std::string::npos && e > a ? buf.substr(a, e - a + 1) : ""; answered = true;
    }
    void work() { while (true) { int job = 0; std::string p; { Lock l; if (done) return; if (on && have != want) { have = now = want; p = path; job = 1; } else if (ask) { ask = false; job = 2; } } if (job == 1) session(p); else if (job == 2) rooms(); else threadSleep(15); } }
    bool ready() { if (!running) running = threadRun(work); return running; }
}
void wire::open(const std::string& p) { { Lock l; want++; path = p; on = true; outq.clear(); inq.clear(); held = 0; for (unsigned char c : p) seed = (seed ^ c) * 16777619u; seed |= 1; } if (!ready()) { Lock l; News q; q.what = News::CLOSED; q.text = "The network could not be started."; inq.push_back(q); on = false; } }
void wire::close() { Lock l; on = false; outq.clear(); inq.clear(); held = 0; }
void wire::send(const std::string& s) { Lock l; if (on && outq.size() < 400) outq.push_back(s); }
bool wire::next(News& o) { Lock l; if (inq.empty()) return false; o = std::move(inq.front()); inq.pop_front(); held -= std::min(held, o.text.size()); return true; }
void wire::look() { { Lock l; ask = true; } ready(); }
bool wire::looked(std::string& j) { Lock l; if (!answered) return false; answered = false; j = answer; return true; }
void wire::quit() { if (!running) return; { Lock l; done = true; } threadJoin(); running = false; netExit(); }
