// VISL: the small web server. One request at a time, only small answers.
#pragma once
#include <chrono>
#include "community.hpp"
#include "mods.hpp"
#ifdef _WIN32
#include <winsock2.h>
#define CLOSE closesocket
typedef int slen;
#else
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#define CLOSE close
typedef socklen_t slen;
#endif
#define WEB_PORT 9470
#ifdef MSG_NOSIGNAL
#define SF MSG_NOSIGNAL
#else
#define SF 0
#endif
inline bool web_more(const std::string &q, Reply &r) { // the Community tab
    const size_t a = q.find(' '), b = a == std::string::npos ? a : q.find(' ', a + 1);
    return b != std::string::npos && community::answer(q.substr(0, a), q.substr(a + 1, b - a - 1), q, r);
}
inline void limit(int s, int sec) {
#ifdef _WIN32
    DWORD t = sec * 1000;
#else
    timeval t{sec, 0};
#endif
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&t, sizeof t);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&t, sizeof t);
}
inline int web_open() {
    int s = (int)socket(AF_INET, SOCK_STREAM, 0), on = 1;
    if (s < 0) return -1;
#ifndef _WIN32
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char *)&on, sizeof on);
#endif
    (void)on;
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(WEB_PORT);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(s, (sockaddr *)&a, sizeof a) || listen(s, 8)) {
        CLOSE(s);
        return -1;
    }
    limit(s, 1);
    return s;
}
inline void web_one(int c) {
    limit(c, 2);
    std::string q;
    char b[4096]; // browsers open connections ahead and say nothing on them
    while (q.find("\r\n\r\n") == std::string::npos && q.size() < 16384) {
        int n = (int)recv(c, b, sizeof b, 0);
        if (n <= 0) break;
        q.append(b, n);
    }
    if (q.find("\r\n\r\n") != std::string::npos) {
        const auto t0 = std::chrono::steady_clock::now();
        Reply r;
        if (!web_more(q, r)) r = answer(q);
        limit(c, 5);
        const long long ms =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        if (ms > 700)
            logf("web: %s took %lld ms", q.substr(0, std::min<size_t>(q.find_first_of("?\r"), 60)).c_str(), ms);
        char h[256];
        int n = snprintf(
            h, sizeof h,
            "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: %s\r\nConnection: close\r\n\r\n",
            r.code, r.type, r.body.size(),
            !strncmp(r.type, "image/", 6) || !strncmp(r.type, "font/", 5) ? "private, max-age=604800" : "no-store");
        std::string o(h, n);
        o += r.body;
        for (size_t i = 0; i < o.size();) {
            int k = (int)send(c, o.data() + i, (int)(o.size() - i), SF);
            if (k <= 0) break;
            i += k;
        }
    }
    CLOSE(c);
}
