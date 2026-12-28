#pragma once
#include "files.hpp"
#include <array>
#include <deque>
#include <optional>
#include <unordered_map>

using i16 = int16_t;
struct Event { u8 b[32]; template <class T> T at(int i) const { T v; memcpy(&v, b + i, sizeof v); return v; } };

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
        d = mapped(path);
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
