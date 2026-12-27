// Include this in platform_linux.cpp. Needs: #include <mutex>, <thread>, <chrono>, "link.h", "sock.inc" above it.
// ---- Network for tests: a room server on this PC, without encryption. SERVER=host:port ----
static std::mutex netLock; Lock::Lock() { netLock.lock(); } Lock::~Lock() { netLock.unlock(); } static std::thread netThread;
bool threadRun(void (*f)()) { netThread = std::thread(f); return true; } void threadJoin() { netThread.join(); } void threadSleep(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); } void netExit() {}
std::string serverHost(int& port, bool& tls) { tls = false; std::string s = getenv("SERVER") ? getenv("SERVER") : "127.0.0.1:8788"; size_t c = s.find(':'); port = atoi(s.c_str() + c + 1); return s.substr(0, c); }
struct Socket { int fd; };
Socket* sockOpen(const std::string& host, int port, bool, bool (*stop)(), std::string& why) { int fd = dial(host, port, stop, why); return fd < 0 ? nullptr : new Socket{fd}; }
int sockRead(Socket* s, void* p, int n, int ms) { pollfd q = {s->fd, POLLIN, 0}; if (poll(&q, 1, ms) <= 0) return 0; int r = recv(s->fd, p, n, 0); return r > 0 ? r : r < 0 && errno == EAGAIN ? 0 : -1; }
bool sockWrite(Socket* s, const void* p, int n) { const char* b = (const char*)p; while (n > 0) { int r = send(s->fd, b, n, MSG_NOSIGNAL); if (r > 0) { b += r; n -= r; } else if (r < 0 && errno == EAGAIN) threadSleep(1); else return false; } return true; }
void sockClose(Socket* s) { close(s->fd); delete s; }
