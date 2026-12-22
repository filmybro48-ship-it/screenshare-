// Minimal blocking TCP helpers for the test tools (POSIX tested; Winsock branch compiled only in Windows CI).
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using sock_t = SOCKET;
static const sock_t kBad = INVALID_SOCKET;
inline void net_init() { WSADATA d; WSAStartup(MAKEWORD(2, 2), &d); }
inline void net_close(sock_t s) { closesocket(s); }
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
using sock_t = int;
static const sock_t kBad = -1;
inline void net_init() {}
inline void net_close(sock_t s) { close(s); }
#endif

inline void net_nodelay(sock_t s) { int one = 1; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char*)&one, sizeof one); }

inline sock_t net_listen_accept(uint16_t port) {
  sock_t l = socket(AF_INET, SOCK_STREAM, 0);
  int one = 1; setsockopt(l, SOL_SOCKET, SO_REUSEADDR, (const char*)&one, sizeof one);
  sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_ANY); a.sin_port = htons(port);
  if (bind(l, (sockaddr*)&a, sizeof a) != 0 || listen(l, 1) != 0) { perror("listen"); return kBad; }
  fprintf(stderr, "listening on %u\n", port);
  sock_t c = accept(l, nullptr, nullptr);
  net_close(l);
  if (c != kBad) net_nodelay(c);
  return c;
}
inline sock_t net_connect(const std::string& host, uint16_t port, int retries = 50) {
  for (int i = 0; i < retries; i++) {
    sock_t s = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(port);
    inet_pton(AF_INET, host.c_str(), &a.sin_addr);
    if (connect(s, (sockaddr*)&a, sizeof a) == 0) { net_nodelay(s); return s; }
    net_close(s);
#ifdef _WIN32
    Sleep(100);
#else
    usleep(100000);
#endif
  }
  return kBad;
}
inline bool net_send_all(sock_t s, const uint8_t* p, size_t n) {
  while (n) {
#ifdef _WIN32
    int w = send(s, (const char*)p, (int)n, 0);
#else
    ssize_t w = send(s, p, n, MSG_NOSIGNAL);
#endif
    if (w <= 0) return false;
    p += w; n -= size_t(w);
  }
  return true;
}
// returns >0 bytes, 0 = closed, -1 = error, -2 = timeout
inline int net_recv(sock_t s, uint8_t* p, size_t n, int timeout_ms) {
#ifndef _WIN32
  pollfd pf{s, POLLIN, 0};
  int r = poll(&pf, 1, timeout_ms);
  if (r == 0) return -2;
  if (r < 0) return -1;
  ssize_t g = recv(s, p, n, 0);
#else
  fd_set f; FD_ZERO(&f); FD_SET(s, &f); timeval tv{timeout_ms / 1000, (timeout_ms % 1000) * 1000};
  int r = select(0, &f, nullptr, nullptr, &tv);
  if (r == 0) return -2;
  if (r < 0) return -1;
  int g = recv(s, (char*)p, (int)n, 0);
#endif
  return g < 0 ? -1 : (int)g;
}
