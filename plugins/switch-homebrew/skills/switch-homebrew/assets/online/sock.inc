// Plain TCP, shared by both platforms. Included by the platform files.
#include <netdb.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#include <cerrno>
static int dial(const std::string& host, int port, bool (*stop)(), std::string& why) {
    addrinfo hint = {}, *all = nullptr; hint.ai_family = AF_INET; hint.ai_socktype = SOCK_STREAM; if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hint, &all) || !all) { why = "The game server could not be found. Is this device online?"; return -1; } int fd = -1;
    for (addrinfo* a = all; a && fd < 0 && !stop(); a = a->ai_next) { // each address gets a few seconds
        fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol); if (fd < 0) continue; int one = 1; setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one); fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK); bool ok = !connect(fd, a->ai_addr, a->ai_addrlen);
        if (!ok && errno == EINPROGRESS) for (int t = 0; t < 60 && !ok && !stop(); t++) { pollfd p = {fd, POLLOUT, 0}; if (poll(&p, 1, 100) <= 0) continue; int e = 0; socklen_t n = sizeof e; if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &e, &n) || e) break; ok = true; } if (!ok) { close(fd); fd = -1; }
    } freeaddrinfo(all); if (fd < 0) why = "The game server did not answer. Check your internet connection."; return fd;
}
