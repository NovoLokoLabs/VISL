// visl-icon.elf: puts VISL on the home screen, once. Started by VISL on its own, as a program of its own: if the PS5's
// installer hangs, only this one hangs. Its libraries (system kernel library, system + user service).
#include <initializer_list>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include <ps5/kernel.h>
#define TID "VISL00001"
#define DIR_ "/data/visl/"
extern "C" {
extern const uint8_t icon_png[], icon_end[];
int sceUserServiceInitialize(void *);
int sceSystemServiceGetAppIdOfRunningBigApp();
}
__asm__(".section .rodata\n.global icon_png\n.global icon_end\n.align 16\nicon_png:\n.incbin "
        "\"payload/icon0.png\"\nicon_end:\n.previous\n");
static void put(const char *p, const char *t, int how) {
    int f = open(p, O_WRONLY | O_CREAT | how, 0666);
    if (f >= 0) {
        write(f, t, strlen(t));
        close(f);
    }
}
static void say(const char *f, ...) {
    char b[300];
    va_list a;
    va_start(a, f);
    int n = vsnprintf(b, sizeof b - 1, f, a);
    va_end(a);
    if (n > (int)sizeof b - 2) n = sizeof b - 2;
    b[n] = '\n';
    b[n + 1] = 0;
    put(DIR_ "icon.log", b, O_APPEND);
} // every step at once: the last line shows where it stopped
static bool put_new(const char *p, const void *d, size_t n) {
    char t[200];
    snprintf(t, sizeof t, "%s.tmp", p);
    int f = open(t, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (f < 0) return false;
    bool ok = write(f, d, n) == (ssize_t)n;
    ok = !close(f) && ok;
    return ok && !rename(t, p);
}
static uint32_t h;
static int (*g_init)(), (*g_term)(), (*g_all)(void *), (*g_has)(const char *, int *);
static intptr_t fn(const char *nid, const char *name) {
    intptr_t a = nid ? kernel_dynlib_resolve(-1, h, nid) : 0;
    return a ? a : kernel_dynlib_dlsym(-1, h, name);
}
static bool there() {
    int e = 0;
    return g_has && !g_has(TID, &e) && e;
}
static bool load() {
    if (!kernel_dynlib_handle(-1, "libSceAppInstUtil.sprx", &h) && h) return true;
    uint32_t k = 0;
    for (const char *n : {"libkernel_web.sprx", "libkernel.sprx", "libkernel_sys.sprx"})
        if (!kernel_dynlib_handle(-1, n, &k) && k) break;
    say("kernel library %x", k);
    auto ld = k ? (int (*)(const char *, size_t, const void *, uint32_t, void *, int *))kernel_dynlib_resolve(
                      -1, k, "wzvqT4UqKX8")
                : nullptr;
    if (!ld) return false;
    for (const char *d : {"/system/common/lib/", "/system/priv/lib/", "/system_ex/common_ex/lib/"}) {
        char p[120];
        int r = 0;
        snprintf(p, sizeof p, "%slibSceAppInstUtil.sprx", d);
        say("loading %s", p);
        const int id = ld(p, 0, 0, 0, 0, &r);
        say("-> %#x (%d)", (unsigned)id, r);
        if (id >= 0 && !kernel_dynlib_handle(-1, "libSceAppInstUtil.sprx", &h) && h) return true;
    }
    return false;
}
static int once() {
    int rc = g_init();
    say("installer start %#x", (unsigned)rc);
    if (rc) return rc;
    if (there()) {
        say("already on the home screen");
        g_term();
        return 0;
    }
    put(DIR_ "icon_added", "", 0);
    if (access(DIR_ "icon_added", F_OK)) {
        g_term();
        say("no marker, so nothing registered");
        return -1;
    } // before the call: it registers every app again, so never a second time
    rc = g_all(0);
    const bool t = there();
    say("AppInstallAll %#x, there now: %d", (unsigned)rc, t);
    g_term();
    return t ? 0 : rc;
}
static bool run() {
    mkdir("/user/app/" TID, 0777);
    mkdir("/user/app/" TID "/sce_sys", 0777);
    char j[1600];
    int n = snprintf(j, sizeof j,
                     "{\n  \"titleId\": \"" TID
                     "\",\n  \"applicationCategoryType\": 65536,\n  \"deeplinkUri\": \"http://127.0.0.1:9470/\",\n  "
                     "\"localizedParameters\": {\n    \"defaultLanguage\": \"en-US\"");
    for (const char *l :
         {"en-US", "en-GB", "fr-FR", "de-DE", "es-ES", "it-IT", "pt-BR", "ru-RU", "ja-JP", "ko-KR", "zh-Hans", "ar-AE"})
        n += snprintf(j + n, sizeof j - n, ",\n    \"%s\": { \"titleName\": \"VISL\" }", l);
    n += snprintf(j + n, sizeof j - n, "\n  }\n}\n");
    if (!put_new("/user/app/" TID "/sce_sys/param.json", j, n) ||
        !put_new("/user/app/" TID "/sce_sys/icon0.png", icon_png, icon_end - icon_png)) {
        say("files not written");
        return false;
    }
    say("files written");
    if (!load()) {
        say("installer library not available");
        return false;
    }
    g_init = (int (*)())fn(0, "sceAppInstUtilInitialize");
    g_term = (int (*)())fn(0, "sceAppInstUtilTerminate");
    g_all = (int (*)(void *))fn("+scQA5stvjs", "sceAppInstUtilAppInstallAll");
    g_has = (int (*)(const char *, int *))fn("kUT4RpxclMQ", "sceAppInstUtilAppExists");
    say("library %x: start %d end %d all %d exists %d", h, !!g_init, !!g_term, !!g_all, !!g_has);
    if (!g_init || !g_term || !g_all) return false;
    int rc = once();
    if (rc && access(DIR_ "icon_added", F_OK)) { // refused before anything was registered: once more with system rights
        const uint64_t a = kernel_get_ucred_authid(-1);
        uint8_t c[16], f[16];
        const bool hc = !kernel_get_ucred_caps(-1, c);
        memset(f, 0xff, 16);
        kernel_set_ucred_authid(-1, 0x4801000000000013ull);
        kernel_set_ucred_caps(-1, f);
        rc = once();
        kernel_set_ucred_authid(-1, a);
        if (hc) kernel_set_ucred_caps(-1, c);
    }
    if (!rc) put(DIR_ "icon_added", "", 0);
    return !rc;
}
int main() {
    syscall(SYS_thr_set_name, -1, "visl-icon.elf");
    unlink(DIR_ "icon.log");
    unlink(DIR_ "icon_result");
    say("start, firmware %08x", kernel_get_fw_version());
    timespec up{};
    clock_gettime(CLOCK_MONOTONIC, &up);
    if (up.tv_sec < 120) {
        say("PS5 just turned on: waiting %d s", (int)(120 - up.tv_sec));
        sleep(120 - up.tv_sec);
    } // the home screen is still starting
    sceUserServiceInitialize(0);
    (void)sceSystemServiceGetAppIdOfRunningBigApp();
    const bool ok = run();
    say(ok ? "done" : "NOT added");
    put(DIR_ "icon_result", ok ? "yes" : "no", O_TRUNC);
    _exit(0); // not return: a normal exit hung in the libraries' shutdown
}
