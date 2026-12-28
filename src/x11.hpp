#pragma once
#include "files.hpp"
#include <array>
#include <cerrno>
#include <cstddef>
#include <deque>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unordered_map>

using i16 = int16_t;
struct Event { u8 b[32]; template <class T> T at(int i) const { T v; memcpy(&v, b + i, sizeof v); return v; } };
struct Pad { string s; template <class T> Pad &operator<<(T v) { s.append((char *)&v, sizeof v); return *this; } };

struct Display {
    int fd = -1;
    u32 root = 0, visual = 0, win = 0, gc = 0, base = 0, maxLen = 65535;
    u8 depth = 24, minKey = 8, perKey = 0;
    int w = 1200, h = 760, screenW = 0, screenH = 0;
    vector<u32> keys;
    std::deque<Event> queue;
    u32 cursors[3]{};
    int cursor = -1;
    bool dead = false;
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
        u32 del = atom("WM_DELETE_WINDOW");
        change(win, atom("WM_PROTOCOLS"), 4, 32, string_view((char *)&del, 4));
        setTitle(title);
        point(0);
        request(8, 0, Pad() << win);
    }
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
        int rows = std::clamp<long>((long(maxLen) - 8) / w, 1, h);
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

struct Glyph { int w = 0, h = 0, x = 0, y = 0; float adv = 0; vector<u8> a; };
struct Font {
    string_view d;
    size_t cmap = 0, loca = 0, glyf = 0, hmtx = 0;
    int metrics = 0, count = 0, asc = 0, desc = 0;
    float em = 1;
    bool longLoca = false;
    int u(size_t i, int n = 2) const { u32 v = 0; if (i + n > d.size()) return 0; while (n--) v = v << 8 | u8(d[i++]); return v; }
    int s(size_t i) const { return int16_t(u(i)); }
    bool open(const char *path) {
        int fd = ::open(path, O_RDONLY | O_CLOEXEC);
        struct stat st;
        if (fd < 0) return false;
        void *m = fstat(fd, &st) ? MAP_FAILED : mmap(nullptr, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
        close(fd);
        if (m == MAP_FAILED) return false;
        d = {(char *)m, size_t(st.st_size)};
        size_t o = d.starts_with("ttcf") ? u(12, 4) : 0, cm = 0;
        for (int i = 0, n = u(o + 4); i < n; i++) {
            size_t t = o + 12 + i * 16, at = u(t + 8, 4);
            string_view name = d.substr(t, 4);
            if (name == "head") { em = u(at + 18); longLoca = u(at + 50); }
            if (name == "hhea") { asc = s(at + 4); desc = s(at + 6); metrics = u(at + 34); }
            if (name == "maxp") count = u(at + 4);
            if (name == "hmtx") hmtx = at;
            if (name == "loca") loca = at;
            if (name == "glyf") glyf = at;
            if (name == "cmap") cm = at;
        }
        for (int i = 0, n = cm ? u(cm + 2) : 0; i < n; i++) {
            size_t t = cm + u(cm + 8 + i * 8, 4);
            int f = u(t);
            if (f == 12 || (f == 4 && !cmap)) cmap = t;
        }
        return cmap && loca && glyf && hmtx && em && metrics;
    }
    int index(u32 c) const {
        if (u(cmap) == 12) {
            int lo = 0, hi = u(cmap + 12, 4) - 1;
            while (lo <= hi) {
                int m = (lo + hi) / 2;
                size_t g = cmap + 16 + size_t(m) * 12;
                if (c < u32(u(g, 4))) hi = m - 1;
                else if (c > u32(u(g + 4, 4))) lo = m + 1;
                else return u(g + 8, 4) + c - u(g, 4);
            }
            return 0;
        }
        if (c > 0xffff) return 0;
        int n = u(cmap + 6) / 2;
        for (int i = 0; i < n; i++) {
            size_t e = cmap + 14 + i * 2;
            if (c > u32(u(e))) continue;
            u32 a = u(e + n * 2 + 2);
            if (c < a) return 0;
            size_t r = e + n * 6 + 2;
            int delta = u(e + n * 4 + 2), off = u(r);
            if (!off) return (c + delta) & 0xffff;
            int g = u(r + off + (c - a) * 2);
            return g ? (g + delta) & 0xffff : 0;
        }
        return 0;
    }
    struct P { float x, y; bool on; };
    void outline(int g, vector<vector<P>> &out, float a, float b, float c, float e, float dx, float dy, int depth) const {
        if (g < 0 || g >= count || depth > 6) return;
        size_t p = glyf + (longLoca ? u(loca + g * 4, 4) : u(loca + g * 2) * 2), end = glyf + (longLoca ? u(loca + g * 4 + 4, 4) : u(loca + g * 2 + 2) * 2);
        if (end <= p) return;
        int n = s(p);
        p += 10;
        if (n < 0) {
            int f;
            do {
                f = u(p);
                int sub = u(p + 2), x, y;
                p += 4;
                if (f & 1) { x = s(p); y = s(p + 2); p += 4; } else { x = int8_t(u(p, 1)); y = int8_t(u(p + 1, 1)); p += 2; }
                float q[4] = {1, 0, 0, 1};
                auto fix = [&] { p += 2; return s(p - 2) / 16384.f; };
                if (f & 8) q[0] = q[3] = fix();
                else if (f & 64) { q[0] = fix(); q[3] = fix(); }
                else if (f & 128) for (float &v : q) v = fix();
                if (!(f & 2)) x = y = 0;
                outline(sub, out, a * q[0] + c * q[1], b * q[0] + e * q[1], a * q[2] + c * q[3], b * q[2] + e * q[3], a * x + c * y + dx, b * x + e * y + dy, depth + 1);
            } while (f & 32 && p < d.size());
            return;
        }
        vector<int> ends(n);
        for (int &v : ends) { v = u(p); p += 2; }
        int pts = n ? ends.back() + 1 : 0;
        p += 2 + u(p);
        vector<u8> flags;
        while ((int)flags.size() < pts && p < d.size()) { u8 f = u(p++, 1); int k = f & 8 ? u(p++, 1) + 1 : 1; while (k--) flags.push_back(f); }
        if ((int)flags.size() < pts) return;
        vector<P> v(pts);
        for (int axis = 0; axis < 2; axis++) {
            int at = 0;
            for (int i = 0; i < pts; i++) {
                bool one = flags[i] & (2 << axis), same = flags[i] & (16 << axis);
                if (one) at += same ? u(p, 1) : -u(p, 1), p++;
                else if (!same) at += s(p), p += 2;
                (axis ? v[i].y : v[i].x) = at;
                v[i].on = flags[i] & 1;
            }
        }
        for (int i = 0, from = 0; i < n; from = ends[i++] + 1) {
            if (ends[i] < from || ends[i] >= pts) continue;
            out.emplace_back();
            for (int k = from; k <= ends[i]; k++) out.back().push_back({a * v[k].x + c * v[k].y + dx, b * v[k].x + e * v[k].y + dy, v[k].on});
        }
    }
    float top(u32 cp) const {
        vector<vector<P>> shape;
        outline(index(cp), shape, 1, 0, 0, 1, 0, 0, 0);
        float y = 0;
        for (auto &c : shape) for (auto &p : c) y = std::max(y, p.y);
        return y;
    }
    float fit(float size) {
        float x = top('x'), k = size / em;
        if (x <= 0) return size;
        size *= std::max(1.f, roundf(x * k)) / (x * k);
        k = size / em;
        zone[0] = x * k, zone[1] = top('H') * k, zone[2] = std::max(0.f, (top('o') - x) * k) + .02f;
        return size;
    }
    float zone[3]{};
    float snap(float y) const {
        float x = zone[0], h = zone[1], o = zone[2];
        if (y <= 0) return std::min(0.f, y + o);
        if (y <= x) return y * roundf(x) / x;
        if (y <= x + o || h <= x + o) return roundf(x) + std::max(0.f, y - x - o);
        if (y <= h) return roundf(x) + (y - x - o) * (roundf(h) - roundf(x)) / (h - x - o);
        return roundf(h) + std::max(0.f, y - h - o);
    }
    Glyph raster(int g, float size, int style, float shift, bool hint) const {
        Glyph o;
        float k = size / em;
        hint &= zone[0] > 0;
        o.adv = u(hmtx + std::min(g, metrics - 1) * 4) * k;
        vector<vector<P>> shape;
        outline(g, shape, k, 0, 0, -k, shift, 0, 0);
        for (auto &c : shape) for (auto &p : c) {
            if (hint) p.y = -snap(-p.y);
            if (style & Italic) p.x -= p.y * .2f;
        }
        if (style & Bold) {
            float w = size * .055f;
            o.adv += w * .6f;
            for (size_t i = 0, n = shape.size() * 2; i < n; i++) { auto copy = shape[i]; for (auto &p : copy) p.x += w / 2; shape.push_back(copy); }
        }
        float x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
        for (auto &c : shape) for (auto &p : c) x0 = std::min(x0, p.x), x1 = std::max(x1, p.x), y0 = std::min(y0, p.y), y1 = std::max(y1, p.y);
        if (x1 <= x0 || y1 <= y0 || x1 - x0 > 2000 || y1 - y0 > 2000) return o;
        o.x = floor(x0), o.y = floor(y0), o.w = int(ceil(x1)) - o.x + 2, o.h = int(ceil(y1)) - o.y + 1;
        vector<float> acc(size_t(o.w) * o.h + 4);
        auto line = [&](float ax, float ay, float bx, float by) {
            if (ay == by) return;
            float dir = 1;
            if (ay > by) { std::swap(ax, bx); std::swap(ay, by); dir = -1; }
            float slope = (bx - ax) / (by - ay), x = ax;
            for (int y = ay; y < std::min(o.h, int(ceil(by))); y++) {
                float *r = &acc[size_t(y) * o.w], dy = std::min(y + 1.f, by) - std::max(float(y), ay), nx = x + slope * dy, d = dy * dir;
                float l = std::min(x, nx), h = std::max(x, nx), lf = floor(l), hc = ceil(h);
                int li = lf, hi = hc;
                if (hi <= li + 1) { float m = .5f * (x + nx) - lf; r[li] += d - d * m; r[li + 1] += d * m; }
                else {
                    float s = 1 / (h - l), f = l - lf, a0 = .5f * s * (1 - f) * (1 - f), g = h - hc + 1, am = .5f * s * g * g;
                    r[li] += d * a0;
                    if (hi == li + 2) r[li + 1] += d * (1 - a0 - am);
                    else {
                        float a1 = s * (1.5f - f);
                        r[li + 1] += d * (a1 - a0);
                        for (int i = li + 2; i < hi - 1; i++) r[i] += d * s;
                        r[hi - 1] += d * (1 - (a1 + (hi - li - 3) * s) - am);
                    }
                    r[hi] += d * am;
                }
                x = nx;
            }
        };
        for (auto &c : shape) {
            size_t n = c.size();
            if (n < 2) continue;
            auto mid = [](P a, P b) { return P{(a.x + b.x) / 2, (a.y + b.y) / 2, true}; };
            P start = c[0].on ? c[0] : c[n - 1].on ? c[n - 1] : mid(c[0], c[n - 1]), at = start, ctl{};
            bool has = false;
            auto to = [&](P e) {
                for (int i = 1, m = has ? 6 : 1; i <= m; i++) {
                    float t = float(i) / m, q = 1 - t;
                    P z = has ? P{q * q * start.x + 2 * q * t * ctl.x + t * t * e.x, q * q * start.y + 2 * q * t * ctl.y + t * t * e.y, true} : e;
                    line(at.x - o.x, at.y - o.y, z.x - o.x, z.y - o.y);
                    at = z;
                }
                start = e;
                has = false;
            };
            P first = start;
            for (size_t i = c[0].on; i < n; i++) {
                if (c[i].on) to(c[i]);
                else { if (has) to(mid(ctl, c[i])); ctl = c[i]; has = true; }
            }
            to(first);
        }
        o.a.resize(size_t(o.w) * o.h);
        for (int y = 0; y < o.h; y++) { float s = 0; for (int x = 0; x < o.w; x++) { s += acc[size_t(y) * o.w + x]; o.a[size_t(y) * o.w + x] = std::min(255.f, fabsf(s) * 255 + .5f); } }
        return o;
    }
};
