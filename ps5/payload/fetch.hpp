// VISL: downloads from GitHub. Only https, only GitHub's own addresses, the server's certificate is always checked.
// A download that breaks off goes on where it stopped. Also builds on a PC (test/fetch.cpp).
#pragma once
#include "tls_config.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/sha256.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <string>
#include <vector>
#ifdef _WIN32
#define NOMINMAX
#define MMNOSOUND
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#define FETCH_CLOSE closesocket
#else
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#define FETCH_CLOSE ::close
#endif
extern "C" const unsigned char visl_roots[]; // { u16 size, certificate } again and again, size 0 at the end

namespace fetch {
using Take = std::function<bool(const char *, size_t)>; // false = stop
struct Result {
    std::string err;
    long long size = 0; // all bytes of the file
    std::string sha;
    bool ok() const {
        return err.empty();
    }
};

inline bool ends(const std::string &s, const char *e) {
    const size_t n = strlen(e);
    return s.size() >= n && !s.compare(s.size() - n, n, e);
}
inline bool may(const std::string &host) {
    return host == "github.com" || host == "codeload.github.com" || ends(host, ".githubusercontent.com");
}
inline bool split(const std::string &url, std::string &host, std::string &path) {
    if (url.compare(0, 8, "https://") || url.size() > 4000) return false;
    for (unsigned char c : url)
        if (c <= 32 || c > 126) return false;
    const size_t a = url.find_first_of("/?#", 8);
    host = url.substr(8, a == std::string::npos ? a : a - 8);
    path = a == std::string::npos ? "/" : url.substr(a, url.find('#', a) - a);
    if (path.empty() || path[0] != '/') path = "/" + path;
    for (char &c : host) c = (char)tolower((unsigned char)c);
    return may(host); // no port, no user: those are not in the list either
}

inline mbedtls_x509_crt *roots() { // made once, kept
    static mbedtls_x509_crt *all = [] {
        auto *c = new mbedtls_x509_crt;
        mbedtls_x509_crt_init(c);
        for (const unsigned char *p = visl_roots; p[0] | p[1];) {
            const size_t n = p[0] | p[1] << 8;
            mbedtls_x509_crt_parse_der_nocopy(c, p + 2, n);
            p += 2 + n;
        }
        return c;
    }();
    return all;
}

// ---- where a host is. Many consoles use a DNS server of their own (nanoDNS and the like); when that one does not run,
// no name is found, and waiting for it takes long. So a public one is asked first, for GitHub's names only; on a
// network that blocks those, the console's own. The certificate is checked after that as always.
using Places = std::vector<uint32_t>;              // IPv4, as in sockaddr_in
inline bool g_own_dns = true, g_public_dns = true; // tests: false = it does not answer
inline std::atomic<long long> g_own_first{0}; // until then the own one is asked first: the public ones are blocked here
inline void add_place(Places &p, uint32_t ip) {
    const unsigned top = ntohl(ip) >> 24;
    if (!top || top == 127 || p.size() >= 8) return; // a blocker's answer
    for (uint32_t x : p)
        if (x == ip) return;
    p.push_back(ip);
}
inline void own_dns(const std::string &host, Places &p) {
    addrinfo want{}, *list = nullptr;
    want.ai_family = AF_INET;
    want.ai_socktype = SOCK_STREAM;
    if (!g_own_dns || getaddrinfo(host.c_str(), "443", &want, &list) || !list) return;
    for (auto *a = list; a; a = a->ai_next)
        if (a->ai_family == AF_INET) add_place(p, ((sockaddr_in *)a->ai_addr)->sin_addr.s_addr);
    freeaddrinfo(list);
}
inline bool dns_name(const unsigned char *b, size_t n, size_t &i) { // steps over a name
    while (i < n) {
        const unsigned k = b[i];
        if (!k) return i++, true;
        if (k >= 192) return i += 2, i <= n;
        if (k > 63) return false;
        i += k + 1;
    }
    return false;
}
inline void dns_read(const unsigned char *b, size_t n, const std::string &ask, Places &p) { // ask: what was sent
    if (n < ask.size() || memcmp(b, ask.data(), 2) || !(b[2] & 128) || b[3] & 15 ||
        memcmp(b + 12, ask.data() + 12, ask.size() - 12))
        return;
    size_t i = ask.size();
    for (int left = b[6] << 8 | b[7]; left > 0; left--) {
        if (!dns_name(b, n, i) || i + 10 > n) return;
        const unsigned type = b[i] << 8 | b[i + 1], kind = b[i + 2] << 8 | b[i + 3], size = b[i + 8] << 8 | b[i + 9];
        i += 10;
        if (i + size > n) return;
        if (type == 1 && kind == 1 && size == 4) {
            uint32_t ip;
            memcpy(&ip, b + i, 4);
            add_place(p, ip);
        }
        i += size;
    }
}
inline std::string dns_ask(const std::string &host, unsigned id) {
    std::string q = {(char)(id >> 8), (char)id, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0};
    for (size_t a = 0; a < host.size();) {
        size_t e = host.find('.', a);
        if (e == std::string::npos) e = host.size();
        q += (char)(e - a);
        q.append(host, a, e - a);
        a = e + 1;
    }
    return q + std::string("\0\0\1\0\1", 5);
}
inline void public_dns(const std::string &host, Places &p) {
    if (!g_public_dns || !may(host)) return;
    for (const unsigned char *s : {(const unsigned char *)"\1\1\1\1", (const unsigned char *)"\10\10\10\10",
                                   (const unsigned char *)"\11\11\11\11"}) {
        const int fd = (int)::socket(AF_INET, SOCK_DGRAM, 0);
        if (fd < 0) continue;
#ifdef _WIN32
        DWORD t = 2000;
#else
        timeval t{2, 0};
#endif
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&t, sizeof t);
        sockaddr_in to{};
        to.sin_family = AF_INET;
        to.sin_port = htons(53);
        memcpy(&to.sin_addr, s, 4);
        const std::string q = dns_ask(host, (unsigned)time(nullptr) * 2654435761u >> 16 ^ (unsigned)fd * 257);
        unsigned char b[1024];
        if (!::connect(fd, (sockaddr *)&to, sizeof to) && ::send(fd, q.data(), (int)q.size(), 0) == (int)q.size()) {
            const int n = (int)::recv(fd, (char *)b, sizeof b, 0);
            if (n > 0) dns_read(b, (size_t)n, q, p);
        }
        FETCH_CLOSE(fd);
        if (!p.empty()) return;
    }
}
inline Places places(const std::string &host) {
    Places p;
    const long long now = time(nullptr);
    const bool own = now < g_own_first && g_own_first - now <= 600;
    if (own) own_dns(host, p);
    if (p.empty()) public_dns(host, p);
    if (p.empty() && !own) {
        own_dns(host, p);
        if (!p.empty()) g_own_first = now + 600;
    }
    return p;
}

class Line { // one connection
    int fd = -1;
    bool up = false;
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config conf;
    mbedtls_entropy_context ent;
    mbedtls_ctr_drbg_context rnd;
    static int put(void *c, const unsigned char *b, size_t n) {
#ifdef _WIN32
        const int k = (int)::send(((Line *)c)->fd, (const char *)b, (int)n, 0);
#else
        const int k = (int)::send(((Line *)c)->fd, b, n, MSG_NOSIGNAL);
#endif
        return k >= 0 ? k : -1;
    }
    static int get(void *c, unsigned char *b, size_t n) {
        const int k = (int)::recv(((Line *)c)->fd, (char *)b, (int)n, 0);
        return k >= 0 ? k : -1;
    }

  public:
    Line() {
        mbedtls_ssl_init(&ssl);
        mbedtls_ssl_config_init(&conf);
        mbedtls_entropy_init(&ent);
        mbedtls_ctr_drbg_init(&rnd);
    }
    ~Line() {
        if (up) mbedtls_ssl_close_notify(&ssl);
        if (fd >= 0) FETCH_CLOSE(fd);
        mbedtls_ssl_free(&ssl);
        mbedtls_ssl_config_free(&conf);
        mbedtls_ctr_drbg_free(&rnd);
        mbedtls_entropy_free(&ent);
    }
    Line(const Line &) = delete;
    std::string open(const std::string &host) {
        const Places where = places(host);
        if (where.empty()) return "The PS5 cannot find GitHub. Check its internet connection and DNS.";
        for (size_t i = 0; i < where.size() && fd < 0; i++) {
            fd = (int)::socket(AF_INET, SOCK_STREAM, 0);
            if (fd < 0) continue;
#ifdef _WIN32
            DWORD t = 20000;
#else
            timeval t{20, 0};
            int one = 1;
            setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
            setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&t, sizeof t);
            setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, (const char *)&t, sizeof t);
            sockaddr_in to{};
            to.sin_family = AF_INET;
            to.sin_port = htons(443);
            to.sin_addr.s_addr = where[i];
            if (::connect(fd, (sockaddr *)&to, sizeof to)) {
                FETCH_CLOSE(fd);
                fd = -1;
            }
        }
        if (fd < 0) return "GitHub does not answer.";
        int r = mbedtls_ctr_drbg_seed(&rnd, mbedtls_entropy_func, &ent, (const unsigned char *)"VISL", 4);
        if (!r)
            r = mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                            MBEDTLS_SSL_PRESET_DEFAULT);
        if (r) return "The secure connection could not be set up (" + std::to_string(r) + ").";
        mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_REQUIRED);
        mbedtls_ssl_conf_ca_chain(&conf, roots(), nullptr);
        mbedtls_ssl_conf_rng(&conf, mbedtls_ctr_drbg_random, &rnd);
        if ((r = mbedtls_ssl_setup(&ssl, &conf)) || (r = mbedtls_ssl_set_hostname(&ssl, host.c_str())))
            return "The secure connection could not be set up (" + std::to_string(r) + ").";
        mbedtls_ssl_set_bio(&ssl, this, put, get, nullptr);
        if ((r = mbedtls_ssl_handshake(&ssl))) {
            const uint32_t f = mbedtls_ssl_get_verify_result(&ssl);
            if (f != (uint32_t)-1 && f & (MBEDTLS_X509_BADCERT_EXPIRED | MBEDTLS_X509_BADCERT_FUTURE))
                return "The date of the PS5 is wrong, so the connection to GitHub cannot be checked. Set the date and "
                       "time.";
            if (f && f != (uint32_t)-1)
                return "The connection is not safe: this is not GitHub (" + std::to_string(f) + ").";
            return "The secure connection failed (" + std::to_string(r) + ").";
        }
        up = true;
        return "";
    }
    bool write(const std::string &s) {
        for (size_t i = 0; i < s.size();) {
            const int k = mbedtls_ssl_write(&ssl, (const unsigned char *)s.data() + i, s.size() - i);
            if (k <= 0) return false;
            i += k;
        }
        return true;
    }
    int read(char *b, size_t n) { // 0 = the end, < 0 = broken off
        for (;;) {
            const int k = mbedtls_ssl_read(&ssl, (unsigned char *)b, n);
            if (k == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) return 0;
            if (k != MBEDTLS_ERR_SSL_WANT_READ && k != MBEDTLS_ERR_SSL_WANT_WRITE) return k;
        }
    }
};

struct Head {
    int code = 0;
    long long length = -1, from = -1, whole = -1;
    bool chunked = false;
    std::string to;
};
inline bool number(const std::string &s, long long &n) {
    if (s.empty() || s.size() > 15 || s.find_first_not_of("0123456789") != std::string::npos) return false;
    n = atoll(s.c_str());
    return true;
}
inline bool head(const std::string &t, Head &h) {
    if (t.compare(0, 7, "HTTP/1.") || t.size() < 12) return false;
    h.code = atoi(t.c_str() + 9);
    for (size_t a = t.find("\r\n"); a != std::string::npos && a + 2 < t.size();) {
        a += 2;
        const size_t e = t.find("\r\n", a), c = t.find(':', a);
        if (e == std::string::npos || e == a) break;
        if (c != std::string::npos && c < e) {
            std::string k = t.substr(a, c - a);
            for (char &x : k) x = (char)tolower((unsigned char)x);
            size_t b = c + 1, z = e;
            while (b < z && (t[b] == ' ' || t[b] == '\t')) b++;
            while (z > b && (t[z - 1] == ' ' || t[z - 1] == '\t')) z--;
            const std::string v = t.substr(b, z - b);
            if (k == "content-length" && !number(v, h.length)) return false;
            if (k == "transfer-encoding") h.chunked = true;
            if (k == "location") h.to = v;
            if (k == "content-range") { // bytes 100-199/200
                const size_t m = v.find('-'), s = v.find('/');
                if (v.compare(0, 6, "bytes ") || m == std::string::npos || s == std::string::npos ||
                    !number(v.substr(6, m - 6), h.from) || !number(v.substr(s + 1), h.whole))
                    return false;
            }
        }
        a = e;
    }
    return h.code >= 100 && h.code < 600;
}

// One try. have = bytes that are here already. again = another try makes sense.
inline std::string once(std::string url, long long &have, long long &whole, long long most, const Take &take,
                        const std::function<void()> &fresh, const std::atomic<bool> *stop, bool &again) {
    again = true;
    for (int hop = 0; hop < 6; hop++) {
        std::string host, path;
        if (!split(url, host, path)) return again = false, "The link leads away from GitHub.";
        Line l;
        if (std::string e = l.open(host); !e.empty()) return e;
        std::string q = "GET " + path + " HTTP/1.1\r\nHost: " + host +
                        "\r\nUser-Agent: VISL\r\nAccept: */*\r\nAccept-Encoding: identity\r\nConnection: close\r\n";
        if (have) q += "Range: bytes=" + std::to_string(have) + "-\r\n";
        if (!l.write(q + "\r\n")) return "GitHub closed the connection.";
        static thread_local char b[16384];
        std::string t;
        size_t end;
        while ((end = t.find("\r\n\r\n")) == std::string::npos) {
            const int k = l.read(b, sizeof b);
            if (k <= 0) return "GitHub closed the connection.";
            t.append(b, k);
            if (t.size() > 65536) return again = false, "The answer of GitHub makes no sense.";
        }
        Head h;
        if (!head(t.substr(0, end + 2), h)) return again = false, "The answer of GitHub makes no sense.";
        if (h.code == 301 || h.code == 302 || h.code == 303 || h.code == 307 || h.code == 308) {
            if (h.to.empty()) return again = false, "The answer of GitHub makes no sense.";
            url = h.to[0] == '/' && h.to.compare(0, 2, "//") ? "https://" + host + h.to : h.to;
            continue;
        }
        if (h.code == 404) return again = false, "This file is not on GitHub any more.";
        if (h.code == 429 || h.code == 403) return again = false, "GitHub is busy. Try again in a few minutes.";
        if (h.code != 200 && h.code != 206)
            return again = h.code >= 500, "GitHub answered with error " + std::to_string(h.code) + ".";
        if (h.code == 206 && h.from != have) return again = false, "The answer of GitHub makes no sense.";
        if (h.code == 200 && have) have = 0, fresh(); // the whole file again
        if (h.code == 206)
            whole = h.whole;
        else
            whole = h.chunked ? -1 : h.length;
        if (whole > most) return again = false, "The file is too big.";
        std::string rest = t.substr(end + 4), line;
        long long left = h.chunked ? 0 : h.length; // of this answer or this chunk, -1 = until the end
        int part = h.chunked ? 1 : 0; // 1 = the size of a chunk comes, 2 = the line end behind one, 3 = last lines
        const char *p = rest.data();
        size_t n = rest.size();
        for (;;) {
            while (n) {
                if (part) {
                    const char c = *p++;
                    n--;
                    if (c != '\n') {
                        if (c != '\r') line += c;
                        if (line.size() > 200) return again = false, "The answer of GitHub makes no sense.";
                        continue;
                    }
                    if (part == 2) {
                        if (!line.empty()) return again = false, "The answer of GitHub makes no sense.";
                        part = 1;
                    } else if (part == 3) {
                        if (line.empty()) {
                            whole = have;
                            return "";
                        }
                    } else {
                        char *e;
                        if (line.empty() || !isxdigit((unsigned char)line[0]))
                            return again = false, "The answer of GitHub makes no sense.";
                        left = strtoll(line.c_str(), &e, 16);
                        if (left < 0 || left > most || (*e && *e != ';' && *e != ' '))
                            return again = false, "The answer of GitHub makes no sense.";
                        part = left ? 0 : 3;
                    }
                    line.clear();
                    continue;
                }
                const size_t k = left >= 0 && (long long)n > left ? (size_t)left : n;
                if (have + (long long)k > most) return again = false, "The file is too big.";
                if (k && !take(p, k)) return again = false, "The file could not be saved. Is there enough free space?";
                have += k;
                p += k;
                n -= k;
                if (left >= 0) left -= k;
                if (!left && h.chunked)
                    part = 2;
                else if (!left)
                    return "";
            }
            if (!part && !left && !h.chunked) return "";
            if (stop && *stop) return again = false, "Stopped.";
            const int k = l.read(b, sizeof b);
            if (!k && left < 0 && !h.chunked) return whole = have, "";
            if (k <= 0) return "The connection broke off.";
            p = b;
            n = k;
        }
    }
    return again = false, "The link leads around in circles.";
}

struct Sum { // the fingerprint while it comes in
    mbedtls_sha256_context c;
    Sum() {
        mbedtls_sha256_init(&c);
        clear();
    }
    ~Sum() {
        mbedtls_sha256_free(&c);
    }
    void clear() {
        mbedtls_sha256_starts(&c, 0);
    }
    void add(const void *p, size_t n) {
        mbedtls_sha256_update(&c, (const unsigned char *)p, n);
    }
    std::string hex() {
        unsigned char h[32];
        char o[65];
        mbedtls_sha256_finish(&c, h);
        for (int i = 0; i < 32; i++) snprintf(o + i * 2, 3, "%02x", h[i]);
        return o;
    }
};

using Tell = std::function<void(long long have, long long whole)>;
inline Result get(const std::string &url, long long most, const Take &take, const std::function<void()> &fresh,
                  const Tell &tell = {}, const std::atomic<bool> *stop = nullptr) {
    Result r;
    Sum sum;
    long long whole = -1, have = 0;
    int bad = 0;
    for (;;) {
        const long long was = have;
        bool again = false;
        r.err = once(
            url, have, whole, most,
            [&](const char *p, size_t n) {
                if (!take(p, n)) return false;
                sum.add(p, n);
                if (tell) tell(have + (long long)n, whole);
                return true;
            },
            [&] {
                sum.clear();
                fresh();
            },
            stop, again);
        if (r.err.empty() && whole >= 0 && have != whole) r.err = "The file is not complete.", again = true;
        if (r.err.empty() || !again) break;
        bad = have > was ? 0 : bad + 1; // it moves on: any number of tries
        if (bad >= 4) break;
        for (int i = 0; i < 10 * (bad + 1) && !(stop && *stop); i++) {
            timespec t{0, 100000000};
            nanosleep(&t, nullptr);
        }
        if (stop && *stop) {
            r.err = "Stopped.";
            break;
        }
    }
    r.size = have;
    r.sha = sum.hex();
    return r;
}
inline Result text(const std::string &url, long long most, std::string &out) {
    out.clear();
    Result r = get(url, most, [&](const char *p, size_t n) { return out.append(p, n), true; }, [&] { out.clear(); });
    if (!r.ok()) out.clear();
    return r;
}
// Into a file. sha = the fingerprint it must have. What is wrong or not complete is deleted.
inline Result file(const std::string &url, const std::string &path, long long most, const std::string &sha,
                   const Tell &tell = {}, const std::atomic<bool> *stop = nullptr) {
    FILE *f = fopen(path.c_str(), "wb");
    Result r;
    if (!f) return r.err = "The file could not be saved. Is there enough free space?", r;
    r = get(
        url, most, [&](const char *p, size_t n) { return fwrite(p, 1, n, f) == n; },
        [&] { f = freopen(path.c_str(), "wb", f); }, tell, stop);
    if (f && fclose(f) && r.ok()) r.err = "The file could not be saved. Is there enough free space?";
    if (r.ok() && r.sha != sha) r.err = "This is not the file that was approved, so it was not installed.";
    if (!r.ok()) remove(path.c_str());
    return r;
}
} // namespace fetch
