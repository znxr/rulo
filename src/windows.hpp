#pragma once
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <afunix.h>
#include <windows.h>
#include <dwmapi.h>
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#include <unistd.h>
#undef PATH_MAX
#define PATH_MAX 4096
#define O_CLOEXEC (O_BINARY | O_NOINHERIT)
#define PROT_READ 0
#define PROT_WRITE 0
#define MAP_PRIVATE 0
#define MAP_ANONYMOUS 0
#define MAP_NORESERVE MEM_RESERVE
#define MAP_FAILED nullptr
#define MSG_NOSIGNAL 0
#define rename replaceFile
#define boolean boolean_
#undef small
#undef near
#undef far

inline string slashes(string s) { std::replace(s.begin(), s.end(), '\\', '/'); return s; }
inline void *mmap(void *, size_t n, int, int how, int, int) { return VirtualAlloc(nullptr, n, how ? how : MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); }
inline void commit(char *p, size_t n) { if (!VirtualAlloc(p, n, MEM_COMMIT, PAGE_READWRITE)) { fputs("rulo: out of memory\n", stderr); _Exit(1); } }
template <class F> ssize_t transfer(F f, int fd, void *p, size_t n, u64 at) {
    OVERLAPPED o{};
    o.Offset = DWORD(at), o.OffsetHigh = DWORD(at >> 32);
    DWORD done = 0;
    return f(HANDLE(_get_osfhandle(fd)), p, DWORD(std::min<size_t>(n, 1 << 30)), &done, &o) ? ssize_t(done) : -1;
}
inline ssize_t pread(int fd, void *p, size_t n, u64 at) { return transfer(ReadFile, fd, p, n, at); }
inline ssize_t pwrite(int fd, const void *p, size_t n, u64 at) { return transfer(WriteFile, fd, const_cast<void *>(p), n, at); }
inline int fsync(int fd) { return _commit(fd); }
inline int fchmod(int, int) { return 0; }
inline int mkdir(const char *p, int) { return _mkdir(p); }
inline int replaceFile(const char *a, const char *b) { return MoveFileExA(a, b, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) ? 0 : -1; }
inline char *realpath(const char *p, char *out) {
    HANDLE h = CreateFileA(p, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (h == INVALID_HANDLE_VALUE) return nullptr;
    char b[PATH_MAX];
    DWORD n = GetFinalPathNameByHandleA(h, b, sizeof b, 0);
    CloseHandle(h);
    if (!n || n >= sizeof b) return nullptr;
    string s = slashes(b);
    s = s.starts_with("//?/UNC/") ? "/" + s.substr(7) : s.starts_with("//?/") ? s.substr(4) : s;
    return strcpy(out, s.c_str());
}
inline void morePath() { if (const char *path = getenv("PATH"), *user = getenv("HOME"); path && user) _putenv_s("PATH", (string(path) + ";" + user + "/.local/bin").c_str()); }
inline int awaited(int child, int *st, bool) { *st = child - 1; return child; }
template <class F> int aside(F f) { return f() ? 1 : 2; }
inline const char *chord(const char *s) { return s; }
inline string_view mapped(const char *path) {
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return {};
    HANDLE m = CreateFileMappingA(f, nullptr, PAGE_READONLY, 0, 0, nullptr);
    void *p = m ? MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0) : nullptr;
    LARGE_INTEGER n;
    GetFileSizeEx(f, &n);
    CloseHandle(m);
    CloseHandle(f);
    return p ? string_view((char *)p, n.QuadPart) : string_view();
}
inline i64 stamp(const string &path) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &d)) return 0;
    return ((i64(d.ftLastWriteTime.dwHighDateTime) << 32 | d.ftLastWriteTime.dwLowDateTime) - 116444736000000000) * 100;
}
inline ssize_t getline(char **line, size_t *room, FILE *f) {
    static string s;
    s.clear();
    for (int c; (c = getc(f)) != EOF;) { s += char(c); if (c == '\n') break; }
    *line = s.data(), *room = s.size();
    return s.empty() ? -1 : ssize_t(s.size());
}
inline string folder(const char *name) { const char *d = getenv(name); return d && *d ? slashes(d) + "/rulo" : ""; }
inline string liveDir() { return folder("LOCALAPPDATA"); }
inline string configDir() { return folder("APPDATA"); }

inline void closeSocket(int fd) { closesocket(fd); }
inline void blocking(int fd, bool on) { u_long v = !on; ioctlsocket(fd, FIONBIO, &v); }
inline int unixSocket() { return int(socket(AF_UNIX, SOCK_STREAM, 0)); }
inline int nextClient(int fd) { int c = int(accept(fd, nullptr, nullptr)); if (c >= 0) { WSAEventSelect(c, nullptr, 0); blocking(c, true); } return c; }
inline void patience(int fd, DWORD ms) { for (int o : {SO_RCVTIMEO, SO_SNDTIMEO}) setsockopt(fd, SOL_SOCKET, o, (const char *)&ms, sizeof ms); }
inline bool refused() { return WSAGetLastError() == WSAECONNREFUSED; }

inline string selfPath() { char b[PATH_MAX]; GetModuleFileNameA(nullptr, b, sizeof b); return slashes(b); }
inline void setup() {
    WSADATA w;
    WSAStartup(MAKEWORD(2, 2), &w);
    SetConsoleOutputCP(CP_UTF8);
    for (auto [f, id, std] : {std::tuple{stdout, 1, STD_OUTPUT_HANDLE}, {stderr, 2, STD_ERROR_HANDLE}})
        if (_get_osfhandle(id) < 0 && AttachConsole(ATTACH_PARENT_PROCESS) | (GetConsoleWindow() != nullptr)) { freopen("CONOUT$", "w", f); _dup2(_fileno(f), id); }
    DeleteFileA((selfPath() + ".old").c_str());
    for (int fd : {0, 1, 2}) _setmode(fd, O_BINARY);
    if (const char *h = getenv("USERPROFILE"); h && !getenv("HOME")) _putenv_s("HOME", slashes(h).c_str());
}

struct Job {
    HANDLE pid = nullptr, group = nullptr;
    int fd = -1;
    string out;
    static string quoted(const string &a) {
        string o = "\"";
        size_t back = 0;
        for (char c : a) {
            if (c == '"') o.append(back + 1, '\\');
            back = c == '\\' ? back + 1 : 0;
            o += c;
        }
        return o + string(back, '\\') + "\"";
    }
    bool start(const vector<string> &args, string_view input = {}, const string &dir = "") {
        stop();
        out.clear();
        char exe[PATH_MAX];
        if (!SearchPathA(nullptr, args[0].c_str(), ".exe", sizeof exe, exe, nullptr) && !SearchPathA(nullptr, args[0].c_str(), ".cmd", sizeof exe, exe, nullptr)) return false;
        string line = quoted(exe);
        for (size_t i = 1; i < args.size(); i++) line += " " + quoted(args[i]);
        SECURITY_ATTRIBUTES share{sizeof share, nullptr, true};
        HANDLE in[2], to[2];
        if (!CreatePipe(&in[0], &in[1], &share, 0)) return false;
        if (!CreatePipe(&to[0], &to[1], &share, 1 << 20)) { CloseHandle(in[0]); CloseHandle(in[1]); return false; }
        SetHandleInformation(in[1], HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(to[0], HANDLE_FLAG_INHERIT, 0);
        STARTUPINFOA s{};
        s.cb = sizeof s, s.dwFlags = STARTF_USESTDHANDLES, s.hStdInput = in[0], s.hStdOutput = s.hStdError = to[1];
        PROCESS_INFORMATION p{};
        bool ok = CreateProcessA(nullptr, line.data(), nullptr, nullptr, true, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, dir.empty() ? nullptr : dir.c_str(), &s, &p);
        CloseHandle(in[0]);
        CloseHandle(to[1]);
        if (!ok) { CloseHandle(in[1]); CloseHandle(to[0]); return false; }
        group = CreateJobObjectA(nullptr, nullptr);
        AssignProcessToJobObject(group, p.hProcess);
        ResumeThread(p.hThread);
        CloseHandle(p.hThread);
        pid = p.hProcess;
        fd = _open_osfhandle(intptr_t(to[0]), O_RDONLY | O_BINARY);
        std::thread([h = in[1], text = string(input)] { DWORD n; for (size_t i = 0; i < text.size() && WriteFile(h, text.data() + i, DWORD(text.size() - i), &n, nullptr); i += n) {} CloseHandle(h); }).detach();
        return true;
    }
    bool pump(bool wait = false) {
        char b[65536];
        for (DWORD n = 0;;) {
            if (!wait) { if (!PeekNamedPipe(HANDLE(_get_osfhandle(fd)), nullptr, 0, nullptr, &n, nullptr)) return true; if (!n) return false; }
            int got = _read(fd, b, sizeof b);
            if (got <= 0) return true;
            out.append(b, got);
        }
    }
    int finish() {
        DWORD code = DWORD(-1);
        if (fd >= 0) _close(fd);
        fd = -1;
        if (pid) { WaitForSingleObject(pid, INFINITE); GetExitCodeProcess(pid, &code); CloseHandle(pid); CloseHandle(group); }
        pid = group = nullptr;
        return int(code);
    }
    void stop() { if (pid) { TerminateJobObject(group, 1); finish(); } }
    static bool run(const vector<string> &args, string &out) { Job j; if (!j.start(args)) return false; j.pump(true); int st = j.finish(); out = std::move(j.out); return !st; }
};
#define RULO_ASSET "rulo-windows-x86_64.exe"
inline vector<string> checksum(const string &f) { return {"certutil", "-hashfile", f, "SHA256"}; }
inline bool swapIn(const string &next, const string &me) {
    string old = me + ".old";
    if (rename(me.c_str(), old.c_str())) return false;
    if (!rename(next.c_str(), me.c_str())) return true;
    rename(old.c_str(), me.c_str());
    return false;
}
