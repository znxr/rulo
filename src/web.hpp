#pragma once
#include <emscripten.h>
#include <emscripten/threading.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <condition_variable>
#include <deque>
#include <fcntl.h>
#include <map>
#include <mutex>
#include <sstream>
#include <unistd.h>

struct Web {
    struct Raw { u8 b[32]; };
    struct File { string name; char *data; size_t size; int id, flags; string as; };
    struct Known { string id, name, hint; };
    struct Call { int id; string name, args; };
    std::mutex lock;
    std::condition_variable knock;
    std::deque<Raw> events;
    std::deque<File> files;
    vector<Known> recent;
    std::deque<Call> calls;
    std::map<int, string> replies;
    string pasted;
    int sent = 0;
    std::atomic<int> drawn = 0, held = 0;
    void push(u8 type, u8 detail = 0, int x = 0, int y = 0, u16 state = 0, u32 key = 0, u8 count = 3) {
        Raw e{{type, detail, count}};
        u32 now = u32(u64(emscripten_get_now()));
        int16_t at[] = {int16_t(x), int16_t(y)};
        u16 size[] = {u16(x), u16(y)};
        memcpy(e.b + 4, &now, 4), memcpy(e.b + 8, &key, 4), memcpy(e.b + 20, size, 4), memcpy(e.b + 24, at, 4), memcpy(e.b + 28, &state, 2);
        { std::lock_guard g(lock); events.push_back(e); sent++; }
        knock.notify_one();
    }
};
inline Web web;

inline string slashes(string s) { return s; }
inline void commit(char *, size_t) {}
inline void closeSocket(int fd) { close(fd); }
inline void patience(int, int) {}
inline bool refused() { return true; }
inline string configDir() { return "/config"; }
inline string liveDir() { return ""; }
inline void blocking(int, bool) {}
inline int unixSocket() { return -1; }
inline int nextClient(int) { return -1; }
inline string selfPath() { return ""; }
#define RULO_ASSET ""
inline vector<string> checksum(const string &) { return {"none"}; }
inline void morePath() {}
inline pid_t awaited(pid_t child, int *st, bool) { *st = child - 1; return child; }
template <class F> pid_t aside(F f) { return f() ? 1 : 2; }
inline string_view mapped(const char *path) {
    int fd = open(path, O_RDONLY);
    struct stat st;
    if (fd < 0) return {};
    char *p = fstat(fd, &st) ? nullptr : (char *)malloc(st.st_size + 1);
    size_t n = 0;
    for (ssize_t k; p && n < size_t(st.st_size) && (k = read(fd, p + n, st.st_size - n)) > 0;) n += k;
    close(fd);
    return p ? string_view(p, n) : string_view();
}
inline i64 stamp(const string &path) { struct stat st; return stat(path.c_str(), &st) ? 0 : st.st_mtim.tv_sec * i64(1000000000) + st.st_mtim.tv_nsec; }
inline bool replaceFile(const char *from, const char *to) {
    string_view d = mapped(from);
    int done = 0;
    MAIN_THREAD_EM_ASM({ Rulo.store(UTF8ToString($0), HEAPU8.slice($1, $1 + $2), $3) }, to, d.data(), d.size(), &done);
    free((void *)d.data());
    for (int v; !(v = __atomic_load_n(&done, __ATOMIC_ACQUIRE));) emscripten_futex_wait(&done, 0, 1000);
    return done != 1 || (string_view(to).starts_with("/drafts/") ? unlink(from) : rename(from, to));
}
#define rename replaceFile
inline string chord(string s) {
    static const bool mac = MAIN_THREAD_EM_ASM_INT({ return Rulo.mac });
    for (auto [from, to] : {std::pair{"Ctrl+T", "Alt+T"}, {"Ctrl+N", "Alt+N"}, {"Ctrl+PgUp", "Alt+PgUp"}}) if (size_t i = s.find(from); i != string::npos) s.replace(i, strlen(from), to);
    if (mac) for (auto [from, to] : {std::pair{"Ctrl+Shift+", "\u21e7\u2318"}, {"Ctrl+", "\u2318"}, {"Ctrl", "\u2318"}, {"Shift+", "\u21e7"}, {"Alt+", "\u2325"}})
        for (size_t i; (i = s.find(from)) != string::npos;) s.replace(i, strlen(from), to);
    return s;
}
inline void setup() {
    mkdir("/config", 0755), mkdir("/files", 0755), mkdir("/drafts", 0755);
    char *all = (char *)MAIN_THREAD_EM_ASM_PTR({ return stringToNewUTF8(Rulo.settings()) });
    string s = all;
    free(all);
    for (size_t i = 0, a, b; (a = s.find('\1', i)) != string::npos && (b = s.find('\2', a)) != string::npos; i = b + 1) {
        int fd = open(s.substr(i, a - i).c_str(), O_CREAT | O_WRONLY | O_TRUNC, 0600);
        if (fd >= 0) { if (write(fd, s.data() + a + 1, b - a - 1) < 0) {} close(fd); }
    }
    chdir("/files");
}

struct Job {
    int pid = 0, fd = -1;
    string out;
    bool start(const vector<string> &args, string_view input = {}, const string & = "") {
        stop();
        out.clear();
        if (args[0] != "curl" || args.back() != "-") return false;
        static int last = 0;
        string in(input);
        pid = ++last;
        MAIN_THREAD_EM_ASM({ Rulo.request($0, UTF8ToString($1)) }, pid, in.c_str());
        return true;
    }
    bool pump(bool = false) {
        std::lock_guard g(web.lock);
        auto i = web.replies.find(pid);
        if (i == web.replies.end()) return false;
        out = std::move(i->second);
        web.replies.erase(i);
        return true;
    }
    int finish() { pid = 0; return 0; }
    void stop() { if (pid) MAIN_THREAD_EM_ASM({ Rulo.abort($0) }, pid); pid = 0; }
    static bool run(const vector<string> &, string &) { return false; }
};
inline bool swapIn(const string &, const string &) { return false; }
