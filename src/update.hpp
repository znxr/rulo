#pragma once
#include "tools.hpp"
#include <signal.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/wait.h>

#define RULO_VERSION "0.1.0"
#ifndef RULO_REPO
#define RULO_REPO "znxr/rulo"
#endif
#ifndef RULO_API
#define RULO_API "https://api.github.com"
#define RULO_SITE "https://github.com"
#endif
extern char **environ;

struct Job {
    pid_t pid = 0;
    int fd = -1;
    string out;
    bool start(const vector<string> &args, string_view input = {}, const string &dir = "/") {
        stop();
        out.clear();
        int to[2], in = memfd_create("rulo", MFD_CLOEXEC);
        if (in < 0 || pipe2(to, O_CLOEXEC)) { if (in >= 0) close(in); return false; }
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

inline string selfPath() {
    char b[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", b, sizeof b);
    string s(b, std::max<ssize_t>(n, 0));
    if (s.ends_with(" (deleted)")) s.resize(s.size() - 10);
    return s;
}
inline bool newer(const string &a, const string &b) {
    int x[3]{}, y[3]{};
    if (sscanf(a.c_str() + (a[0] == 'v'), "%d.%d.%d", x, x + 1, x + 2) < 2) return false;
    sscanf(b.c_str(), "%d.%d.%d", y, y + 1, y + 2);
    return std::lexicographical_compare(y, y + 3, x, x + 3);
}
inline vector<string> fetch(const string &url) { return {"curl", "-fsSL", "--proto", url.starts_with("https") ? "=https" : "=http", "--proto-redir", "=https", "--connect-timeout", "10", "--max-time", "300", "--", url}; }
inline string latestUrl() { return RULO_API "/repos/" RULO_REPO "/releases/latest"; }
inline string update() {
    string out, me = selfPath(), next = me + ".new", want = "rulo-linux-" + string(sizeof(void *) == 8 ?
#ifdef __aarch64__
        "aarch64"
#else
        "x86_64"
#endif
        : "x86"), url, sum;
    if (!Job::run(fetch(latestUrl()), out)) return "Could not check for updates: " + out.substr(0, 200);
    Json j = parseJson(out);
    string tag = j["tag_name"].s;
    if (!newer(tag, RULO_VERSION)) return "";
    for (auto &[_, a] : j["assets"].k) if (a["name"].s == want) url = a["browser_download_url"].s, sum = a["digest"].s;
    if (!url.starts_with(RULO_SITE "/" RULO_REPO "/releases/download/") || !sum.starts_with("sha256:") || sum.size() != 71) return "Version " + tag + " has no verified download for this computer";
    if (access(me.substr(0, me.rfind('/') + 1).c_str(), W_OK)) return "Rulo can't replace " + me + ". Update it with your package manager";
    auto get = fetch(url);
    get.insert(get.begin() + 1, {"-o", next});
    string error;
    if (!Job::run(get, out)) error = "Download failed: " + out.substr(0, 200);
    else if (!Job::run({"sha256sum", "--", next}, out) || out.find(sum.substr(7)) == string::npos) error = "The download does not match its checksum";
    else if (chmod(next.c_str(), 0755) || !Job::run({next, "-v"}, out) || newer(tag, out.substr(std::min<size_t>(5, out.size())))) error = "The new version does not run here";
    else if (rename(next.c_str(), me.c_str())) error = "Could not replace " + me;
    if (!error.empty()) { unlink(next.c_str()); return error; }
    return "";
}
