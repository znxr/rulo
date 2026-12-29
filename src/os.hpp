#pragma once
#ifdef _WIN32
#include "windows.hpp"
#elif defined __EMSCRIPTEN__
#include "web.hpp"
#else
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <unistd.h>

inline string slashes(string s) { return s; }
inline void commit(char *, size_t) {}
inline void closeSocket(int fd) { close(fd); }
inline void patience(int fd, int ms) { timeval limit{ms / 1000, 0}; for (int o : {SO_RCVTIMEO, SO_SNDTIMEO}) setsockopt(fd, SOL_SOCKET, o, &limit, sizeof limit); }
inline bool refused() { return errno == ECONNREFUSED; }
inline string configDir() { const char *c = getenv("XDG_CONFIG_HOME"), *h = getenv("HOME"); return (c && *c ? string(c) : string(h ? h : "") + "/.config") + "/rulo"; }
inline void setup() {
    rlimit stack{120 << 20, RLIM_INFINITY};
    getrlimit(RLIMIT_STACK, &stack);
    stack.rlim_cur = std::min<rlim_t>(stack.rlim_max, 120 << 20);
    setrlimit(RLIMIT_STACK, &stack);
#ifdef __APPLE__
    char d[PATH_MAX];
    if (const char *h = getenv("HOME"); h && getcwd(d, sizeof d) && string_view(d) == "/") chdir(h);
#endif
}
#ifdef __APPLE__
#include <mach-o/dyld.h>
#undef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#define st_mtim st_mtimespec
inline int privately(int fd) { fcntl(fd, F_SETFD, FD_CLOEXEC); return fd; }
inline string liveDir() { const char *d = getenv("TMPDIR"); return d && *d ? string(d) + (string_view(d).ends_with('/') ? "" : "/") + "rulo" : ""; }
inline void blocking(int fd, bool on) { fcntl(fd, F_SETFL, on ? 0 : O_NONBLOCK); }
inline int unixSocket() { int fd = privately(socket(AF_UNIX, SOCK_STREAM, 0)), on = 1; setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on); return fd; }
inline int nextClient(int fd) { int c = accept(fd, nullptr, nullptr), on = 1; if (c >= 0) { privately(c); blocking(c, true); setsockopt(c, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on); } return c; }
inline int hiddenFile() { const char *d = getenv("TMPDIR"); string p = string(d ? d : "/tmp") + "/rulo.XXXXXX"; int fd = mkstemp(p.data()); if (fd >= 0) unlink(p.c_str()), privately(fd); return fd; }
inline bool openPipe(int *p) { if (pipe(p)) return false; privately(p[0]), privately(p[1]); return true; }
inline string selfPath() { char b[PATH_MAX], real[PATH_MAX]; u32 n = sizeof b; return !_NSGetExecutablePath(b, &n) && realpath(b, real) ? real : ""; }
#define RULO_ASSET "rulo-macos-arm64"
#define RULO_PATHS ":/opt/homebrew/bin:/usr/local/bin"
inline vector<string> checksum(const string &f) { return {"shasum", "-a", "256", "--", f}; }
#else
inline string liveDir() { const char *d = getenv("XDG_RUNTIME_DIR"); return d && *d ? string(d) + "/rulo" : ""; }
inline void blocking(int fd, bool on) { fcntl(fd, F_SETFL, on ? 0 : O_NONBLOCK); }
inline int unixSocket() { return socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0); }
inline int nextClient(int fd) { return accept4(fd, nullptr, nullptr, SOCK_CLOEXEC); }
#define RULO_PATHS ""
inline int hiddenFile() { return memfd_create("rulo", MFD_CLOEXEC); }
inline bool openPipe(int *p) { return !pipe2(p, O_CLOEXEC); }
inline string selfPath(bool inside = false) {
    char b[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", b, sizeof b);
    string s(b, std::max<ssize_t>(n, 0));
    if (s.ends_with(" (deleted)")) s.resize(s.size() - 10);
    const char *image = getenv("APPIMAGE"), *dir = getenv("APPDIR");
    return !inside && image && dir && s.starts_with(string(dir) + "/") ? image : s;
}
#ifdef __aarch64__
#define RULO_ASSET "rulo-linux-aarch64"
#else
#define RULO_ASSET (selfPath() == selfPath(true) ? "rulo-linux-x86_64" : "Rulo-linux-x86_64.AppImage")
#endif
inline vector<string> checksum(const string &f) { return {"sha256sum", "--", f}; }
#endif
inline void morePath() { if (const char *path = getenv("PATH"), *user = getenv("HOME"); path && user) setenv("PATH", (string(path) + ":" + user + "/.local/bin" RULO_PATHS).c_str(), 1); }
inline pid_t awaited(pid_t child, int *st, bool wait) { return waitpid(child, st, wait ? 0 : WNOHANG); }
template <class F> pid_t aside(F f) { pid_t p = fork(); if (!p) _exit(f() ? 0 : 1); return std::max(p, 0); }
#ifdef __APPLE__
inline string chord(string s) {
    for (auto [from, to] : {std::pair{"Ctrl+Shift+", "\u21e7\u2318"}, {"Ctrl+", "\u2318"}, {"Ctrl", "\u2318"}, {"Shift+", "\u21e7"}})
        for (size_t i; (i = s.find(from)) != string::npos;) s.replace(i, strlen(from), to);
    return s;
}
#else
inline const char *chord(const char *s) { return s; }
#endif
inline string_view mapped(const char *path) {
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    struct stat st;
    if (fd < 0) return {};
    void *m = fstat(fd, &st) ? MAP_FAILED : mmap(nullptr, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    return m == MAP_FAILED ? string_view() : string_view((char *)m, st.st_size);
}
inline i64 stamp(const string &path) { struct stat st; return stat(path.c_str(), &st) ? 0 : st.st_mtim.tv_sec * i64(1000000000) + st.st_mtim.tv_nsec; }

extern char **environ;

struct Job {
    pid_t pid = 0;
    int fd = -1;
    string out;
    bool start(const vector<string> &args, string_view input = {}, const string &dir = "/") {
        stop();
        out.clear();
        int to[2], in = hiddenFile();
        if (in < 0 || !openPipe(to)) { if (in >= 0) close(in); return false; }
        for (size_t i = 0; i < input.size();) { ssize_t n = write(in, input.data() + i, input.size() - i); if (n <= 0) break; i += n; }
        lseek(in, 0, SEEK_SET);
        vector<char *> argv;
        for (auto &a : args) argv.push_back(const_cast<char *>(a.c_str()));
        argv.push_back(nullptr);
        posix_spawn_file_actions_t act;
        posix_spawnattr_t attr;
        posix_spawn_file_actions_init(&act);
        posix_spawn_file_actions_adddup2(&act, in, 0);
        posix_spawn_file_actions_adddup2(&act, to[1], 1);
        posix_spawn_file_actions_adddup2(&act, to[1], 2);
        posix_spawn_file_actions_addchdir_np(&act, dir.c_str());
        posix_spawnattr_init(&attr);
        posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP);
        bool ok = !posix_spawnp(&pid, argv[0], &act, &attr, argv.data(), environ);
        posix_spawn_file_actions_destroy(&act);
        posix_spawnattr_destroy(&attr);
        close(in);
        close(to[1]);
        fd = to[0];
        if (!ok) { pid = 0; close(fd); fd = -1; }
        return ok;
    }
    bool pump(bool wait = false) {
        char b[65536];
        if (!wait) fcntl(fd, F_SETFL, O_NONBLOCK);
        for (ssize_t n; (n = read(fd, b, sizeof b));) { if (n > 0) out.append(b, n); else if (errno != EINTR) return errno != EAGAIN; }
        return true;
    }
    int finish() { int st = -1; if (fd >= 0) close(fd); fd = -1; if (pid) waitpid(pid, &st, 0); pid = 0; return WIFEXITED(st) ? WEXITSTATUS(st) : -1; }
    void stop() {
        if (!pid) return;
        kill(-pid, SIGTERM);
        for (int i = 0; i < 20 && waitpid(pid, nullptr, WNOHANG) != pid; i++) if (usleep(10000), i == 19) { kill(-pid, SIGKILL); waitpid(pid, nullptr, 0); }
        pid = 0;
        finish();
    }
    static bool run(const vector<string> &args, string &out) { Job j; if (!j.start(args)) return false; j.pump(true); int st = j.finish(); out = std::move(j.out); return !st; }
};
inline bool swapIn(const string &next, const string &me) {
    if (rename(next.c_str(), me.c_str())) return false;
#ifdef __APPLE__
    string out;
    if (size_t i = me.find(".app/Contents/"); i != string::npos) Job::run({"codesign", "--force", "--sign", "-", me.substr(0, i + 4)}, out);
#endif
    return true;
}
#endif
