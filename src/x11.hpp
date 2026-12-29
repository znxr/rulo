#pragma once
#include "font.hpp"
#include "icon.hpp"
#include <cerrno>
#include <cstddef>
#include <poll.h>

struct Pad { string s; template <class T> Pad &operator<<(T v) { s.append((char *)&v, sizeof v); return *this; } };

struct Display {
    int fd = -1;
    u32 root = 0, visual = 0, win = 0, gc = 0, base = 0, maxLen = 65535;
    u8 depth = 24, minKey = 8, perKey = 0;
    int w = 1200, h = 760, screenW = 0, screenH = 0;
    vector<u32> keys;
    std::deque<Event> queue;
    u32 cursors[3]{};
    int cursor = -1, lines = 3;
    bool dead = false, incr = false;
    u32 aClip = 0, aTargets = 0, aUtf = 0, aIncr = 0, aProp = 0, aDelete = 0, aProtocols = 0;
    string incoming;
    std::array<int, 4> also{-1, -1, -1, -1};

    void raw(const void *p, size_t n) {
        for (size_t i = 0; i < n && !dead;) { ssize_t k = send(fd, (const char *)p + i, n - i, MSG_NOSIGNAL); if (k <= 0) { dead = errno != EINTR; continue; } i += k; }
    }
    bool pull(void *p, size_t n) {
        for (size_t i = 0; i < n;) { ssize_t k = ::read(fd, (char *)p + i, n - i); if (k <= 0) { if (k < 0 && errno == EINTR) continue; dead = true; return false; } i += k; }
        return true;
    }
    void request(u8 op, u8 detail, const Pad &body, string_view data = {}) {
        size_t len = 1 + (body.s.size() + data.size() + 3) / 4;
        string o{char(op), char(detail)};
        if (len <= 65535) le<u16>(o, {u16(len)});
        else { le<u16>(o, {0}); le<u32>(o, {u32(len + 1)}); }
        o += body.s;
        if (data.size() < 65536) o += data;
        else { raw(o.data(), o.size()); raw(data.data(), data.size()); o.clear(); }
        o.append((4 - (body.s.size() + data.size()) % 4) % 4, '\0');
        raw(o.data(), o.size());
    }
    bool reply(Event &e, string &extra) {
        while (pull(e.b, 32)) {
            extra.clear();
            if (e.b[0] == 1 || (e.b[0] & 127) == 35) {
                extra.resize(size_t(e.at<u32>(4)) * 4);
                if (!pull(extra.data(), extra.size())) return false;
            }
            if (e.b[0] == 1) return true;
            if (!e.b[0]) return false;
            queue.push_back(e);
        }
        return false;
    }
    bool next(Event &e, int timeout) {
        if (queue.empty()) {
            pollfd p[5]{{fd, POLLIN, 0}};
            for (int i = 0; i < 4; i++) p[i + 1] = {also[i], POLLIN, 0};
            if (poll(p, 5, timeout) <= 0 || !p[0].revents) return false;
            if (!pull(e.b, 32)) return false;
            if (e.b[0] == 1 || (e.b[0] & 127) == 35) { string skip(size_t(e.at<u32>(4)) * 4, 0); pull(skip.data(), skip.size()); }
            return true;
        }
        e = queue.front();
        queue.pop_front();
        return true;
    }
    u32 atom(string_view name) {
        Event e;
        string x;
        request(16, 0, Pad() << u16(name.size()) << u16(0), name);
        return reply(e, x) ? e.at<u32>(8) : 0;
    }
    string property(u32 w, u32 prop, bool del, u32 *type = nullptr) {
        Event e;
        string x;
        request(20, del, Pad() << w << prop << u32(0) << u32(0) << u32(1 << 26));
        if (!reply(e, x)) return "";
        if (type) *type = e.at<u32>(8);
        x.resize(std::min(x.size(), size_t(e.at<u32>(16)) * (e.b[1] / 8)));
        return x;
    }
    void change(u32 w, u32 prop, u32 type, u8 format, string_view data) {
        request(18, 0, Pad() << w << prop << type << format << u8(0) << u16(0) << u32(data.size() / (format / 8)), data);
    }
    string cookie(const string &num) {
        const char *env = getenv("XAUTHORITY"), *home = getenv("HOME");
        string d = slurp(env ? env : string(home ? home : "") + "/.Xauthority");
        for (size_t i = 0; i + 2 < d.size();) {
            i += 2;
            string f[4];
            for (string &s : f) {
                if (i + 2 > d.size()) return "";
                size_t n = u8(d[i]) << 8 | u8(d[i + 1]);
                s = d.substr(i + 2, n);
                i += 2 + n;
            }
            if ((f[1].empty() || f[1] == num) && f[2] == "MIT-MAGIC-COOKIE-1") return f[3];
        }
        return "";
    }
    void loadKeys() {
        Event e;
        string x;
        request(101, 0, Pad() << minKey << u8(255 - minKey + 1) << u16(0));
        if (!reply(e, x)) return;
        perKey = e.b[1];
        keys.resize(x.size() / 4);
        memcpy(keys.data(), x.data(), keys.size() * 4);
    }
    bool open() {
        const char *env = getenv("DISPLAY");
        string d = env ? env : "", num;
        size_t c = d.rfind(':');
        if (c == string::npos) return false;
        for (size_t i = c + 1; i < d.size() && digit(d[i]); i++) num += d[i];
        string path = "/tmp/.X11-unix/X" + num;
        for (int abstract = 1; abstract >= 0 && fd < 0; abstract--) {
            sockaddr_un a{};
            a.sun_family = AF_UNIX;
            memcpy(a.sun_path + abstract, path.c_str(), std::min(path.size(), sizeof a.sun_path - 2));
            fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
            if (connect(fd, (sockaddr *)&a, offsetof(sockaddr_un, sun_path) + abstract + path.size())) { close(fd); fd = -1; }
        }
        if (fd < 0) return false;
        string key = cookie(num), name = key.empty() ? "" : "MIT-MAGIC-COOKIE-1";
        Pad hello;
        hello << u8('l') << u8(0) << u16(11) << u16(0) << u16(name.size()) << u16(key.size()) << u16(0);
        hello.s += name + string((4 - name.size() % 4) % 4, 0) + key + string((4 - key.size() % 4) % 4, 0);
        raw(hello.s.data(), hello.s.size());
        u8 h[8];
        if (!pull(h, 8)) return false;
        string x(size_t(h[6] | h[7] << 8) * 4, 0);
        if (!pull(x.data(), x.size()) || h[0] != 1) return false;
        auto u = [&](size_t i, int n) { u32 v = 0; memcpy(&v, x.data() + i, n); return v; };
        base = u(4, 4);
        maxLen = u(18, 2);
        minKey = x[26];
        size_t s = 32 + (u(16, 2) + 3) / 4 * 4 + u8(x[21]) * 8;
        root = u(s, 4);
        screenW = u(s + 20, 2);
        screenH = u(s + 22, 2);
        visual = u(s + 32, 4);
        depth = x[s + 38];
        if (depth != 24 && depth != 32) return false;
        Event e;
        string r;
        request(98, 0, Pad() << u16(12) << u16(0), "BIG-REQUESTS");
        if (reply(e, r) && e.b[8]) { request(e.b[9], 0, Pad()); if (reply(e, r)) maxLen = e.at<u32>(8); }
        loadKeys();
        return true;
    }
    void create(const string &title, u32 bg) {
        win = base | 1;
        gc = base | 2;
        w = std::min(w, screenW);
        h = std::min(h, screenH);
        request(1, depth, Pad() << win << root << i16(0) << i16(0) << u16(w) << u16(h) << u16(0) << u16(1) << visual << u32(0x812) << bg << u32(1) << u32(0x62804D));
        request(55, 0, Pad() << gc << win << u32(0));
        u32 font = base | 3;
        request(45, 0, Pad() << font << u16(6) << u16(0), "cursor");
        int shape[] = {68, 108, 152};
        for (int i = 0; i < 3; i++) {
            cursors[i] = base | (4 + i);
            request(94, 0, Pad() << cursors[i] << font << font << u16(shape[i]) << u16(shape[i] + 1) << u32(0) << u16(0) << u16(0xffff) << u32(0xffffffff));
        }
        change(win, 67, 31, 8, string_view("rulo\0rulo\0", 10));
        change(win, atom("_NET_WM_ICON"), 6, 32, icon());
        aClip = atom("CLIPBOARD"), aTargets = atom("TARGETS"), aUtf = atom("UTF8_STRING"), aIncr = atom("INCR"), aProp = atom("RULO_CLIP");
        aDelete = atom("WM_DELETE_WINDOW"), aProtocols = atom("WM_PROTOCOLS");
        change(win, aProtocols, 4, 32, string_view((char *)&aDelete, 4));
        setTitle(title);
        point(0);
        request(8, 0, Pad() << win);
    }
    float dpi() {
        string res = property(root, 23, false);
        size_t i = res.find("Xft.dpi:");
        return i == string::npos ? 1 : atof(res.c_str() + i + 8) / 96;
    }
    void own(const string &, u32 now) { request(22, 0, Pad() << win << aClip << now); }
    void ask(u32 now) { request(24, 0, Pad() << win << aClip << aUtf << aProp << now); }
    void offer(const Event &e, const string &text) {
        u32 who = e.at<u32>(12), target = e.at<u32>(20), prop = e.at<u32>(24);
        if (!prop) prop = target;
        if (target == aTargets) { u32 v[] = {aTargets, aUtf}; change(who, prop, 4, 32, string_view((char *)v, 8)); }
        else if ((target == aUtf || target == 31) && text.size() + 64 < size_t(maxLen) * 4) change(who, prop, target, 8, text);
        else prop = 0;
        Pad out;
        out << who << u32(0) << u8(31) << u8(0) << u16(0) << e.at<u32>(4) << who << e.at<u32>(16) << target << prop;
        out.s.resize(40);
        request(25, 0, out);
    }
    std::optional<string> receive(const Event &e) {
        if ((e.b[0] & 127) == 31) {
            u32 kind = 0;
            incoming.clear();
            if (!e.at<u32>(20)) return "";
            string s = property(win, aProp, true, &kind);
            incr = kind == aIncr;
            if (!incr) return s;
        } else if (incr && e.at<u32>(8) == aProp && !e.b[16]) {
            string s = property(win, aProp, true);
            incoming += s;
            if (s.empty()) { incr = false; return std::move(incoming); }
        }
        return {};
    }
    bool closing(const Event &e) const { return e.at<u32>(8) == aProtocols && e.at<u32>(12) == aDelete; }
    void setTitle(const string &t) {
        static u32 name = atom("_NET_WM_NAME"), utf = atom("UTF8_STRING");
        change(win, 39, 31, 8, t);
        change(win, name, utf, 8, t);
    }
    void point(int c) {
        if (c == cursor) return;
        cursor = c;
        request(2, 0, Pad() << win << u32(0x4000) << cursors[c]);
    }
    vector<u32> shown;
    void image(const vector<u32> &px) {
        int a = 0, z = h;
        if (shown.size() == px.size()) {
            auto same = [&](int y) { return !memcmp(&px[size_t(y) * w], &shown[size_t(y) * w], size_t(w) * 4); };
            while (a < z && same(a)) a++;
            while (z > a && same(z - 1)) z--;
        }
        int rows = std::clamp<i64>((i64(maxLen) - 8) / w, 1, h);
        for (int y = a; y < z; y += rows) {
            int n = std::min(rows, z - y);
            request(72, 2, Pad() << win << gc << u16(w) << u16(n) << i16(0) << i16(y) << u8(0) << depth << u16(0), string_view((const char *)(px.data() + size_t(y) * w), size_t(n) * w * 4));
        }
        shown = px;
    }
    u32 sym(u8 code, u16 state) {
        size_t row = size_t(code - minKey) * perKey;
        if (code < minKey || row + perKey > keys.size() || !perKey) return 0;
        int group = state >> 13 & 1, level = state & 1;
        auto k = [&](int i) { return i < perKey ? keys[row + i] : 0; };
        if (state & 0x80) { u32 v = k(4 + group * 2 + level); if (v || (v = k(4 + level))) return v; }
        u32 lo = k(group * 2), hi = k(group * 2 + 1);
        if (!lo) { lo = k(0); hi = k(1); }
        if (hi >= 0xff80 && hi <= 0xffbd) return (state >> 4 & 1) != level ? hi : lo;
        u32 v = level && hi ? hi : lo;
        if (state & 2 && ((lo >= 'a' && lo <= 'z') || (lo >= 0xe0 && lo <= 0xfe && lo != 0xf7))) v = level ? lo : hi ? hi : lo - 32;
        return v;
    }
};
