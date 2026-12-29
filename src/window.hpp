#pragma once
#include "agent.hpp"
#if defined _WIN32
#include "win32.hpp"
#elif defined __APPLE__
#include "cocoa.hpp"
#elif defined __EMSCRIPTEN__
#include "canvas.hpp"
#else
#include "x11.hpp"
#endif
#include <dirent.h>

struct Theme { u32 bg, panel, line, edge, text, muted, accent, select, hover, shadow; };
constexpr Theme light{0xffffff, 0xffffff, 0xf1f4f3, 0xe2e8e6, 0x1c2625, 0x98a5a3, 0x00796f, 0xeaf6f3, 0xf3f6f5, 0x0b2b27};
constexpr Theme dark{0x151a19, 0x1e2523, 0x1c2321, 0x2b3432, 0xe3e9e7, 0x6f7d7a, 0x90f3cd, 0x1b2e29, 0x29322f, 0x000000};

enum Act {
    None, New, Open, Save, SaveAs, Quit, Undo, Redo, Cut, Copy, Paste, Clear, BoldText, AlignLeft, AlignCenter, AlignRight,
    AsGeneral, AsNumber, AsMoney, AsPercent, AsDate, AsDateTime, MoreDec, LessDec, SortUp, SortDown, Filter, Unfilter, Freeze, Find, FindNext, Goto,
    RowAbove, RowBelow, RowDelete, ColLeft, ColRight, ColDelete, FillDown, AddSheet, RenameSheet, DeleteSheet, ToggleTheme, Settings, Help, ItalicText, UnderlineText, StrikeText, FillColor, TextColor, SelectAll, ZoomIn, ZoomOut, ZoomReset,
    MainMenu, FormatMenu, StyleMenu, Assistant, AgentMenu, UseClaude, UseCodex, UseAnthropic, UseOpenAI, ApiKey, ModelMenu, PickModel, EffortMenu, PickEffort, WebSearch, Model, Address, NewChat, Update,
    BorderMenu, BorderAll, BorderOut, BorderTop, BorderBottom, BorderNone, MergeCells, SplitCells, AddChart, ChartColumn, ChartBar, ChartLine, ChartPie, ChartStack, ChartTitle, ChartRange, ChartDelete,
    Recent, PickRecent, Recover, EditCell, Total
};
struct Item { const char *label, *hint; Act act; };

struct Line {
    string s;
    size_t a = 0, b = 0;
    void set(string t, bool all = false) { s = std::move(t); b = s.size(); a = all ? 0 : b; }
    size_t lo() const { return std::min(a, b); }
    size_t hi() const { return std::max(a, b); }
    void insert(const string &t) { s.replace(lo(), hi() - lo(), t); a = b = lo() + t.size(); }
    size_t left(size_t i) const { if (i) i--; while (i && (s[i] & 0xC0) == 0x80) i--; return i; }
    size_t right(size_t i) const { if (i < s.size()) i++; while (i < s.size() && (s[i] & 0xC0) == 0x80) i++; return i; }
    bool key(u32 k, bool ctrl, bool shift) {
        size_t n = b;
        if (k == 0xff51) n = !shift && a != b ? lo() : left(b);
        else if (k == 0xff53) n = !shift && a != b ? hi() : right(b);
        else if (k == 0xff50) n = 0;
        else if (k == 0xff57) n = s.size();
        else if (ctrl && k == 'a') { a = 0; b = s.size(); return true; }
        else if (k == 0xff08 || k == 0xffff) { if (a == b) (k == 0xff08 ? a : b) = k == 0xff08 ? left(b) : right(b); insert(""); return true; }
        else return false;
        if (ctrl && (k == 0xff51 || k == 0xff53)) {
            bool back = k == 0xff51;
            while (back ? n > 0 && word(s[n - 1]) : n < s.size() && word(s[n])) n += back ? -1 : 1;
        }
        b = n;
        if (!shift) a = b;
        return true;
    }
};

struct App {
    Display x;
    Theme t = light;
    bool isDark = false;
    float scale = 1, zoom = 1, ui = 1, gs = 1;
    bool fingers = false, grabbed = false, keys = false, smart = false, fromDeck = false, onTabs = false;
    int tabX = 0, tabSeen = -1;
    int ox = 0, oy = 0;
    vector<u32> px;
    std::deque<Font> fonts;
    size_t nextFont = 0;
    std::unordered_map<u32, Glyph> glyphs;
    float fontSize = 13, digitAdv = 0;
    int asc = 0;

    int r = 0, c = 0, r2 = 0, c2 = 0, top = 0, left = 0;
    bool filtered = false;
    vector<u32> flt;
    bool editing = false, quick = false, picking = false, inBar = false;
    size_t pickAt = 0, pickEnd = 0;
    int pr = 0, pc = 0, pr2 = 0, pc2 = 0;
    Line line, ask;
    Act prompt = None;
    vector<string> list;
    int pickItem = -1;
    vector<Item> menu;
    int menuX = 0, menuY = 0, menuPick = -1, barEnd = 0;
    int chosen = 0;
    vector<string> models, names;
    static constexpr const char *efforts[] = {"", "low", "medium", "high", "xhigh", "max"};
    int mx = 0, my = 0, clickX = -1, clickY = -1, clicks = 0;
    u32 lastClick = 0, now = 0;
    enum { Idle, Selecting, SelRows, SelCols, Sizing, Filling, Picking, ScrollV, ScrollH, Texting, Moving, Stretching } drag = Idle;
    int dragCol = 0, dragX = 0, dragW = 0, fr = 0, fc = 0, grab = 0;
    string status, needle;
    Act armed = None, asking = None, after = None;
    string question, detail;
    bool settings = false, gridLines = true, header = true;
    int autosave = 0;
    pid_t child = 0;
    size_t childAt = 0;
    i64 &disk = seen, dirtyAt = 0;
    bool running = true, owner = false, cutting = false, incr = false, help = false;
    vector<vector<Cell>> clip;
    vector<Area> clipMerged;
    int clipR = 0, clipC = 0, clipSheet = 0;
    string clipText;
    u32 deadKey = 0;
    string sumText;
    u64 sumKey[7]{};

    Agent agent;
    Live live;
    Job check, install;
    Line chatLine;
    bool chat = false, typing = false, updates = true;
    int chatScroll = 0;
    string fresh;
    int side() const { return !chat ? 0 : fingers && x.w < u(700) ? x.w : std::min(u(360), x.w / 2); }
    int wide() const { return x.w - side() ? x.w - side() : x.w; }
    int &frozen() const { return B.sheets[B.cur].frozen; }
    int p(int v) const { return int(v * scale + .5f); }
    int u(int v) const { return int(v * ui + .5f); }
    int g(int v) const { return int(v * gs + .5f); }
    int bar() const { return u(46); }
    int gridY() const { return bar(); }
    int headH() const { return g(26); }
    int rowH() const { return g(27); }
    int footY() const { return x.h - u(fingers ? 44 : 30); }
    int headW() const { return g(20) + int(ceil(std::to_string(std::max(100, rowAt(top) + rowsShown())).size() * headDigit)); }
    int colW(int k) const { auto &w = B.sheets[B.cur].width; return g(k < (int)w.size() && w[k] ? w[k] : 100); }
    int rowsShown() const { return std::max(1, (footY() - gridY() - headH()) / rowH()); }
    int rowCount() const { return filtered ? flt.size() : B.sheets[B.cur].rows.size(); }
    int rowMax() const { return std::max(0, filtered ? (int)flt.size() - 1 : std::min(MaxRows, std::max(1048576, rowCount())) - 1); }
    int rowAt(int v) const { return !filtered ? v : v < (int)flt.size() ? flt[v] : -1; }
    int colCount() const {
        size_t n = 0;
        auto &rows = B.sheets[B.cur].rows;
        for (size_t i = 0; i < rows.size() && i < 1000; i++) n = std::max<size_t>(n, rows[i].n);
        return n;
    }
    int lineRow(int i) const { return i < frozen() ? i : top + i; }
    int rowY(int v) const { return gridY() + headH() + (v < frozen() ? v * rowH() : (v - top) * rowH() - oy); }
    int colX(int k) const { int at = headW() - ox; if (k < left) return -p(4000); for (int i = left; i < k; i++) { at += colW(i); if (at > x.w + p(4000)) break; } return at; }
    int hitCol(int at) const { int k = left; for (int e = headW() - ox; k < MaxCols - 1 && (e += colW(k)) <= at;) k++; return k; }
    int hitRow(int at) const { at -= gridY() + headH(); return std::clamp(lineRow(std::max(0, (at < frozen() * rowH() ? at : at + oy) / rowH())), 0, rowMax()); }

    float widths[256]{};
    const Glyph *quick_[4][256]{};
    float headDigit = 0;
    struct Face { float scale = 1, fontSize = 13, digitAdv = 0, widths[256]{}; int asc = 0; std::unordered_map<u32, Glyph> glyphs; const Glyph *quick_[4][256]{}; } spare;
    void swapFace() {
        std::swap(scale, spare.scale), std::swap(fontSize, spare.fontSize), std::swap(digitAdv, spare.digitAdv), std::swap(widths, spare.widths);
        std::swap(asc, spare.asc), std::swap(glyphs, spare.glyphs), std::swap(quick_, spare.quick_);
    }
    u8 gamma[2][256];
    void clearFont() {
        glyphs.clear();
        memset(quick_, 0, sizeof quick_);
        for (int i = 0; i < 256; i++) { gamma[0][i] = 255 * powf(i / 255.f, .85f) + .5f; gamma[1][i] = 255 * powf(i / 255.f, .72f) + .5f; }
        float was = fontSize;
        bool known = fingers && widths[32];
        fontSize = fonts.empty() ? 13 * scale : fonts[0].fit(13.2f * scale);
        for (int i = 32; i < 256; i++) widths[i] = known ? widths[i] * fontSize / was : glyph(i).adv;
        std::fill_n(widths, 32, widths[32]);
        digitAdv = *std::max_element(widths + '0', widths + '9' + 1);
        std::fill_n(widths + '0', 10, digitAdv);
        asc = fonts.empty() ? 0 : int(fonts[0].asc * fontSize / fonts[0].em + .5f);
    }
    bool loadFont() {
#if defined _WIN32
        static const string root = "C:/Windows/Fonts/";
        static const char *paths[] = {"segoeui.ttf", "seguisym.ttf", "msyh.ttc", "malgun.ttf", "YuGothR.ttc", "Nirmala.ttc", "LeelawUI.ttf", "seguiemj.ttf"};
#elif defined __APPLE__
        static const string root = "/System/Library/Fonts/";
        static const char *paths[] = {"SFNS.ttf", "Helvetica.ttc", "Supplemental/Arial Unicode.ttf", "Apple Symbols.ttf"};
#else
        static const string root = "/usr/share/fonts/";
        static const char *paths[] = {
            "Adwaita/AdwaitaSans-Regular.ttf", "inter/InterVariable.ttf", "noto/NotoSans-Regular.ttf", "truetype/noto/NotoSans-Regular.ttf", "google-noto/NotoSans-Regular.ttf", "google-noto-vf/NotoSans[wght].ttf",
            "liberation/LiberationSans-Regular.ttf", "truetype/liberation/LiberationSans-Regular.ttf", "truetype/liberation2/LiberationSans-Regular.ttf", "liberation-sans/LiberationSans-Regular.ttf",
            "TTF/DejaVuSans.ttf", "truetype/dejavu/DejaVuSans.ttf", "dejavu-sans-fonts/DejaVuSans.ttf", "truetype/ubuntu/Ubuntu-R.ttf", "noto/NotoSansSymbols2-Regular.ttf"};
#endif
        while (nextFont < std::size(paths)) {
            Font f;
            if (f.open((root + paths[nextFont++]).c_str())) { fonts.push_back(f); return true; }
        }
        if (nextFont++ == std::size(paths)) {
            Font f;
            if (scanFonts(root, f, 0) || scanFonts("/usr/local/share/fonts", f, 0)) { fonts.push_back(f); return true; }
        }
        return false;
    }
    static bool scanFonts(const string &dir, Font &f, int depth) {
        DIR *d = depth < 5 ? opendir(dir.c_str()) : nullptr;
        bool ok = false;
        while (dirent *e = d && !ok ? readdir(d) : nullptr) {
            string n = e->d_name, path = dir + "/" + n;
            if (n[0] == '.') continue;
            ok = upper(n).ends_with(".TTF") ? f.open(path.c_str()) && f.index('A') : scanFonts(path, f, depth + 1);
        }
        if (d) closedir(d);
        return ok;
    }
    const Glyph &glyph(u32 cp, int style = 0, int phase = 0) {
        style &= Bold | Italic;
        const Glyph *none = nullptr, *&slot = cp < 256 && !style ? quick_[phase][cp] : none;
        if (slot) return *slot;
        u32 key = cp | phase << 21 | style << 23;
        auto it = glyphs.find(key);
        if (it == glyphs.end()) {
            size_t i = 0;
            int g = 0;
            for (; i < fonts.size() || loadFont(); i++) if ((g = fonts[i].index(cp))) break;
            if (!g) i = 0;
            it = glyphs.emplace(key, fonts.empty() ? Glyph{} : fonts[i].raster(g, fontSize, style, phase / 4.f, !i)).first;
        }
        slot = &it->second;
        return it->second;
    }
    float advance(u32 cp, int style = 0) { return (cp < 256 ? widths[cp] : glyph(cp).adv) + (style & Bold ? fontSize * .033f : 0); }
    int textW(string_view s, int style = 0) const { float w = 0; for (size_t i = 0; i < s.size();) w += const_cast<App *>(this)->advance(decode(s, i), style); return ceil(w); }

    void rect(int ax, int ay, int w, int h, u32 col) {
        int x0 = std::max(0, ax), x1 = std::min(x.w, ax + w), y1 = std::min(x.h, ay + h);
        for (int j = std::max(0, ay); j < y1 && x1 > x0; j++) std::fill_n(&px[size_t(j) * x.w + x0], x1 - x0, col);
    }
    void dot(int ax, int ay, u32 col, int a) {
        if (ax < 0 || ay < 0 || ax >= x.w || ay >= x.h || a <= 0) return;
        u32 &d = px[size_t(ay) * x.w + ax], q = 255 - a;
        d = (((d & 0xff00ff) * q + (col & 0xff00ff) * a + 0x800080) >> 8 & 0xff00ff) | (((d & 0xff00) * q + (col & 0xff00) * a + 0x8000) >> 8 & 0xff00);
    }
    int hidden0 = 0, hidden1 = 0;
    void round(int ax, int ay, int w, int h, float rad, u32 col, int alpha = 255, float stroke = 0) {
        rad = std::min(rad, std::min(w, h) / 2.f);
        int edge = ceil(std::max(rad, stroke)) + 1;
        for (int j = std::max(0, -ay); j < h && ay + j < x.h; j++)
            for (int i = std::max(0, -ax); i < w && ax + i < x.w; i++) {
                if (i == edge && ay + j >= hidden0 && ay + j < hidden1 && w > 2 * edge) i = w - edge;
                if (i == edge && j >= edge && j < h - edge && w > 2 * edge) {
                    if (!stroke && alpha == 255) rect(ax + i, ay + j, w - 2 * edge, 1, col);
                    else if (!stroke) for (int k = i; k < w - edge; k++) dot(ax + k, ay + j, col, alpha);
                    i = w - edge;
                }
                float dx = fabsf(i + .5f - w / 2.f) - w / 2.f + rad, dy = fabsf(j + .5f - h / 2.f) - h / 2.f + rad;
                float d = std::min(std::max(dx, dy), 0.f) + hypotf(std::max(dx, 0.f), std::max(dy, 0.f)) - rad, a = std::clamp(.5f - d, 0.f, 1.f);
                if (stroke) a *= std::clamp(d + stroke + .5f, 0.f, 1.f);
                dot(ax + i, ay + j, col, int(a * alpha));
            }
    }
    int text(int ax, int ay, string_view s, u32 col, int c0 = 0, int c1 = 1 << 30, int style = 0) {
        float at = ax;
        c0 = std::max(c0, 0);
        c1 = std::min(c1, x.w);
        const u8 *ramp = gamma[bright(col) > 127];
        for (size_t i = 0; i < s.size() && at < c1;) {
            u32 cp = decode(s, i);
            float adv = advance(cp, style);
            if (cp > 32 && at + adv * 2 >= c0) {
                float pen = at + (cp >= '0' && cp <= '9' ? (digitAdv - glyph(cp).adv) / 2 : 0);
                int q = pen * 4 + .5f;
                const Glyph &g = glyph(cp, style, q & 3);
                int gx = (q >> 2) + g.x, gy = ay + asc + g.y;
                for (int j = std::max(0, -gy), k0 = std::max(0, c0 - gx), k1 = std::min(g.w, c1 - gx); j < g.h && gy + j < x.h; j++)
                    for (int k = k0; k < k1; k++) if (u8 a = g.a[size_t(j) * g.w + k]) dot(gx + k, gy + j, col, ramp[a]);
            }
            at += adv;
        }
        int a = std::max(ax, c0), w = std::min(int(at), c1) - a, thick = std::max(1, p(1));
        if (style & Underline) rect(a, ay + asc + p(2), w, thick, col);
        if (style & Strike) rect(a, ay + asc - int(fontSize * .28f), w, thick, col);
        return at;
    }
    static int bright(u32 c) { return ((c >> 16 & 255) * 77 + (c >> 8 & 255) * 151 + (c & 255) * 28) >> 8; }
    int midY(int y, int h) const { return y + (h - int(fontSize * 1.21f)) / 2; }
    bool over(int ax, int ay, int w, int h) const { return mx >= ax && mx < ax + w && my >= ay && my < ay + h; }
    bool hit(int ax, int ay, int w, int h) {
        if (clickX < ax || clickX >= ax + w || clickY < ay || clickY >= ay + h) return false;
        clickX = clickY = -1;
        return true;
    }
    bool tapped(int ax, int ay, int w, int h) { int d = fingers ? p(8) : 0; return hit(ax - d / 3, ay - d, w + d / 3 * 2, h + 2 * d); }
    bool button(int &ax, int y, const char *label, bool on = false) {
        int w = textW(label) + p(20), h = p(24);
        if (on || (menu.empty() && over(ax, y, w, h))) round(ax, y, w, h, p(6), on ? t.select : t.hover);
        text(ax + p(10), midY(y, h), label, on ? t.accent : t.muted);
        ax += w + p(4);
        return tapped(ax - w - p(4), y, w, h);
    }

    const vector<Area> &merged() const { return B.sheets[B.cur].merged; }
    Area grown{};
    u64 grownKey[6]{};
    const Area &sel() const {
        u64 key[] = {u64(r) << 32 | u32(r2), u64(c) << 32 | u32(c2), B.clock, u64(B.cur) << 1 | filtered, flt.size(), merged().size()};
        auto &me = const_cast<App &>(*this);
        if (!memcmp(key, grownKey, sizeof key)) return grown;
        memcpy(me.grownKey, key, sizeof key);
        Area a{B.cur, std::min(c, c2), std::min(r, r2), std::max(c, c2), std::max(r, r2)};
        if (a.r1 >= rowMax() || a.c1 >= MaxCols - 1) return me.grown = a;
        if (!filtered) return me.grown = grow(a, merged());
        vector<Area> shown;
        for (auto &m : merged()) if (Area v = inView(m); v.r1 >= v.r0) shown.push_back(v);
        return me.grown = grow(a, shown);
    }
    Area inView(Area m) const {
        if (filtered) m.r0 = std::lower_bound(flt.begin(), flt.end(), (u32)m.r0) - flt.begin(), m.r1 = std::upper_bound(flt.begin(), flt.end(), (u32)m.r1) - flt.begin() - 1;
        return m;
    }
    Area span(int v, int k) const {
        if (!merged().empty()) if (int row = rowAt(v); row >= 0) for (auto &m : merged()) if (holds(m, row, k)) return inView(m);
        return {B.cur, k, v, k, v};
    }
    bool one() const {
        if (merged().empty()) return r == r2 && c == c2;
        Area a = span(r, c);
        return r0() == a.r0 && r1() == a.r1 && c0() == a.c0 && c1() == a.c1;
    }
    int r0() const { return merged().empty() ? std::min(r, r2) : sel().r0; }
    int r1() const { return merged().empty() ? std::max(r, r2) : sel().r1; }
    int c0() const { return merged().empty() ? std::min(c, c2) : sel().c0; }
    int c1() const { return merged().empty() ? std::max(c, c2) : sel().c1; }
    const Cell *cell(int v, int k) const { return find(B.cur, rowAt(v), k); }
    bool full(int v, int k) const { auto q = cell(v, k); return q && q->len; }
    void reveal(int v, int k) {
        int n = rowsShown();
        if (v >= frozen()) { if (v <= top + frozen()) top = v - frozen(), oy = 0; if (v >= top + n) top = v - n + 1; }
        if (k <= left) left = k, ox = 0;
        while (left < k && colX(k) + colW(k) > wide() - p(12)) left++, ox = 0;
    }
    void move(int v, int k, bool extend = false) {
        v = std::clamp(v, 0, rowMax());
        k = std::clamp(k, 0, MaxCols - 1);
        if (!extend) { Area a = span(v, k); v = a.r0, k = a.c0; }
        r2 = v, c2 = k;
        if (!extend) r = v, c = k;
        reveal(v, k);
    }
    void hop(int dv, int dk, bool extend = false) {
        Area a = extend ? span(r2, c2) : span(r, c);
        move((dv > 0 ? a.r1 : dk && extend ? r2 : a.r0) + dv, (dk > 0 ? a.c1 : dv && extend ? c2 : a.c0) + dk, extend);
    }
    int jump(int v, int k, int dv, int dk) const {
        int endV = rowCount() - 1, endK = std::max(colCount() - 1, k), i = dv ? v : k, d = dv + dk, end = dv ? endV : endK;
        auto at = [&](int j) { return dv ? full(j, k) : full(v, j); };
        if (d > 0 && i >= end) return i;
        if (d < 0) end = 0;
        if (i == end) return i;
        i += d;
        if (at(i - d) && at(i)) { while (i != end && at(i + d)) i += d; return i; }
        while (i != end && !at(i)) i += d;
        return i;
    }

    void say(string s) { status = std::move(s); }
    bool confirm(Act a, const char *what, const char *more) {
        if (armed == a) { armed = None; return true; }
        asking = a;
        question = what;
        detail = more;
        return false;
    }
    bool leave(Act a) { return !B.dirty || confirm(a, "Save your changes?", "They will be lost if you don't save them."); }
    void answer(int i) {
        Act a = asking;
        bool unsaved = a == New || a == Open || a == Quit;
        asking = None;
        if (i == 2) {
            after = None;
#ifdef __EMSCRIPTEN__
            x.forget();
#endif
            return;
        }
        if (unsaved && !i) { after = a; act(Save); return; }
        armed = a;
        if (a == SaveAs) accept();
        else act(a);
        armed = None;
    }
    static i64 clockMs() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * i64(1000) + t.tv_nsec / 1000000; }
    void reap(bool wait) {
        int st;
        if (!child || awaited(child, &st, wait) != child) return;
        child = 0;
        if (!st) { disk = stamp(B.path); B.saved = childAt; B.dirty = B.undo.size() != B.saved; say(""); title(); }
        else say("Could not save. Check the disk or use Save as");
        dirtyAt = 0;
    }
    int tick() {
        reap(false);
        if (child) return 30;
        if (!B.dirty) dirtyAt = 0;
        else if (!dirtyAt) dirtyAt = clockMs();
        if (!autosave || !B.dirty || B.path.empty() || csv.buf || B.lossy || isOds(B.path) || (B.sheets.size() > 1 && !isXlsx(B.path))) return -1;
        i64 left = dirtyAt + autosave * i64(1000) - clockMs();
        if (left > 0) return left;
        if (editing || asking) return 500;
#ifdef __EMSCRIPTEN__
        if (!x.bound()) return -1;
#endif
        if (stamp(B.path) != disk) { say("Autosave paused: the file was changed by another program"); return -1; }
        return background() ? 30 : 500;
    }
#ifdef __EMSCRIPTEN__
    vector<Web::Known> known;
    u64 kept = 0;
    i64 draftAt = 0, pace = 2000;
    int draft() {
        if (!B.dirty) kept = 0;
        if (!B.dirty || csv.buf || B.clock == kept) { draftAt = 0; return -1; }
        i64 now = clockMs();
        if (!draftAt) draftAt = now + pace;
        if (draftAt > now) return draftAt - now;
        if (u32(u64(emscripten_get_now())) - this->now < 800) return 800;
        string to = B.lossy ? "/drafts/lossy" : "/drafts/draft";
        bool plain = !B.path.empty() && !isXlsx(B.path) && !isOds(B.path) && B.sheets.size() == 1 && bare();
        if (plain || !save(to + ".xlsx")) save(to + ".csv");
        kept = B.clock, draftAt = 0;
        pace = std::max<i64>(2000, (clockMs() - now) * 30);
        return -1;
    }
#endif
    bool background() {
        childAt = B.undo.size();
        return (child = aside([] { return save(B.path); }));
    }
    void title() { x.setTitle((B.dirty ? "* " : "") + (B.path.empty() ? "Untitled" : B.path.substr(B.path.rfind('/') + 1)) + " - rulo"); }
    void reset() {
        r = c = r2 = c2 = top = left = ox = oy = 0;
        held = -1;
        shots.clear();
        filtered = editing = false;
        flt.clear();
        if (!isXlsx(B.path) && !isOds(B.path)) for (auto &h : B.sheets) h.frozen = header && h.rows.size() > 1;
        disk = stamp(B.path);
        dirtyAt = 0;
        for (auto &s : B.sheets) fit(s);
        title();
    }
    void fit(Sheet &s, int only = -1) {
        int sh = &s - B.sheets.data();
        size_t n = std::min<size_t>(s.rows.size(), 300);
        std::unordered_set<u64> skip;
        for (auto &m : s.merged) if (m.r0 < 300 && m.c0 != m.c1) skip.insert(spot(m.r0, m.c0));
        for (size_t i = 0; i < n; i++)
            for (int k = only < 0 ? 0 : only; k < (only < 0 ? std::min<int>(s.rows[i].n, 256) : std::min<int>(s.rows[i].n, only + 1)); k++) {
                if (k >= (int)s.width.size()) s.width.resize(k + 1);
                if ((s.width[k] > 0 && only < 0) || (!skip.empty() && skip.count(spot(i, k)))) continue;
                s.width[k] = -std::clamp(int(textW(display(sh, i, k)) / scale) + 20, std::max(only < 0 ? 64 : 30, -s.width[k]), only < 0 ? 340 : 900);
            }
        for (int &w : s.width) w = abs(w);
    }
    void openFile(const string &path) {
        if (!load(path)) { say("Cannot open " + path); return; }
        if (csv.buf) csv.more();
#ifdef __EMSCRIPTEN__
        if (x.got.flags & 2) {
            csv.finish();
            B.path = x.got.as.empty() ? "" : "/files/" + x.got.as;
            B.lossy = x.got.flags & 4;
            touch();
        }
        x.opened();
#endif
        owner = owner && !clipText.empty();
        clip.clear();
        reset();
        say("");
    }
    void saveTo(const string &path) {
        bool xl = isXlsx(path);
        if (xl && B.lossy && B.path == path && !confirm(Save, "Overwrite this Excel file?", "It may lose fonts, images and features Rulo doesn't have.")) return;
        reap(true);
        if (!(xl && B.lossy) && B.path == path && disk && stamp(path) != disk && !confirm(Save, "Replace the newer file?", "Another program changed this file after you opened it.")) return;
        if (B.path == path && !after && !csv.buf && B.sheets[B.cur].rows.size() > 200000 && (xl || B.sheets.size() == 1) && background()) { say("Saving..."); return; }
        if (!save(path)) { say("Could not save " + path + (xl ? " (xlsx allows 1,048,576 rows)" : "")); return; }
        if (B.path.empty() || xl || B.sheets.size() == 1) { B.path = path; B.dirty = false; B.saved = B.undo.size(); disk = stamp(path); }
        if (xl) B.lossy = false;
        bool plain = xl || bare();
        say(!plain ? "CSV can't store colors, charts or merged cells. Save as .xlsx to keep them" : !xl && B.sheets.size() > 1 ? "CSV keeps only this sheet. Save as .xlsx to keep them all" : "");
        title();
        if (Act a = std::exchange(after, None); a && !B.dirty) act(a);
    }
    void edit(vector<Step> steps) { apply(std::move(steps)); title(); }
    void editing_(const string &s, bool q) { line.set(s); editing = true; quick = q; picking = inBar = false; reveal(r, c); pickItem = -1; }
    void startEdit() { if (rowAt(r) < 0) return; const Cell *q = cell(r, c); editing_(q ? (q->kind == Text ? "'" : "") + source(*q) : "", false); }
    bool commit() {
        if (!editing) return true;
        editing = picking = false;
        csv.finish();
        Cell old = get(B.cur, rowAt(r), c);
        string prev = old.kind == Text ? "'" + string(old.text()) : source(old), s = line.s;
        if (s == prev) return true;
        double d;
        u8 f;
        if (old.fmt == Percent && toNum(s, d, f) && f == General) s += '%';
        Cell next = typed(s);
        next.dress(old);
        vector<Step> st;
        put(st, B.cur, rowAt(r), c, next);
        edit(std::move(st));
        return true;
    }
    template <class F> void eachCell(F f) {
        csv.finish();
        vector<Step> st;
        int er = r1() < rowMax() ? r1() : std::max(rowCount() - 1, r), ec = c1() < MaxCols - 1 ? c1() : std::max(colCount() - 1, c);
        for (int v = r0(); v <= er; v++) {
            int row = rowAt(v);
            if (row < 0) continue;
            for (int k = c0(); k <= ec; k++) { Cell q = get(B.cur, row, k), o = q; f(q); if (memcmp((void *)&q, (void *)&o, sizeof q)) put(st, B.cur, row, k, q); }
        }
        edit(std::move(st));
    }
    void clear() { eachCell([](Cell &q) { if (!q.len) return; Cell e; e.dress(q); q = e; }); }
    void toggle(int bit) { const Cell *q = cell(r, c); bool on = q && q->style & bit; eachCell([&](Cell &k) { k.style = on ? k.style & ~bit : k.style | bit; }); }
    Act palette = None;
    static u32 swatch(int col, int row) {
        static const u32 base[] = {0x7c8785, 0xe5484d, 0xf76b15, 0xf5b800, 0x46a758, 0x12a594, 0x0090ff, 0x3e63dd, 0x8e4ec6, 0xe93d82};
        static const float mixes[] = {.82f, .62f, .35f, 0, -.28f, -.55f};
        return mix(base[col], mixes[row] < 0 ? 0 : 0xffffff, fabsf(mixes[row]));
    }
    int swatchW() const { return fingers ? std::min(p(33), (x.w - p(24)) / 10) : p(26); }
    int paletteW() const { return 10 * swatchW() + p(20); }
    int paletteH() const { return 6 * swatchW() + p(58); }
    void paint(u32 v) {
        bool fill = palette == FillColor;
        palette = None;
        std::map<u16, u16> ids;
        eachCell([&](Cell &q) {
            auto [it, fresh] = ids.insert({q.look, 0});
            if (fresh) { Look l = B.looks[q.look]; (fill ? l.fill : l.ink) = v; it->second = lookId(l); }
            q.look = it->second;
        });
    }
    void drawPalette() {
        int w = paletteW(), h = paletteH();
        menuX = std::clamp(menuX, 0, std::max(0, x.w - w));
        menuY = std::clamp(menuY, 0, std::max(0, x.h - h));
        popup(menuX, menuY, w, h);
        const char *none = palette == FillColor ? "No fill" : "Automatic";
        if (over(menuX + p(6), menuY + p(8), w - p(12), p(30))) round(menuX + p(6), menuY + p(8), w - p(12), p(30), p(6), t.hover);
        text(menuX + p(14), midY(menuY + p(8), p(30)), none, t.text);
        if (hit(menuX, menuY + p(6), w, p(34))) { paint(0); again = true; return; }
        for (int i = 0; i < 60; i++) {
            int z = swatchW(), ax = menuX + p(10) + i % 10 * z, ay = menuY + p(46) + i / 10 * z;
            bool on = over(ax, ay, z, z);
            round(ax + p(on ? 1 : 3), ay + p(on ? 1 : 3), z - p(on ? 2 : 6), z - p(on ? 2 : 6), p(6), swatch(i % 10, i / 10));
            if (hit(ax, ay, z, z)) { paint(swatch(i % 10, i / 10) | 0xff000000); again = true; return; }
        }
        if (clickX >= 0) { if (!hit(menuX, menuY, w, h)) palette = None; again = true; }
    }
    void format(u8 f) { eachCell([&](Cell &q) { q.fmt = f; }); }
    void align(u8 a) { eachCell([&](Cell &q) { q.style = (q.style & ~(Left | Center | Right)) | (q.style & a ? 0 : a); }); }

    void copy(bool cut) {
        csv.finish();
        clip.clear();
        clipMerged.clear();
        for (auto &m : merged()) if (Area v = inView(m); !filtered && v.r0 >= r0() && v.r1 <= r1() && v.c0 >= c0() && v.c1 <= c1()) clipMerged.push_back({0, v.c0 - c0(), v.r0 - r0(), v.c1 - c0(), v.r1 - r0()});
        clipText.clear();
        int er = std::min(r1(), std::max(rowCount() - 1, r0())), ec = std::min(c1(), std::max(colCount() - 1, c0()));
        for (int v = r0(); v <= er; v++) {
            clip.emplace_back();
            for (int k = c0(); k <= ec; k++) {
                clip.back().push_back(get(B.cur, rowAt(v), k));
                if (k > c0()) clipText += '\t';
                quote(clipText, display(B.cur, rowAt(v), k), '\t');
            }
            if (v < er) clipText += '\n';
        }
        clipR = rowAt(r0()), clipC = c0(), clipSheet = B.cur;
        cutting = cut;
        own();
        say(std::to_string(clip.size()) + " x " + std::to_string(ec - c0() + 1) + (cut ? " cells cut" : " cells copied"));
    }
    void own() { owner = true; x.own(clipText, now); }
    void paste(const vector<vector<Cell>> &src, bool internal) {
        if (src.empty() || rowAt(r0()) < 0) return;
        csv.finish();
        vector<Step> st;
        if (internal && cutting)
            for (size_t i = 0; i < src.size(); i++) for (size_t j = 0; j < src[i].size(); j++) put(st, clipSheet, clipR + i, clipC + j, Cell{});
        int h = src.size(), w = 0;
        for (auto &q : src) w = std::max(w, (int)q.size());
        int sr = r0(), sc = c0(), nr = h, nc = w;
        int limit = std::min(r1(), std::max(rowCount() - 1, sr));
        if (limit - sr + 1 > h && (limit - sr + 1) % h == 0) nr = limit - sr + 1;
        if (c1() - sc + 1 > w && w && (c1() - sc + 1) % w == 0 && c1() < MaxCols - 1) nc = c1() - sc + 1;
        Area dst{B.cur, sc, rowAt(sr), std::min(sc + nc - 1, MaxCols - 1), std::max(rowAt(sr), rowAt(std::min(sr + nr - 1, rowMax())))};
        std::unordered_set<u64> skip;
        if (internal && cutting && clipSheet != B.cur && !clipMerged.empty()) {
            Step k = kit(clipSheet);
            std::erase_if(k.kit->merged, [&](const Area &m) { return meets(m, {0, clipC, clipR, clipC + w - 1, clipR + h - 1}); });
            step(st, std::move(k));
        }
        if (!internal || h * w == 1) skip = covered(dst);
        else if (!clipMerged.empty() || !merged().empty()) {
            Step k = kit(B.cur);
            auto &all = k.kit->merged;
            std::erase_if(all, [&](const Area &m) { return meets(m, dst) || (cutting && clipSheet == B.cur && meets(m, {0, clipC, clipR, clipC + w - 1, clipR + h - 1})); });
            for (int i = 0; !filtered && i + h <= nr; i += h) for (int j = 0; j + w <= nc && sc + j + w <= MaxCols; j += w) for (auto &m : clipMerged) all.push_back({B.cur, m.c0 + sc + j, m.r0 + dst.r0 + i, m.c1 + sc + j, m.r1 + dst.r0 + i});
            step(st, std::move(k));
        }
        for (int i = 0; i < nr; i++) {
            int row = rowAt(sr + i);
            if (row < 0) break;
            for (int j = 0; j < nc && sc + j < MaxCols; j++) {
                if (j % w >= (int)src[i % h].size() || (!skip.empty() && skip.count(spot(row, sc + j)))) continue;
                Cell q = src[i % h][j % w];
                if (internal && q.kind == Form && !cutting) {
                    Cell o = q;
                    q = formula(moveRefs(o.f->src, row - (clipR + i % h), sc + j - (clipC + j % w)));
                    q.dress(o);
                } else if (!internal) { Cell o = get(B.cur, row, sc + j); q.dress(o); }
                put(st, B.cur, row, sc + j, q);
            }
        }
        if (internal && cutting) { cutting = false; clip.clear(); }
        edit(std::move(st));
        r = sr, c = sc, r2 = std::min(sr + nr - 1, rowMax()), c2 = std::min(sc + nc - 1, MaxCols - 1);
        say("");
    }
    void pasted(string s) {
        std::erase(s, '\0');
        if (editing || prompt) {
            for (char &q : s) if (q == '\n' || q == '\t') q = ' ';
            std::erase(s, '\r');
            (prompt ? ask : line).insert(s);
            if (prompt) refresh();
            return;
        }
        if (typing) { std::erase(s, '\r'); chatLine.insert(s); return; }
        if (s.empty()) return;
        char *buf = arena(s.size());
        memcpy(buf, s.data(), s.size());
        Csv one;
        one.buf = buf;
        vector<Row> rows;
        one.parse(0, s.size(), true, rows, '\t');
        vector<vector<Cell>> cells;
        for (auto &q : rows) cells.emplace_back(q.c, q.c + q.n);
        for (auto &q : cells) if (q.empty()) q.push_back({});
        paste(cells, false);
    }
    void fill(int a0, int b0, int a1, int b1, int er, int ec) {
        csv.finish();
        bool down = er > a1 || er < a0;
        int len = down ? a1 - a0 + 1 : b1 - b0 + 1;
        vector<Step> st;
        auto skip = covered({B.cur, std::min(b0, ec), std::max(0, rowAt(std::min(a0, er))), std::max(b1, ec), std::max(0, rowAt(std::max(a1, er)))});
        for (int lane = down ? b0 : a0; lane <= (down ? b1 : a1); lane++) {
            auto at = [&](int i) { return down ? std::pair{rowAt(a0 + i), lane} : std::pair{rowAt(lane), b0 + i}; };
            vector<double> v;
            u8 f = 0;
            for (int i = 0; i < len; i++) {
                auto [row, k] = at(i);
                Cell q = get(B.cur, row, k);
                double d;
                if (q.kind == Raw && toNum(q.text(), d, f)) v.push_back(d);
            }
            Cell first = get(B.cur, at(0).first, at(0).second);
            bool isDate = f == Date || (first.fmt == Date && first.kind == Raw), series = (int)v.size() == len && (len > 1 || isDate);
            double gap = len > 1 && series ? (v.back() - v[0]) / (len - 1) : 1;
            for (int i = 0; series && len > 2 && i < len; i++) series = fabs(v[0] + gap * i - v[i]) < 1e-9 * (1 + fabs(v[i]));
            int from = down ? (er < a0 ? er - a0 : len) : (ec < b0 ? ec - b0 : len), to = down ? (er < a0 ? 0 : er - a0 + 1) : (ec < b0 ? 0 : ec - b0 + 1);
            for (int i = from; i < to; i++) {
                int s = ((i % len) + len) % len;
                auto [sr, sc] = at(s);
                auto [row, k] = at(i);
                if (row < 0 || (!skip.empty() && skip.count(spot(row, k)))) continue;
                Cell o = get(B.cur, sr, sc), q = o;
                if (series) {
                    double d = v[0] + gap * i;
                    q = literal(f >= Date ? dateStr(d, f == DateTime) : f == Percent ? localize(general(d * 100)) + "%" : (f == Money ? "$" : "") + localize(general(d)));
                } else if (o.kind == Form) q = formula(moveRefs(o.f->src, row - sr, k - sc));
                q.dress(o);
                put(st, B.cur, row, k, q);
            }
        }
        edit(std::move(st));
    }

    void sort(bool down) {
        filtered = false;
        if (!sortRows(B.cur, frozen(), c, down)) { say("Split the merged cells that span several rows first"); return; }
        title();
        say("Sorted by column " + colName(c));
    }
    void filter(const string &s) {
        csv.finish();
        filtered = false;
        flt.clear();
        if (!s.empty()) {
            Crit k(str(s[0] == '<' || s[0] == '>' || s[0] == '=' ? s : "*" + s + "*"));
            bool plain = s[0] != '<' && s[0] != '>' && s[0] != '=';
            for (int i = 0; i < (int)B.sheets[B.cur].rows.size(); i++)
                if (i < frozen() || k(plain ? str(display(B.cur, i, c)) : cellValue(B.cur, i, c))) flt.push_back(i);
            filtered = true;
            say(std::to_string(flt.size() - std::min<size_t>(frozen(), flt.size())) + " rows match in column " + colName(c));
        }
        top = 0;
        move(0, c);
    }
    void search() {
        if (needle.empty()) return;
        csv.finish();
        string n = upper(needle);
        int rows = rowCount();
        auto has = [&](int row, int k) {
            const Cell *q = find(B.cur, row, k);
            if (!q || (q->kind != Form && q->len < n.size())) return false;
            if (q->kind == Form || q->fmt) return upper(display(B.cur, row, k)).find(n) != string::npos;
            for (u32 i = 0, m = n.size(); i + m <= q->len; i++) {
                u32 j = 0;
                while (j < m && up(q->s[i + j]) == n[j]) j++;
                if (j == m) return true;
            }
            return false;
        };
        for (int base = 0, size = 4096; base <= rows; base += size, size = std::min(size * 4, 1 << 20)) {
            int parts = hasForm || size < 60000 ? 1 : cores();
            vector<std::pair<int, int>> got(parts, {-1, -1});
            parallel(parts, [&](int part) {
                for (int i = base + i64(size) * part / parts, end = std::min(rows + 1, base + int(i64(size) * (part + 1) / parts)); i < end; i++) {
                    int v = (r + i) % std::max(rows, 1), row = rowAt(v), len = row >= 0 && row < (int)B.sheets[B.cur].rows.size() ? B.sheets[B.cur].rows[row].n : 0;
                    for (int k = i ? 0 : c + 1; k < (i == rows ? std::min(c + 1, len) : len); k++) if (has(row, k)) { got[part] = {v, k}; return; }
                }
            });
            for (auto [v, k] : got) if (v >= 0) { move(v, k); say(fingers ? "" : "F3 for next match"); return; }
        }
        say("No matches for \"" + needle + "\"");
    }

    void askFor(Act a, string s = "") {
        commit();
#ifdef __EMSCRIPTEN__
        if (a == SaveAs) s = s.substr(s.rfind('/') + 1);
#endif
        prompt = a; ask.set(s, a != Open); pickItem = -1; refresh(); }
    string folder() {
        char d[PATH_MAX];
        size_t s = B.path.rfind('/');
        return s != string::npos ? B.path.substr(0, s + 1) : getcwd(d, sizeof d) ? slashes(d) + "/" : "/";
    }
    void refresh() {
        list.clear();
        if (prompt != Open && prompt != SaveAs) return;
        ask.s = slashes(ask.s);
        size_t s = ask.s.rfind('/');
        string dir = s == string::npos ? "./" : ask.s.substr(0, s + 1), key = upper(ask.s.substr(s == string::npos ? 0 : s + 1));
        DIR *d = opendir(dir.c_str());
        while (dirent *e = d ? readdir(d) : nullptr) {
            string n = e->d_name, u = upper(n);
            if (n[0] == '.' && !key.starts_with(".")) continue;
            if (n == "." || n == ".." || u.find(key) == string::npos) continue;
            struct stat st;
            bool sub = !stat((dir + n).c_str(), &st) && S_ISDIR(st.st_mode);
            if (sub || (prompt == Open && (u.ends_with(".CSV") || u.ends_with(".TSV") || u.ends_with(".TAB") || u.ends_with(".TXT") || isXlsx(n) || isOds(n)))) list.push_back(dir + n + (sub ? "/" : ""));
        }
        if (d) closedir(d);
        std::sort(list.begin(), list.end(), [](auto &a, auto &b) { bool p = a.back() == '/', q = b.back() == '/'; return p != q ? q : upper(a) < upper(b); });
        pickItem = prompt == Open && !list.empty() ? 0 : -1;
    }
    void accept() {
        string s = pickItem >= 0 && pickItem < (int)list.size() ? list[pickItem] : ask.s;
        Act a = prompt;
        if (a == Open || a == SaveAs) s = slashes(s);
        if ((a == Open || a == SaveAs) && s.ends_with("/")) { ask.set(s); refresh(); return; }
        if (a == Open && access(s.c_str(), R_OK)) { say("Cannot open " + s); return; }
        if (a == SaveAs) {
            if (s.empty()) return;
#ifdef __EMSCRIPTEN__
            s = "/files/" + s.substr(s.rfind('/') + 1);
#endif
            if (isOds(s)) { say("Rulo opens .ods files but saves them as .xlsx"); return; }
            if (s.rfind('.') == string::npos || s.rfind('.') < s.rfind('/') + 1) s += B.sheets.size() > 1 ? ".xlsx" : ".csv";
            if (s != B.path && !access(s.c_str(), F_OK) && !confirm(SaveAs, "Replace this file?", "A file with that name already exists.")) return;
        }
        prompt = None;
        if (a == Open) openFile(s);
        else if (a == SaveAs) saveTo(s);
        else if (a == Find) { needle = s; search(); }
        else if (a == Filter) filter(s);
        else if (a == ApiKey) { mkdir(agent.home.c_str(), 0755); if (!agent.setKey(s)) say("Could not save the key"); }
        else if (a == Model || a == Address) { (a == Model ? agent.model : agent.url) = s; if (a == Address || agent.kind == Agent::OpenAI) agent.reset(); keep(); }
        else if (a == Goto) {
            Span q;
            const char *z = s.c_str();
            if (!scanSpan(z, q) || *z || (!q.sheet.empty() && sheetIndex(q.sheet) < 0)) { say("Type a cell like B12 or A1:C9"); return; }
            if (!q.sheet.empty()) go(sheetIndex(q.sheet));
            filtered = false;
            move(std::max(0, q.a.r), q.a.c);
            r2 = q.b.r < 0 ? rowMax() : q.b.r, c2 = q.b.c;
        } else if (a == ChartTitle || a == ChartRange) {
            Span q;
            const char *z = s.c_str();
            int from = scanSpan(z, q) && !*z ? q.sheet.empty() ? B.cur : sheetIndex(q.sheet) : -1;
            if (a == ChartRange && from < 0) { say("Type a range like A1:C9"); return; }
            tune([&](Chart &h) {
                if (a == ChartTitle) h.title = s;
                else h.series = chartOf(clip_({from, std::min(q.a.c, q.b.c), std::max(0, std::min(q.a.r, q.b.r)), std::max(q.a.c, q.b.c), q.a.r < 0 ? MaxRows : std::max(q.a.r, q.b.r)}), h.kind).series;
            });
        } else if (a == RenameSheet && !s.empty()) {
            if (auto *e = badName(s, B.cur)) { say(e); return; }
            renameSheet(B.cur, s);
            title();
        }
    }
    void go(int s) { commit(); B.cur = s; filtered = false; held = -1; top = left = ox = oy = 0; move(0, 0); }
    void setZoom(float z) {
        zoom = std::clamp(z, .6f, fingers ? 2.4f : 3.f);
        gs = base * zoom;
        if (!fingers) { scale = ui = gs; clearFont(); headDigit = digitAdv; return; }
        if (scale != base || glyphs.empty()) { scale = ui = base; clearFont(); }
        swapFace();
        scale = gs;
        clearFont();
        headDigit = digitAdv;
        swapFace();
    }
    void pan(int dx, int dy) {
        if (grabbed || asking || settings || help || palette || smart) return;
        if (!menu.empty()) { if (menuH() > x.h) menuY -= dy; return; }
        if (chat && mx >= x.w - side() && my >= bar()) { scrollChat(-dy); return; }
        if (onTabs) { tabX += dx; return; }
        int rh = rowH(), last = filtered ? std::max(0, rowCount() - 1 - frozen()) : std::max(top, rowCount() + 100 - rowsShown());
        i64 at = std::clamp<i64>(i64(top) * rh + oy + dy, 0, i64(last) * rh);
        top = at / rh, oy = at % rh;
        for (ox += dx; ox < 0 && left > 0;) ox += colW(--left);
        for (int end = std::max({left, colCount() + 5, 26}); left < end && ox >= colW(left);) ox -= colW(left++);
        ox = std::clamp(ox, 0, colW(left) - 1);
    }
    void pinch(float f) {
        if (asking || settings || help || palette || smart || prompt || !menu.empty() || side() == x.w) return;
        float was = gs;
        int ax = mx - headW(), ay = my - gridY() - headH(), sx = ax + ox, sy = ay + oy;
        setZoom(zoom * f);
        ox = sx * gs / was - ax, oy = 0;
        pan(0, int(sy * gs / was) - ay);
    }
    bool near_(int ax, int ay) const { return abs(mx - ax) <= u(22) && abs(my - ay) <= u(22); }
    void hold() {
        grabbed = false;
        if (asking || settings || help || palette || smart || prompt || !menu.empty() || !inGrid(my) || side() == x.w || mx >= wide()) return;
        int y0 = gridY() + headH(), hw = headW(), sx, sy, sl;
        bool cols = r1() >= rowMax(), rows = c1() >= MaxCols - 1;
        thumb(true, sx, sy, sl);
        if (fingers && !editing && !cols && !rows) {
            int ax = colX(c0()), ay = rowY(r0()), bx = colX(c1()) + colW(c1()), by = rowY(r1()) + rowH();
            bool low = near_(bx, by) && by > y0, high = !low && near_(ax, ay) && ay >= y0 - p(4) && c0() >= left;
            if (low || high) {
                int a = r0(), b = c0(), d = r1(), e = c1();
                r = low ? a : d, c = low ? b : e, r2 = low ? d : a, c2 = low ? e : b;
                drag = Selecting;
            }
        }
        if (drag == Idle && mx >= sx - u(fingers ? 14 : 4) && my >= sy && my < sy + sl) drag = ScrollV, grab = my - sy;
        else if (drag == Idle && !editing) {
            int e = onEdge(mx, my), v = hitRow(my), k = hitCol(mx);
            if (e >= 0) drag = Sizing, dragCol = e, dragX = mx, dragW = colW(e);
            else if (fingers && my < y0 && mx > hw && cols && k >= c0() && k <= c1()) drag = SelCols;
            else if (fingers && mx < hw && my > y0 && rows && v >= r0() && v <= r1()) drag = SelRows;
            else if (int was = held; was >= 0 && (clicks = 1, pickChart(1)) && held != was) held = was, drag = Idle;
            else if (!fingers && was < 0 && onHandle(mx, my)) drag = Filling, fr = r1(), fc = c1();
        }
        grabbed = drag != Idle;
    }
    float base = 1;

    void act(Act a) {
        if (a != ToggleTheme && a != ZoomIn && a != ZoomOut && a != ZoomReset && a != Help && a != Settings) commit();
        Sheet &sh = B.sheets[B.cur];
        bool shape = (a >= RowAbove && a <= ColDelete);
        if (shape) { csv.finish(); if (filtered) { say("Clear the filter first"); return; } }
        int nr = r1() - r0() + 1, nc = c1() - c0() + 1;
        switch (a) {
        case New: if (!leave(New)) break; reap(true); blank(); reset(); say(""); break;
        case Open:
            if (!leave(Open)) break;
            reap(true);
#ifdef __EMSCRIPTEN__
            if (x.waiting()) openFile(x.file());
            else x.pick();
#else
            askFor(Open, folder());
#endif
            break;
        case Save:
            if (B.path.empty()) askFor(SaveAs, folder());
            else if (isOds(B.path) || (B.sheets.size() > 1 && !isXlsx(B.path))) {
                askFor(SaveAs, B.path.substr(0, B.path.rfind('.') > B.path.rfind('/') + 1 ? B.path.rfind('.') : string::npos) + ".xlsx");
                say(isOds(B.path) ? "Rulo opens .ods files but saves them as .xlsx" : "CSV keeps only one sheet. Save as .xlsx to keep them all");
            } else saveTo(B.path);
            break;
        case SaveAs: askFor(SaveAs, B.path.empty() ? folder() : B.path); break;
        case Quit: if (leave(Quit)) running = false; break;
        case Settings: settings = !settings; break;
        case Undo: case Redo:
            csv.finish();
            held = -1;
            if (!travel(a == Undo)) say(a == Undo ? "Nothing to undo" : "Nothing to redo");
            else if (auto &h = a == Undo ? B.redo : B.undo; !h.back().empty()) {
                auto &q = h.back()[0];
                if (q.sh != B.cur) go(q.sh);
                if (q.k == Step::Swap && !filtered) move(q.r, q.c);
            }
            title();
            break;
        case Cut: copy(true); break;
        case Copy: copy(false); break;
        case Paste:
            if (owner && !clip.empty() && !fingers) paste(vector(clip), true);
            else x.ask(now);
            break;
        case Clear: clear(); break;
        case BoldText: toggle(Bold); break;
        case ItalicText: toggle(Italic); break;
        case UnderlineText: toggle(Underline); break;
        case StrikeText: toggle(Strike); break;
        case FillColor: case TextColor: palette = a; break;
        case AlignLeft: align(Left); break;
        case AlignCenter: align(Center); break;
        case AlignRight: align(Right); break;
        case AsGeneral: case AsNumber: case AsMoney: case AsPercent: case AsDate: case AsDateTime: format(a - AsGeneral); break;
        case MoreDec: eachCell([](Cell &q) { if (!q.fmt) q.fmt = Number; else if (q.dec < 10) q.dec++; }); break;
        case LessDec: eachCell([](Cell &q) { if (!q.fmt) { q.fmt = Number; q.dec = 1; } else if (q.dec) q.dec--; }); break;
        case SortUp: case SortDown: sort(a == SortDown); break;
        case Filter: askFor(Filter); break;
        case Unfilter: filter(""); say(""); break;
        case Freeze: frozen() = !frozen(); top = 0; say(frozen() ? "First row stays visible and is skipped when sorting" : ""); break;
        case Find: askFor(Find, needle); break;
        case FindNext: search(); break;
        case Goto: askFor(Goto); break;
        case RowAbove: case RowBelow: if (nr < 100000) shift(B.cur, true, a == RowAbove ? r0() : r1() + 1, nr); title(); break;
        case RowDelete: shift(B.cur, true, r0(), -nr); move(r0(), c); title(); break;
        case ColLeft: case ColRight: if (nc < 1000) shift(B.cur, false, a == ColLeft ? c0() : c1() + 1, nc); title(); break;
        case ColDelete: shift(B.cur, false, c0(), -nc); move(r, c0()); title(); break;
        case FillDown: if (r1() > r0()) fill(r0(), c0(), r0(), c1(), std::min(r1(), std::max(rowCount() - 1, r0() + 1)), c1()); break;
        case AddSheet: go(addSheet("")); title(); break;
        case RenameSheet: askFor(RenameSheet, sh.name); break;
        case DeleteSheet:
            if (B.sheets.size() < 2) { say("A workbook needs at least one sheet"); break; }
            if (!confirm(DeleteSheet, "Delete this sheet?", "This can't be undone.")) break;
            reap(true);
            dropSheet(B.cur);
            clip.clear();
            go(0);
            title();
            break;
        case ToggleTheme: isDark = !isDark; t = isDark ? dark : light; keep(); break;
        case Help: help = !help; break;
        case SelectAll: r = c = 0; r2 = std::max(0, rowCount() - 1); c2 = std::max(0, colCount() - 1); break;
        case ZoomIn: setZoom(zoom + .1f); break;
        case ZoomOut: setZoom(zoom - .1f); break;
        case ZoomReset: setZoom(1); break;
        case MainMenu: menu = {{"Open", "Ctrl+O", Open}, {"Save", "Ctrl+S", Save}, {"Save as", "Ctrl+Shift+S", SaveAs}, {"-Find", "Ctrl+F", Find}, {frozen() ? "Unfreeze first row" : "Freeze first row", "", Freeze}, {"-Settings", "Ctrl+,", Settings}, {fingers ? "Gestures" : "Shortcuts", "F1", Help}, {"Assistant", "Ctrl+J", Assistant}}; menuPick = -1;
            if (fingers) { menu.insert(menu.begin(), {"New", "", New}); if (!needle.empty()) menu.insert(menu.begin() + 5, {"Find next", "", FindNext}); }
#ifdef __EMSCRIPTEN__
            if (known = x.recent(); !known.empty()) menu.insert(menu.begin() + 1 + fingers, {"Open recent", "", Recent});
#endif
            break;
#ifdef __EMSCRIPTEN__
        case Recent:
            menu.clear();
            for (auto &k : known) menu.push_back({k.name.c_str(), k.hint.c_str(), PickRecent});
            menu.push_back({"-Clear list", "", PickRecent});
            menuPick = -1;
            break;
        case PickRecent: x.recall(chosen < (int)known.size() ? known[chosen].id : ""); break;
        case Recover: x.recall(known[0].id); break;
#endif
        case FormatMenu: menu = {{"Automatic", "1234.5", AsGeneral}, {"Number", "1,234.50", AsNumber}, {"Currency", "$1,234.50", AsMoney}, {"Percent", "12.50%", AsPercent}, {"Date", "2026-12-28", AsDate}, {"-More decimals", "", MoreDec}, {"Fewer decimals", "", LessDec}}; menuPick = -1; break;
        case StyleMenu: menu = {{"Bold", "Ctrl+B", BoldText}, {"Italic", "Ctrl+I", ItalicText}, {"Underline", "Ctrl+U", UnderlineText}, {"Strikethrough", "", StrikeText}, {"-Left", "", AlignLeft}, {"Center", "", AlignCenter}, {"Right", "", AlignRight}}; menuPick = -1; break;
        case Assistant: chat = typing = !chat; typing = typing && !fingers; if (chat) reveal(r, c); break;
        case AgentMenu:
            menu = {
#ifndef __EMSCRIPTEN__
                {"Claude Code", "CLI", UseClaude}, {"Codex", "CLI", UseCodex},
#endif
                {"Anthropic API", "Key", UseAnthropic}, {"OpenAI API", "Key", UseOpenAI}, {"-Web search", agent.web ? "On" : "Off", WebSearch}};
            if (agent.api()) menu.insert(menu.end(), {{"-API key", "", ApiKey}, {"API address", "", Address}});
            menuPick = -1;
            break;
        case UseClaude: case UseCodex: case UseAnthropic: case UseOpenAI:
            if (agent.kind != a - UseClaude) { agent.reset(); agent.kind = a - UseClaude; agent.model.clear(); agent.url.clear(); keep(); }
            break;
        case ApiKey: askFor(ApiKey); break;
        case Model: askFor(Model, agent.model); break;
        case ModelMenu:
            models = agent.models();
            names.clear();
            for (auto &m : models) names.push_back(nice(m));
            menu = {{"Default", agent.model.empty() ? "In use" : "", PickModel}};
            for (size_t i = 0; i < models.size(); i++) menu.push_back({names[i].c_str(), models[i] == agent.model ? "In use" : "", PickModel});
            menu.push_back({"-Other...", !agent.model.empty() && std::find(models.begin(), models.end(), agent.model) == models.end() ? "In use" : "", Model});
            menuPick = -1;
            break;
        case EffortMenu:
            menu = {{"Default", agent.effort.empty() ? "In use" : "", PickEffort}};
            for (const char *e : {"Low", "Medium", "High", "Extra high", "Max"}) menu.push_back({e, agent.effort == efforts[menu.size()] ? "In use" : "", PickEffort});
            menuPick = -1;
            break;
        case PickModel: case PickEffort: {
            string s = a == PickEffort ? efforts[chosen] : chosen ? models[chosen - 1] : "";
            if (a == PickEffort) agent.effort = s;
            else { if (agent.kind == Agent::OpenAI && s != agent.model) agent.reset(); agent.model = s; }
            keep();
            break;
        }
        case WebSearch: agent.web = !agent.web; keep(); say(agent.web ? "The assistant can search the web. Its searches may include text from your cells" : ""); break;
        case Address: askFor(Address, agent.url); break;
        case NewChat: agent.reset(); chatScroll = 0; break;
        case BorderMenu: menu = {{"All", "", BorderAll}, {"Outside", "", BorderOut}, {"Top", "", BorderTop}, {"Bottom", "", BorderBottom}, {"-None", "", BorderNone}}; menuPick = -1; break;
        case BorderAll: case BorderOut: case BorderTop: case BorderBottom: case BorderNone: case MergeCells: case SplitCells: case AddChart: {
            csv.finish();
            Area z = area_();
            vector<Step> st;
            if (a == MergeCells || a == SplitCells) {
                if (filtered) { say("Clear the filter first"); break; }
                merge(st, z, a == MergeCells);
            } else if (a == AddChart) {
                Step k = kit(B.cur);
                Chart h = chartOf(clip_(z), -1);
                place(h, std::max(headW(), std::min(colX(std::max(left, z.c1 + 1)) + p(20), wide() - p(h.w + 40))), rowY(std::max(r0(), top)) + p(12));
                held = k.kit->charts.size();
                k.kit->charts.push_back(h);
                step(st, std::move(k));
            } else frame(st, z, a == BorderAll ? "all" : a == BorderOut ? "outside" : a == BorderTop ? "top" : a == BorderBottom ? "bottom" : "none", a == BorderNone ? 0 : 0x81000000);
            edit(std::move(st));
            if (a == MergeCells) move(r0(), c0());
            break;
        }
        case ChartColumn: case ChartBar: case ChartLine: case ChartPie: tune([&](Chart &h) { h.kind = a - ChartColumn; }); break;
        case ChartStack: tune([](Chart &h) { h.stacked = !h.stacked; }); break;
        case ChartTitle: if (chosen_()) askFor(ChartTitle, chosen_()->title); break;
        case ChartRange: if (chosen_()) askFor(ChartRange, reach(*chosen_())); break;
        case ChartDelete: if (chosen_()) { Step k = kit(B.cur); k.kit->charts.erase(k.kit->charts.begin() + held); held = -1; vector<Step> st; step(st, std::move(k)); edit(std::move(st)); } break;
        case Update: if (!install.pid) install.start({selfPath(), "--update"}); break;
        case EditCell: startEdit(); break;
        case Total: {
            csv.finish();
            vector<Step> st;
            bool alone = one();
            int from = alone ? r - numbersAbove() : r0(), b0 = alone ? c : c0(), b1 = alone ? c : c1(), row = alone ? r : std::max(r1(), from + 1), end = r1() + !alone;
            for (int k = b0; k <= b1; k++) if (row < MaxRows - 1 && full(row, k)) row++, k = b0 - 1;
            for (int k = b0; k <= b1; k++) put(st, B.cur, row, k, typed("=SUM(" + areaStr({B.cur, k, from, k, std::min(row, end) - 1}) + ")"));
            edit(std::move(st));
            move(row, b0);
            break;
        }
        case None: break;
        }
    }
    int numbersAbove() const {
        int n = 0;
        while (n < std::min(r, 5000) && full(r - n - 1, c) && cellValue(B.cur, r - n - 1, c).t == Num) n++;
        return n;
    }
    struct Key { const char *label; Act act; bool on = false; };
    vector<vector<Key>> deck() {
        if (const Chart *h = chosen_()) {
            vector<vector<Key>> v{{{"Columns", ChartColumn, h->kind == Chart::Column}, {"Bars", ChartBar, h->kind == Chart::Bar}, {"Lines", ChartLine, h->kind == Chart::Line}, {"Pie", ChartPie, h->kind == Chart::Pie}}, {{"Title", ChartTitle}, {"Data range", ChartRange}}, {{"Delete chart", ChartDelete}}};
            if (h->kind < Chart::Line && h->series.size() > 1) v[2].insert(v[2].begin(), {"Stacked", ChartStack, h->stacked});
            return v;
        }
        bool cols = r1() >= rowMax(), rows = c1() >= MaxCols - 1, alone = one(), ready = owner && !clip.empty();
        const Cell *q = cell(r, c);
        int look = q ? q->style : 0;
        vector<vector<Key>> v;
        if (alone && !full(r, c)) v.push_back({{"Type", EditCell}, {"Paste", Paste, ready}});
        else {
            v.push_back({{"Cut", Cut}, {"Copy", Copy}, {"Paste", Paste, ready}, {"Clear", Clear}});
            if (alone) v.push_back({{"Edit cell", EditCell}});
        }
        if (cols && !rows) v.push_back({{"Sort A to Z", SortUp}, {"Sort Z to A", SortDown}}), v.push_back({{"Insert left", ColLeft}, {"Insert right", ColRight}});
        if (rows && !cols) v.push_back({{"Insert above", RowAbove}, {"Insert below", RowBelow}});
        if (filtered) v.push_back({{"Clear filter", Unfilter}});
        else if (cols && !rows) v.push_back({{"Filter", Filter}});
        if (!cols && !rows && !filtered) {
            if (alone ? !full(r, c) && numbersAbove() > 1 : sumText.starts_with("Sum")) v.push_back({{alone ? "Sum above" : "Sum", Total}});
            if (!alone && sumText.starts_with("Sum")) v.back().push_back({"Insert chart", AddChart});
        }
        if (!cols && !rows && r1() > r0() && !alone) v.push_back({{"Fill down", FillDown}, {"Merge cells", MergeCells}});
        else if (!cols && !rows && !alone) v.push_back({{"Merge cells", MergeCells}});
        else if (alone && r0() + c0() != r1() + c1()) v.push_back({{"Split cells", SplitCells}});
        v.push_back({{"Bold", BoldText, !!(look & Bold)}, {"Italic", ItalicText, !!(look & Italic)}, {"Underline", UnderlineText, !!(look & Underline)}, {"Strike", StrikeText, !!(look & Strike)}, {"", AlignLeft, !!(look & Left)}, {"", AlignCenter, !!(look & Center)}, {"", AlignRight, !!(look & Right)}});
        v.push_back({{"Fill color", FillColor}, {"Text color", TextColor}});
        v.push_back({{"Borders", BorderMenu}, {"Number format", FormatMenu}});
        if (cols && !rows) v.push_back({{"Delete column", ColDelete}});
        if (rows && !cols) v.push_back({{"Delete row", RowDelete}});
        return v;
    }
    int fabX() const { return wide() - u(64); }
    int fabY() const { return footY() - u(62); }
    bool fab() const { return fingers && !editing && !keys && !prompt && !asking && !settings && !help && !palette && menu.empty() && side() != x.w; }
    Area deckBox(int n) const {
        int h = n * p(44) + p(12), w = std::min(p(310), wide() - u(24)), room = fabY() - u(10);
        if (h <= room - p(8)) return {0, wide() - w - u(12), room - h, w, h};
        h = std::min(h, x.h - p(12));
        w = std::min(w, fabX() - u(16));
        return {0, fabX() - w - u(8), x.h - h - p(6), w, h};
    }
    void openDeck() {
        Area box = deckBox(deck().size());
        int y0 = gridY() + headH() + frozen() * rowH(), over_ = held >= 0 || r1() >= rowMax() || r0() < frozen() ? 0 : std::min(rowY(r1()) + rowH() + u(12) - box.r0, rowY(r0()) - y0 - u(8));
        if (over_ > 0) grabbed = false, pan(0, over_);
        smart = true;
    }
    void drawFab() {
        int ax = fabX(), ay = fabY(), d = u(50);
        float cx = ax + d / 2.f, cy = ay + d / 2.f, k = scale, w = 2 * scale;
        for (int j = ay - p(6); j < std::min(x.h, ay + d + p(12)); j++) for (int i = ax - p(9); i < std::min(x.w, ax + d + p(9)); i++) {
            float q = hypotf(i - cx, j - cy - 3 * k) - d / 2.f;
            if (q > -4 * k && q < 8 * k) dot(i, j, t.shadow, (isDark ? 80 : 32) * std::min(1.f, 1 - q / (8 * k)));
        }
        round(ax, ay, d, d, d, t.accent);
        auto line_ = [&](float a, float b, float e, float f) { stroke(cx + a * k, cy + b * k, cx + e * k, cy + f * k, w, t.bg); };
        bool cols = r1() >= rowMax(), rows = c1() >= MaxCols - 1;
        if (smart) line_(-6, -6, 6, 6), line_(6, -6, -6, 6);
        else if (held >= 0) line_(-6, 7, -6, 0), line_(0, 7, 0, -7), line_(6, 7, 6, -3);
        else if (cols != rows) line_(-8, -6, 8, -6), line_(-8, 0, 4, 0), line_(-8, 6, 0, 6);
        else if (!one()) line_(6, -7, -6, -7), line_(-6, -7, 1, 0), line_(1, 0, -6, 7), line_(-6, 7, 6, 7);
        else if (full(r, c)) line_(-7, 7, -6, 2), line_(-7, 7, -2, 6), line_(-6, 2, 3, -7), line_(-2, 6, 7, -3), line_(3, -7, 7, -3);
        else line_(-8, 0, 8, 0), line_(0, -8, 0, 8);
    }
    void drawDeck() {
        auto rows = deck();
        Area box = deckBox(rows.size());
        int ax = box.c0, ay = box.r0, w = box.c1, h = box.r1, rh = (h - p(12)) / rows.size();
        popup(ax, ay, w, h);
        for (size_t i = 0; i < rows.size(); i++) for (size_t j = 0, n = rows[i].size(); j < n; j++) {
            Key &q = rows[i][j];
            int bx = ax + p(6) + (w - p(12)) * j / n, bw = (w - p(12)) / n, by = ay + p(6) + i * rh;
            bool style = q.act == BoldText || q.act == ItalicText || q.act == UnderlineText || q.act == StrikeText, side_ = q.act == AlignLeft || q.act == AlignCenter || q.act == AlignRight;
            round(bx + p(2), by + p(2), bw - p(4), rh - p(4), p(8), q.on ? t.accent : t.hover);
            u32 col = q.on ? t.bg : q.act == ChartDelete || q.act == ColDelete || q.act == RowDelete ? 0xe0565b : t.text;
            if (side_) for (int l = 0; l < 3; l++) {
                int len = p(l == 1 ? 8 : 14), lx = bx + bw / 2 - p(7) + (q.act == AlignLeft ? 0 : (p(14) - len) / (q.act == AlignCenter ? 2 : 1));
                round(lx, by + rh / 2 - p(6) + l * p(5), len, std::max(2, p(2)), p(1), col);
            } else {
                string label(q.label, style ? 1 : strlen(q.label));
                int look = q.act == BoldText ? Bold : q.act == ItalicText ? Italic : q.act == UnderlineText ? Underline : q.act == StrikeText ? Strike : 0;
                text(bx + (bw - textW(label, look)) / 2, midY(by, rh), label, col, bx, bx + bw, look);
            }
            if (!hit(bx, by, bw, rh)) continue;
            again = true;
            if (!style && !side_ && !(q.act >= ChartColumn && q.act <= ChartStack)) smart = false;
            fromDeck = true;
            act(q.act);
            menuX = x.w, menuY = footY() - u(12) - (palette ? paletteH() : menuH());
            if (!menu.empty() || palette) menuX = wide() - u(12) - (palette ? paletteW() : menuW());
            return;
        }
        if (clickX >= 0) { if (!hit(ax, ay, w, h)) smart = false; clickX = clickY = -1; again = true; }
    }
    static string config() { return configDir() + "/settings"; }
    void keep() {
        string d = config();
        mkdir(d.substr(0, d.rfind('/')).c_str(), 0755);
        writeFile(d, {string("theme ") + (isDark ? "dark" : "light") + "\nautosave " + std::to_string(autosave) + "\nzoom " + general(zoom, 3) + "\ngrid " + std::to_string(gridLines) + "\nheader " + std::to_string(header) + "\nupdates " + std::to_string(updates) + "\nagent " + std::to_string(agent.kind) + "\nmodel " + agent.model + "\neffort " + agent.effort + "\nweb " + std::to_string(agent.web) + "\naddress " + agent.url + "\n"});
    }

    string token(size_t &at) const {
        at = line.b;
        while (at && word(line.s[at - 1])) at--;
        return at && alpha(line.s[at]) ? upper(line.s.substr(at, line.b - at)) : "";
    }
    vector<const Fn *> matches() const {
        vector<const Fn *> v;
        size_t at;
        if (!editing || picking || line.s[0] != '=' || line.a != line.b) return v;
        string k = token(at);
        if (k.empty()) return v;
        for (auto &f : fns) if (string_view(f.name).starts_with(k) && v.size() < (fingers ? 4 : 8)) v.push_back(&f);
        return v;
    }
    const Fn *enclosing() const {
        int d = 0;
        for (size_t i = std::min(line.b, line.s.size()); i-- > 1;) {
            if (line.s[i] == ')') d++;
            if (line.s[i] != '(' || d-- > 0) continue;
            size_t k = i;
            while (k && word(line.s[k - 1])) k--;
            return findFn(upper(line.s.substr(k, i - k)));
        }
        return nullptr;
    }
    void complete(const Fn *f) { size_t at; token(at); line.a = at; line.insert(string(f->name) + "("); pickItem = -1; }
    bool canPick() const { return editing && line.s[0] == '=' && (picking || (line.b && strchr("=(,;+-*/^&<>:", line.s[line.b - 1]))); }
    void pickRef(int v, int k, bool extend) {
        if (!picking) { pickAt = line.lo(); pickEnd = line.hi(); picking = true; }
        if (!extend) pr = v, pc = k;
        pr2 = v, pc2 = k;
        string s = refStr({std::min(pc, pc2), rowAt(std::min(pr, pr2))});
        if (pr != pr2 || pc != pc2) s += ":" + refStr({std::max(pc, pc2), rowAt(std::max(pr, pr2))});
        line.a = pickAt, line.b = pickEnd;
        line.insert(s);
        pickEnd = line.b;
        reveal(v, k);
    }

    void popup(int ax, int ay, int w, int h) {
        hidden0 = ay, hidden1 = ay + h;
        for (int i = p(10); i > 0; i -= std::max(1, p(2))) round(ax - i, ay - i + p(4), w + 2 * i, h + 2 * i, p(10) + i, t.shadow, isDark ? 22 : 6);
        hidden0 = hidden1 = 0;
        round(ax, ay, w, h, p(10), t.panel);
        if (isDark) round(ax, ay, w, h, p(10), t.edge, 255, 1);
    }
    void field(const Line &l, int ax, int ay, int w, int h, bool focus) {
        int caret = textW(string_view(l.s).substr(0, l.b)), off = std::max(0, caret - w + p(8)), ty = midY(ay, h);
        if (focus && l.a != l.b) { int s = textW(string_view(l.s).substr(0, l.lo())), e = textW(string_view(l.s).substr(0, l.hi())); rect(std::max(ax, ax + s - off), ay + h / 2 - p(10), std::min(w, e - s), p(20), isDark ? 0x2c4f47 : 0xcdeae4); }
        text(ax - off, ty, l.s, t.text, ax, ax + w);
        if (focus) rect(ax + caret - off, ay + h / 2 - p(8), std::max(1, p(1)), p(16), t.accent);
        if (focus && hit(ax, ay, w, h)) { size_t i = 0; auto &m = const_cast<Line &>(l); while (i < l.s.size() && ax - off + textW(string_view(l.s).substr(0, l.right(i))) - p(3) < mx) i = l.right(i); m.b = i; m.a = clicks > 1 ? 0 : i; if (clicks > 1) m.b = l.s.size(); picking = false; }
    }

    std::unordered_map<u64, Dress> worn;
    u64 wornAt = 0;
    int wornSheet = -1;
    Dress face(int v, int k) {
        const Cell *q = cell(v, k);
        Dress d;
        if (q) d = {B.looks[q->look], u8(q->style)};
        int row = rowAt(v);
        if (B.sheets[B.cur].rules.empty() || row < 0) return d;
        if (wornAt != B.clock || wornSheet != B.cur || worn.size() > 50000) { worn.clear(); wornAt = B.clock; wornSheet = B.cur; }
        auto [it, fresh] = worn.insert({u64(row) << 16 | k, d});
        if (fresh) it->second = conditional(B.cur, row, k, d);
        return it->second;
    }
    Look shade(Look l) const {
        if (isDark && (l.fill & 0xffffff) == 0xffffff) l.fill = 0;
        if (l.fill && !l.ink) l.ink = bright(l.fill) > 140 ? 0x1c2625 : 0xffffff;
        else if (!l.fill && l.ink && abs(bright(l.ink) - bright(t.bg)) < 70) l.ink = mix(l.ink & 0xffffff, t.text, .55f);
        l.ink &= 0xffffff;
        return l;
    }
    void drawCell(int v, int k, int ax, int ay, int w, int h, bool solo = false) {
        const Cell *q = cell(v, k);
        if (!q || !q->len) return;
        Dress wear = face(v, k);
        Look look = shade(wear.look);
        int style = wear.style;
        int row = rowAt(v), end = ax + w - p(6);
        Value val = cellValue(B.cur, row, k);
        string s = display(B.cur, row, k);
        if (s.size() > 2000) s.resize(offset(s, 1000));
        int tw = textW(s, style);
        if (val.t == Num && tw > w - p(10)) {
            if (!q->fmt && !val.fmt) for (int d = 10; d > 2 && tw > w - p(10); d--) tw = textW(s = localize(general(val.n, d)));
            if (tw > w - p(10)) tw = textW(s = string(std::max(1, (w - p(10)) / std::max(1, textW("#"))), '#'));
        }
        bool right = style & Right || (!(style & (Left | Center)) && val.t == Num), center = style & Center || (!(style & (Left | Right)) && (val.t == Bool || val.t == Err));
        int at = right ? end - tw : center ? ax + (w - tw) / 2 : ax + p(6);
        if (!right && !center && !solo && tw > w - p(12)) for (int n = k + 1; end < at + tw && end < x.w && n < MaxCols && !full(v, n) && !(editing && v == r && n == c); n++) end += colW(n);
        text(at, midY(ay, h), s, look.ink ? look.ink : val.t == Err ? 0xe0565b : t.text, std::max(ax + 1, headW()), end, style);
    }
    void edgeLine(int ax, int ay, int len, bool flat, u32 e) {
        int kind = e >> 24 & 15, w = kind == 5 ? p(3) : kind == 2 || kind == 8 || kind == 10 || kind > 11 ? p(2) : std::max(1, p(1));
        u32 col = e >> 31 || abs(bright(e & 0xffffff) - bright(t.bg)) < 40 ? t.text : e & 0xffffff;
        int on = kind == 4 || kind == 7 ? w : p(4), gap = kind == 1 || kind == 2 || kind == 5 || kind == 6 ? 0 : kind == 4 || kind == 7 ? w + 1 : p(3);
        if (!gap) on = len;
        for (int side : {-1, 1}) {
            int off = kind == 6 ? side * w : (1 - w) / 2;
            for (int i = 0; i < len; i += on + gap) rect(flat ? ax + i : ax + off, flat ? ay + off : ay + i, flat ? std::min(on, len - i) : w, flat ? w : std::min(on, len - i), col);
            if (kind != 6) break;
        }
    }

    struct Shot { string key; vector<u32> px; int w = 0, h = 0, l = 0, r = 0, t = 0, b = 0, n = 0; bool flat = false; };
    vector<Shot> shots;
    int held = -1;
    Chart dragged;
    Chart *chosen_() { auto &h = B.sheets[B.cur].charts; return held >= 0 && held < (int)h.size() ? &h[held] : nullptr; }
    template <class F> void tune(F f) {
        if (!chosen_()) return;
        Step k = kit(B.cur);
        f(k.kit->charts[held]);
        vector<Step> st;
        step(st, std::move(k));
        edit(std::move(st));
    }
    Area area_() const { return {B.cur, c0(), std::max(0, rowAt(r0())), c1() < MaxCols - 1 ? c1() : std::max(colCount() - 1, c0()), std::max(0, rowAt(r1() < rowMax() ? r1() : std::max(rowCount() - 1, r0())))}; }
    static Area clip_(Area a) { Area z = ::clip(a); z.r1 = std::max(z.r1, z.r0), z.c1 = std::min(z.c1, std::max(z.c0, usedCols(z.sh) - 1)); return z; }
    static string reach(const Chart &h) {
        Area z{-1};
        for (auto &s : h.series) for (const Area *a : {&s.title, &s.cat, &s.val}) if (a->sh >= 0 && (z.sh < 0 || z.sh == a->sh)) z = z.sh < 0 ? *a : Area{z.sh, std::min(z.c0, a->c0), std::min(z.r0, a->r0), std::max(z.c1, a->c1), std::max(z.r1, a->r1)};
        return z.sh < 0 ? "" : (z.sh == B.cur ? "" : quoteSheet(B.sheets[z.sh].name) + "!") + areaStr(z);
    }
    int under() const { return gridY() + headH() + (top ? frozen() * rowH() : 0); }
    std::pair<int, int> corner(const Chart &h) const {
        i64 ax = headW() - ox + g(h.dx);
        if (h.c >= left) ax = colX(h.c) + g(h.dx);
        else for (int k = left; k-- > h.c && ax > -p(8000);) ax -= colW(k);
        return {ax, std::clamp(gridY() + headH() + i64(h.r - top) * rowH() - oy + g(h.dy), -i64(1000000), i64(1000000))};
    }
    void place(Chart &h, int ax, int ay) {
        int y0 = gridY() + headH();
        if (!left) ax = std::max(ax, headW());
        if (!top) ay = std::max(ay, y0);
        h.c = ax < headW() ? left : hitCol(ax);
        h.dx = (ax - colX(h.c)) / gs;
        ay += oy;
        h.r = top + std::max(0, ay - y0) / rowH();
        h.dy = (ay - y0 - (h.r - top) * rowH()) / gs;
    }
    bool pickChart(int b) {
        auto &list = B.sheets[B.cur].charts;
        for (int i = list.size(); i-- > 0;) {
            auto [ax, ay] = corner(list[i]);
            int w = g(list[i].w), h = g(list[i].h), k = fingers ? u(28) : p(16);
            if (my < under() || mx < headW() || !over(ax, ay, w, h)) continue;
            held = i;
            if (b == 3 && fingers) openDeck();
            else if (b == 3) {
                Chart &q = list[i];
                auto on = [&](int n) { return q.kind == n ? "In use" : ""; };
                menu = {{"Columns", on(Chart::Column), ChartColumn}, {"Bars", on(Chart::Bar), ChartBar}, {"Lines", on(Chart::Line), ChartLine}, {"Pie", on(Chart::Pie), ChartPie}, {"-Title", "", ChartTitle}, {"Data range", "", ChartRange}, {"-Delete", "Del", ChartDelete}};
                if (q.kind < Chart::Line && q.series.size() > 1) menu.insert(menu.begin() + 4, {"-Stacked", q.stacked ? "On" : "Off", ChartStack});
                menuX = mx, menuY = my, menuPick = -1;
            } else if (clicks > 1) act(ChartTitle);
            else {
                drag = mx > ax + w - k && my > ay + h - k ? Stretching : Moving;
                dragX = drag == Moving ? mx - ax : ax + w - mx, dragW = drag == Moving ? my - ay : ay + h - my;
                dragged = list[i];
            }
            return true;
        }
        return false;
    }
    static std::pair<int, int> spotOf(const Area &a, int i) { return a.r1 > a.r0 || a.c0 == a.c1 ? std::pair{a.r0 + i, a.c0} : std::pair{a.r0, a.c0 + i}; }
    static int length(const Area &a) { Area z = ::clip(a); return z.r1 < z.r0 ? 0 : a.r1 > a.r0 || a.c0 == a.c1 ? z.r1 - z.r0 + 1 : a.c1 - a.c0 + 1; }
    static double valueAt(const Area &a, int i) {
        auto [row, k] = spotOf(a, i);
        const Cell *q = find(a.sh, row, k);
        double d;
        u8 f;
        if (!q || q->kind == Text) return NAN;
        if (q->kind == Raw) return toNum(q->text(), d, f) ? d : NAN;
        Value v = cellValue(a.sh, row, k);
        return v.t == Num ? v.n : NAN;
    }
    static string labelAt(const Chart &h, int i) {
        if (h.series.empty() || h.series[0].cat.sh < 0) return std::to_string(i + 1);
        auto [row, k] = spotOf(h.series[0].cat, i);
        string s = display(h.series[0].cat.sh, row, k);
        return s.size() > 60 ? s.substr(0, offset(s, 40)) : s;
    }
    static string nameOf(const Series &s, int i) { string n = s.title.sh >= 0 ? display(s.title.sh, s.title.r0, s.title.c0) : s.name; return n.empty() ? "Series " + std::to_string(i + 1) : n.size() > 60 ? n.substr(0, offset(n, 40)) : n; }
    u32 hue(int i) const {
        static const u32 hues[2][6] = {{0x00897b, 0xeb6834, 0x2a78d6, 0xd99a00, 0xc2458f, 0x6a4fc4}, {0x2fb596, 0xe06a3a, 0x4a8fe0, 0xc08a10, 0xd0609f, 0x8b74e0}};
        return hues[isDark][i % 6];
    }
    void plot(Shot &s, const Chart &h) {
        std::swap(px, s.px);
        int W = std::exchange(x.w, s.w), H = std::exchange(x.h, s.h), lh = p(18);
        u32 paper = isDark ? t.panel : t.bg;
        px.assign(size_t(x.w) * x.h, t.bg);
        round(0, 0, x.w, x.h, p(10), paper);
        round(0, 0, x.w, x.h, p(10), t.edge, 255, 1);
        paintChart(s, h, lh, paper);
        x.w = W, x.h = H;
        std::swap(px, s.px);
    }
    void paintChart(Shot &s, const Chart &h, int lh, u32 paper) {
        struct Run { const Series *s; vector<double> v; u32 col; };
        vector<Run> runs;
        int n = 0, y = p(14), W = x.w, H = x.h;
        for (auto &q : h.series) if (q.val.sh >= 0 && runs.size() < 60) {
            Run z{&q, vector<double>(length(q.val)), q.color ? q.color & 0xffffff : hue(runs.size())};
            for (size_t i = 0; i < z.v.size(); i++) z.v[i] = valueAt(q.val, i);
            n = std::max(n, (int)z.v.size());
            runs.push_back(std::move(z));
            if (h.kind == Chart::Pie) break;
        }
        int m = runs.size();
        string title = !h.title.empty() ? h.title : m == 1 && (runs[0].s->title.sh >= 0 || !runs[0].s->name.empty()) ? nameOf(*runs[0].s, 0) : "";
        if (!title.empty()) { text(p(18), y, title, t.text, 0, W - p(14), Bold); y += p(26); }
        double lo = INFINITY, hi = -INFINITY;
        for (int i = 0; i < n; i++) {
            double up_ = 0, low = 0;
            for (auto &z : runs) if (i < (int)z.v.size() && std::isfinite(z.v[i])) {
                double v = z.v[i];
                (v < 0 ? low : up_) += v;
                if (!h.stacked) lo = std::min(lo, v), hi = std::max(hi, v);
            }
            if (h.stacked) lo = std::min(lo, low), hi = std::max(hi, up_);
        }
        if (!std::isfinite(hi - lo)) { const char *none = "No numbers in these cells"; text((W - textW(none)) / 2, H / 2 - p(8), none, t.muted); return; }
        if (h.kind == Chart::Pie) {
            vector<std::pair<double, int>> parts;
            double sum = 0, at = 0;
            for (int i = 0; i < n; i++) if (runs[0].v[i] > 0) parts.push_back({runs[0].v[i], i}), sum += runs[0].v[i];
            if (parts.size() > 6) {
                std::stable_sort(parts.begin(), parts.end(), [](auto &a, auto &b) { return a.first > b.first; });
                for (size_t i = 6; i < parts.size(); i++) parts[5].first += parts[i].first;
                parts[5].second = -1;
                parts.resize(6);
            }
            int size = std::max(p(20), std::min(H - y - p(18), W / 2 - p(20))), ox = p(20), oy = y + (H - y - p(14) - size) / 2, ly = oy + size / 2 - (int)parts.size() * p(12);
            vector<double> ends;
            for (auto &q : parts) ends.push_back(at += q.first / sum);
            for (int j = 0; j < size; j++) for (int i = 0; i < size; i++) {
                float dx = i + .5f - size / 2.f, dy = j + .5f - size / 2.f, a = std::clamp(size / 2.f - hypotf(dx, dy) + .5f, 0.f, 1.f);
                if (a <= 0 || ends.empty()) continue;
                double turn = atan2(dx, -dy) / 6.283185307179586;
                size_t k = std::lower_bound(ends.begin(), ends.end(), turn < 0 ? turn + 1 : turn) - ends.begin();
                k = std::min(k, ends.size() - 1);
                dot(ox + i, oy + j, parts[k].second < 0 ? t.muted : hue(k), 255 * a);
            }
            for (size_t i = 0; i < ends.size() && ends.size() > 1; i++) { double a = ends[i] * 6.283185307179586; stroke(ox + size / 2.f, oy + size / 2.f, ox + size / 2.f + sin(a) * size / 2, oy + size / 2.f - cos(a) * size / 2, 2 * scale, paper); }
            for (size_t i = 0; i < parts.size(); i++, ly += p(24)) {
                string share = localize(general(std::round(parts[i].first / sum * 1000) / 10)) + "%";
                int lx = ox + size + p(24), ex = W - p(18) - textW(share);
                round(lx, ly + p(4), p(10), p(10), p(3), parts[i].second < 0 ? t.muted : hue(i));
                text(lx + p(18), ly, parts[i].second < 0 ? "Other" : labelAt(h, parts[i].second), t.text, 0, ex - p(8));
                text(ex, ly, share, t.muted);
            }
            return;
        }
        if (m > 1) {
            int ax = p(18);
            for (int j = 0; j < m; j++) {
                string name = nameOf(*runs[j].s, j);
                int w = textW(name) + p(34);
                if (ax + w > W - p(20)) { text(ax, y, "+" + std::to_string(m - j), t.muted); break; }
                round(ax, y + p(4), p(10), p(10), p(3), runs[j].col);
                text(ax + p(16), y, name, t.muted);
                ax += w;
            }
            y += p(26);
        }
        bool line = h.kind == Chart::Line, flat = h.kind == Chart::Bar;
        if (!line || hi - lo > fabs(hi) / 6 || lo < 0) lo = std::min(lo, 0.), hi = std::max(hi, 0.);
        if (hi <= lo) hi = lo + std::max(1., fabs(lo) * .1);
        double raw = (hi - lo) / 4, mag = pow(10, floor(log10(raw))), f = raw / mag, gap = (f <= 1 ? 1 : f <= 2 ? 2 : f <= 5 ? 5 : 10) * mag;
        lo = floor(lo / gap + 1e-9) * gap, hi = ceil(hi / gap - 1e-9) * gap;
        auto [row, k] = spotOf(runs[0].s->val, 0);
        const Cell *first = find(runs[0].s->val.sh, row, k);
        u8 fmt = first && first->fmt ? first->fmt : cellValue(runs[0].s->val.sh, row, k).fmt;
        double big = std::max(fabs(lo), fabs(hi)), unit = fmt >= Percent || big < 1e7 ? 1 : big < 1e10 ? 1e6 : 1e9;
        int dec = std::clamp(-int(floor(log10(gap / unit * (fmt == Percent ? 100 : 1)) + 1e-9)), 0, 8), ticks = std::min(12, int(lround((hi - lo) / gap))), tw = 0, cw = 0;
        vector<string> marks;
        for (int i = 0; i <= ticks; i++) { double v = lo + gap * i; marks.push_back(show(num(fabs(v) < gap / 1e6 ? 0 : v / unit), fmt ? fmt : Number, dec) + (unit > 1e6 ? "B" : unit > 1 ? "M" : "")); tw = std::max(tw, textW(marks.back())); }
        for (int i = 0; i < std::min(n, 100); i++) cw = std::max(cw, textW(labelAt(h, i64(n - 1) * i / std::max(1, std::min(n, 100) - 1))));
        cw = std::min(cw, W / 3);
        s.l = p(18) + (flat ? cw : tw) + p(8), s.r = W - p(20), s.t = y + p(6), s.b = H - p(16) - lh, s.n = n, s.flat = flat;
        if (s.r - s.l < p(20) || s.b - s.t < p(20)) { s.n = 0; return; }
        int size = flat ? s.b - s.t : s.r - s.l, most = line ? size : std::max(1, size / std::max(3, p(3) * (h.stacked ? 1 : m))), g = (n + most - 1) / most, q = (n + g - 1) / g;
        double slot = double(size) / std::max(q, 1);
        auto to = [&](double v) { double u = std::clamp((v - lo) / (hi - lo), 0., 1.); return flat ? s.l + u * (s.r - s.l) : s.b - u * (s.b - s.t); };
        for (int i = 0; i <= ticks; i++) {
            double v = lo + gap * i;
            int at = std::min<int>(to(v), flat ? s.r : s.b), w = textW(marks[i]);
            u32 col = fabs(v) < gap / 1e6 ? t.muted : t.edge;
            if (flat) rect(at, s.t, 1, s.b - s.t, col), text(std::min(at - w / 2, W - w - p(6)), s.b + p(6), marks[i], t.muted);
            else rect(s.l, at, s.r - s.l, 1, col), text(s.l - p(8) - w, at - lh / 2, marks[i], t.muted);
        }
        int every = std::max(1, int(ceil((flat ? lh : cw + p(12)) / slot)));
        for (int i = 0; i < q; i += every) {
            string name = labelAt(h, i * g);
            int w = std::min(textW(name), cw), mid = (flat ? s.t : s.l) + slot * (i + .5);
            if (flat) text(s.l - p(8) - w, mid - lh / 2, name, t.muted, 0, s.l - p(6));
            else text(std::clamp(mid - w / 2, p(4), std::max(p(4), W - w - p(4))), s.b + p(6), name, t.muted);
        }
        vector<double> plus(q), minus(q);
        for (int j = 0; j < m; j++) {
            auto &v = runs[j].v;
            float bx = 0, by = 0;
            bool drawn = false;
            for (int i = 0; i < q; i++) {
                double a = NAN, b = NAN;
                for (int e = i * g; e < std::min<int>(v.size(), (i + 1) * g); e++) if (std::isfinite(v[e])) a = std::isnan(a) ? v[e] : std::min(a, v[e]), b = std::isnan(b) ? v[e] : std::max(b, v[e]);
                if (std::isnan(a)) { drawn = false; continue; }
                if (line) {
                    float cx = s.l + slot * (i + .5), cy = to((a + b) / 2);
                    if (g > 1) rect(cx, to(b) - p(1), std::max(1, p(1)), to(a) - to(b) + p(2), runs[j].col);
                    if (drawn) stroke(bx, by, cx, cy, 2 * scale, runs[j].col);
                    else if (g == 1) round(cx - p(2), cy - p(2), p(5), p(5), p(3), runs[j].col);
                    bx = cx, by = cy, drawn = true;
                    continue;
                }
                double top_ = fabs(a) > fabs(b) ? a : b, from = 0;
                if (h.stacked) { double &base = top_ < 0 ? minus[i] : plus[i]; from = base, base += top_, top_ = base; }
                double wide_ = std::max(1., slot * .72 / (h.stacked ? 1 : m)), at = (flat ? s.t : s.l) + slot * i + slot * .14 + (h.stacked ? 0 : wide_ * j);
                int e0 = lround(std::min(to(from), to(top_))), e1 = lround(std::max(to(from), to(top_))), c0_ = lround(at), thick = std::max(1, int(lround(at + wide_)) - c0_ - (wide_ > p(5))), rad = !h.stacked && thick > p(5) ? p(3) : 0;
                if (h.stacked && from && e1 - e0 > 2) flat ? e0++ : e1--;
                if (e1 <= e0) e1 = e0 + 1;
                flat ? round(e0, c0_, e1 - e0, thick, rad, runs[j].col) : round(c0_, e0, thick, e1 - e0, rad, runs[j].col);
                if (rad && e1 - e0 > rad) { bool low = (top_ >= 0) == flat; int z = low ? e0 : e1 - rad; flat ? rect(z, c0_, rad, thick, runs[j].col) : rect(c0_, z, thick, rad, runs[j].col); }
            }
        }
    }
    void drawCharts() {
        auto &list = B.sheets[B.cur].charts;
        shots.resize(list.size());
        int hw = headW(), y0 = under(), fy = footY(), tip = -1;
        auto put_ = [&](int ax, int ay, int w, int h, u32 col) { int a = std::max(ax, hw), b = std::max(ay, y0); rect(a, b, std::min(ax + w, wide()) - a, std::min(ay + h, fy) - b, col); };
        for (int i = 0; i < (int)list.size(); i++) {
            const Chart &h = list[i];
            auto [ax, ay] = corner(h);
            int w = g(h.w), hh = g(h.h);
            if (ax >= wide() || ay >= fy || ax + w <= hw || ay + hh <= y0) continue;
            string key = h.title;
            auto add = [&](u64 v) { key.append((char *)&v, sizeof v); };
            for (u64 v : {u64(h.kind) << 1 | h.stacked, u64(w) << 32 | hh, u64(fontSize * 64) << 1 | isDark, B.base, u64(csv.buf ? csv.at : 0)}) add(v);
            for (auto &s : h.series) {
                key += s.name;
                add(s.color);
                for (const Area *a : {&s.title, &s.cat, &s.val}) {
                    key.append((char *)a, sizeof *a);
                    if (a->sh < 0 || a->sh >= (int)B.sheets.size()) continue;
                    u64 last = 0;
                    auto &mod = B.sheets[a->sh].mod;
                    for (int c = a->c0; c <= a->c1 && c < (int)mod.size(); c++) last = std::max(last, mod[c]);
                    add(last);
                }
            }
            Shot &s = shots[i];
            if (s.key != key) { s = {std::move(key), {}, w, hh}; plot(s, h); }
            for (int j = std::max(0, y0 - ay); j < std::min(hh, fy - ay); j++) { int from = std::max(0, hw - ax), to = std::min(w, wide() - ax); if (to > from) memcpy(&px[size_t(ay + j) * x.w + ax + from], &s.px[size_t(j) * w + from], (to - from) * 4); }
            if (i == held) {
                int k = p(2);
                put_(ax, ay, w, k, t.accent), put_(ax, ay + hh - k, w, k, t.accent), put_(ax, ay, k, hh, t.accent), put_(ax + w - k, ay, k, hh, t.accent);
                put_(ax + w - p(10), ay + hh - p(10), p(10), p(10), t.accent);
            }
            if (!fromDeck && my > y0 && my < fy && mx > hw && mx < wide() && over(ax, ay, w, hh)) tip = s.n && mx - ax >= s.l && mx - ax < s.r && my - ay >= s.t && my - ay < s.b ? i : -1;
        }
        if (tip < 0 || drag != Idle || !menu.empty() || prompt || settings || asking || help || palette || smart) return;
        const Chart &h = list[tip];
        Shot &s = shots[tip];
        auto [ax, ay] = corner(h);
        int i = std::clamp(int(s.flat ? i64(my - ay - s.t) * s.n / (s.b - s.t) : i64(mx - ax - s.l) * s.n / (s.r - s.l)), 0, s.n - 1), w = 0, j = 0;
        vector<std::pair<string, string>> lines;
        for (auto &q : h.series) if (q.val.sh >= 0 && lines.size() < 8) { auto [row, k] = spotOf(q.val, i); lines.push_back({nameOf(q, j++), display(q.val.sh, row, k)}); w = std::max(w, textW(lines.back().first) + textW(lines.back().second)); }
        string head = labelAt(h, i);
        w = std::max(w + p(44), textW(head, Bold) + p(24));
        int th = p(34) + (int)lines.size() * p(20), tx = std::clamp(mx + p(14), 0, std::max(0, wide() - w - p(8))), ty = std::clamp(my + p(14), bar(), std::max(bar(), fy - th));
        popup(tx, ty, w, th);
        text(tx + p(12), ty + p(8), head, t.text, 0, 1 << 30, Bold);
        for (size_t k = 0; k < lines.size(); k++) text(tx + p(12), ty + p(28) + k * p(20), lines[k].first, t.muted), text(tx + w - p(12) - textW(lines[k].second), ty + p(28) + k * p(20), lines[k].second, t.text);
    }
    void grid() {
        int gy = gridY(), hw = headW(), hh = headH(), rh = rowH(), fy = footY(), n = (fy - gy - hh + rh - 1) / rh, y0 = gy + hh;
        top = std::clamp(top, 0, rowMax());
        rect(0, gy, x.w, fy - gy, t.bg);
        int right = hw;
        vector<int> xs{hw};
        for (int k = left; k < MaxCols && right < wide(); k++) xs.push_back(right += colW(k));
        auto box = [&](int a0, int b0, int a1, int b1, auto f) {
            int bx = b0 < left ? hw : b0 - left < (int)xs.size() ? xs[b0 - left] : wide(), ex = b1 < left ? hw : b1 + 1 - left < (int)xs.size() ? xs[b1 + 1 - left] : wide();
            int ay = fy, ey = y0;
            for (int i = 0; i < n; i++) { int v = lineRow(i); if (v >= a0 && v <= a1) ay = std::min(ay, y0 + i * rh), ey = std::max(ey, y0 + (i + 1) * rh); }
            if (ex > bx && ey > ay) f(bx, ay, ex - bx, ey - ay);
        };
        bool many = !one();
        Area me = span(r, c);
        box(r0(), c0(), r1(), c1(), [&](int a, int b, int w, int h) { if (many) rect(a, b, w, h, t.select); });
        box(me.r0, me.c0, me.r1, me.c1, [&](int a, int b, int w, int h) { rect(a, b, w, h, t.bg); });
        auto fills = [&] {
            if (B.looks.size() < 2 && B.sheets[B.cur].rules.empty()) return;
            for (int i = 0; i < n; i++) for (size_t j = 0; j + 1 < xs.size(); j++) {
                int v = lineRow(i), k = left + j;
                u32 f = shade(face(v, k).look).fill;
                if (!f) continue;
                bool on = v >= r0() && v <= r1() && k >= c0() && k <= c1() && many && !holds(me, v, k);
                rect(xs[j], y0 + i * rh, xs[j + 1] - xs[j], rh, on ? mix(f & 0xffffff, t.accent, .22f) : f & 0xffffff);
            }
        };
        for (size_t i = 1; gridLines && i < xs.size(); i++) rect(xs[i] - 1, y0, 1, fy - y0, t.line);
        for (int i = 1; i <= n; i++) if (gridLines || (frozen() && i == frozen())) rect(hw, y0 + i * rh - 1, wide() - hw, 1, frozen() && i == frozen() ? t.edge : t.line);
        fills();
        int cols = xs.size() - 1, last = lineRow(n - 1);
        vector<Area> joins;
        vector<u8> hid;
        for (auto &m : merged()) if (Area a = inView(m); a.r0 <= a.r1 && a.c1 >= left && a.c0 < left + cols && a.r0 <= last && (a.r1 >= top + frozen() || a.r0 < frozen())) joins.push_back(a);
        if (!joins.empty()) {
            hid.resize(size_t(n) * cols);
            for (auto &a : joins) for (int i = 0; i < n; i++) if (int v = lineRow(i); v >= a.r0 && v <= a.r1) for (int k = std::max(a.c0, left); k <= std::min(a.c1, left + cols - 1); k++) hid[size_t(i) * cols + k - left] = 1;
        }
        for (int i = 0; i < n; i++) {
            int v = lineRow(i);
            if (rowAt(v) < 0) { rect(hw, y0 + i * rh, wide() - hw, fy, t.bg); break; }
            for (size_t j = 0; j + 1 < xs.size(); j++) if (hid.empty() || !hid[i * cols + j]) drawCell(v, left + j, xs[j], y0 + i * rh, xs[j + 1] - xs[j], rh - 1);
        }
        for (auto &a : joins) box(a.r0, a.c0, a.r1, a.c1, [&](int bx, int by, int w, int h) {
            u32 f = shade(face(a.r0, a.c0).look).fill;
            bool on = many && a.r0 >= r0() && a.r1 <= r1() && a.c0 >= c0() && a.c1 <= c1() && !holds(me, a.r0, a.c0);
            rect(bx, by, w - !f, h - !f, f ? on ? mix(f & 0xffffff, t.accent, .22f) : f & 0xffffff : on ? t.select : t.bg);
            int from = hw, size = 0;
            for (int k = left; k-- > a.c0 && from > -p(20000);) from -= colW(k);
            if (a.c0 >= left) from = xs[a.c0 - left];
            for (int k = a.c0; k <= a.c1 && size < p(40000); k++) size += colW(k);
            drawCell(a.r0, a.c0, from, by, size, h - 1, true);
        });
        if (B.lined) for (int i = 0; i < n; i++) for (int j = 0; j < cols; j++) {
            int v = lineRow(i), k = left + j;
            const Cell *q = cell(v, k);
            if (!q || !q->look) continue;
            auto &rim = B.looks[q->look].rim;
            Area m = !hid.empty() && hid[i * cols + j] ? span(v, k) : Area{0, k, v, k, v};
            int ya = y0 + i * rh - 1, w = xs[j + 1] - xs[j] + 1;
            if (rim[0] && v == m.r0) edgeLine(xs[j] - 1, ya, w, true, rim[0]);
            if (rim[1] && v == m.r1) edgeLine(xs[j] - 1, ya + rh, w, true, rim[1]);
            if (rim[2] && k == m.c0) edgeLine(xs[j] - 1, ya, rh + 1, false, rim[2]);
            if (rim[3] && k == m.c1) edgeLine(xs[j + 1] - 1, ya, rh + 1, false, rim[3]);
        }
        rect(0, gy, wide(), hh, t.bg);
        rect(0, gy, hw, fy - gy, t.bg);
        for (size_t j = 0; j + 1 < xs.size(); j++) {
            int k = left + j;
            bool on = k >= c0() && k <= c1();
            string s = colName(k);
            text(xs[j] + (xs[j + 1] - xs[j] - textW(s)) / 2, midY(gy, hh), s, on ? t.accent : t.muted);
        }
        for (int i = 0; i < n; i++) {
            int v = lineRow(i), ay = y0 + i * rh;
            if (rowAt(v) < 0 || v > rowMax()) break;
            bool on = v >= r0() && v <= r1();
            string s = std::to_string(rowAt(v) + 1);
            text(hw - p(10) - textW(s), midY(ay, rh - 1), s, on ? t.accent : t.muted);
        }
        rect(hw, y0 - 1, wide(), 1, t.line);
        rect(hw - 1, y0, 1, fy - y0, t.line);
        int ln = std::max(2, p(2));
        box(r0(), c0(), r1(), c1(), [&](int a, int b, int w, int h) { if (many) round(a - 1, b - 1, w + 1, h + 1, p(3), t.accent, 110, 1); });
        box(me.r0, me.c0, me.r1, me.c1, [&](int a, int b, int w, int h) { round(a - 1, b - 1, w + 1, h + 1, p(4), t.accent, 255, ln); });
        if (fingers && !editing && held < 0) {
            auto knob = [&](int a, int b) { int z = u(7); round(a - z - u(2), b - z - u(2), 2 * z + u(4), 2 * z + u(4), z + u(2), t.bg); round(a - z, b - z, 2 * z, 2 * z, z, t.accent); };
            bool all = r1() >= rowMax(), row = c1() >= MaxCols - 1;
            if (all && !row) box(top + frozen(), c1(), top + frozen(), c1(), [&](int a, int, int w, int) { round(a + w - u(3), gy + u(4), u(5), hh - u(8), u(3), t.accent); });
            if (!all && !row) box(r0(), c0(), r0(), c0(), [&](int a, int b, int, int) { knob(a, b); }), box(r1(), c1(), r1(), c1(), [&](int a, int b, int w, int h) { knob(a + w - 1, b + h - 1); });
        }
        if (!editing && !fingers) box(r1(), c1(), r1(), c1(), [&](int a, int b, int w, int h) { round(a + w - p(5), b + h - p(5), p(9), p(9), p(5), t.bg); round(a + w - p(4), b + h - p(4), p(7), p(7), p(4), t.accent); });
        if (drag == Filling) box(std::min(r0(), fr), std::min(c0(), fc), std::max(r1(), fr), std::max(c1(), fc), [&](int a, int b, int w, int h) { round(a - 1, b - 1, w + 1, h + 1, p(4), t.accent, 160, 1); });
        if (picking) box(std::min(pr, pr2), std::min(pc, pc2), std::max(pr, pr2), std::max(pc, pc2), [&](int a, int b, int w, int h) { round(a - 1, b - 1, w + 1, h + 1, p(4), 0xe08a3c, 255, ln); });
        if (!B.sheets[B.cur].charts.empty()) drawCharts();
        int sx, sy, sl;
        thumb(true, sx, sy, sl);
        bool live = drag == ScrollV || over(sx - p(6), y0, p(16), fy - y0);
        round(sx, sy, p(5), sl, p(3), t.muted, live ? 200 : 70);
        thumb(false, sx, sy, sl);
        live = drag == ScrollH || over(hw, sy - p(6), wide() - hw, p(14));
        if (live || left) round(sx, sy, sl, p(5), p(3), t.muted, live ? 200 : 70);
        if (editing) box(me.r0, me.c0, me.r1, me.c1, [&](int a, int b, int w, int h) {
            int need = std::clamp(textW(line.s) + p(16), w, std::max(w, wide() - a - p(16)));
            if (inBar) need = w;
            round(a - 1, b - 1, need + 2, h + 1, p(4), t.panel);
            round(a - 1, b - 1, need + 2, h + 1, p(4), t.accent, 255, ln);
            bool f = !inBar;
            if (f) field(line, a + p(6), b, need - p(10), h, true);
            else text(a + p(6), midY(b, h), line.s, t.text, a, a + need - p(4));
        });
    }
    int spanRows() const { return std::max({rowCount() + (filtered ? 0 : 20), top + rowsShown(), 100}); }
    int spanCols() const { return std::max(colCount() + 5, left + 26); }
    void thumb(bool vertical, int &ax, int &ay, int &len) const {
        int y0 = gridY() + headH(), h = footY() - y0 - u(12), hw = headW(), w = wide() - hw - u(12);
        if (vertical) { len = std::max<i64>(u(fingers ? 44 : 28), i64(h) * rowsShown() / spanRows()); ax = wide() - u(8); ay = y0 + i64(h - len) * top / std::max(1, spanRows() - rowsShown()); }
        else { len = std::max(u(28), w * 10 / spanCols()); ax = hw + i64(w - len) * left / std::max(1, spanCols() - 10); ay = footY() - u(8); }
    }
    void summary() {
        u64 key[] = {B.clock, u64(r0()), u64(r1()), u64(c0()), u64(c1()), u64(B.cur) << 1 | filtered, csv.buf ? csv.at : B.sheets[B.cur].rows.size()};
        if (!memcmp(key, sumKey, sizeof key)) return;
        memcpy(sumKey, key, sizeof key);
        sumText.clear();
        if (one()) return;
        int from = c0(), to = c1() + 1;
        Tally a = split(r0(), std::min(r1(), rowCount() - 1) + 1, [&](int v, int end, Tally &a) {
            for (; v < end; v++) {
                int row = rowAt(v);
                Row w = B.sheets[B.cur].rows[row];
                for (int k = from; k < std::min<int>(to, w.n); k++) {
                    const Cell &q = w.c[k];
                    if (!q.len) continue;
                    a.hits++;
                    double d;
                    u8 f;
                    if (q.kind == Raw) { if (toNum(q.text(), d, f) && f < Date && q.fmt < Date) a.add(d); }
                    else if (q.kind == Form) { Value z = cellValue(B.cur, row, k); if (z.t == Num && z.fmt < Date && q.fmt < Date) a.add(z.n); }
                }
            }
        });
        if (a.n) sumText = fingers ? "Sum " + localize(general(a.sum, 10)) + "   Average " + localize(general(a.sum / a.n, 6)) + "   " : "Sum " + localize(general(a.sum, 12)) + "     Average " + localize(general(a.sum / a.n, 8)) + "     Min " + localize(general(a.lo, 10)) + "     Max " + localize(general(a.hi, 10)) + "     ";
        if (a.hits) sumText += "Count " + std::to_string(u64(a.hits));
    }
    void scene() {
        int sx = std::exchange(ox, 0), sy = std::exchange(oy, 0), W = x.w, H = x.h;
        if (fingers) swapFace();
        x.w += sx, x.h += sy;
        px.resize(size_t(x.w) * x.h);
        grid();
        int hw = headW(), y0 = gridY() + headH() + frozen() * rowH();
        for (int j = gridY(); (sx || sy) && j < H; j++) {
            u32 *to = &px[size_t(j) * W], *from = &px[size_t(j < y0 ? j : j + sy) * x.w];
            memmove(to, from, hw * 4), memmove(to + hw, from + hw + sx, (W - hw) * 4);
        }
        if (fingers) swapFace();
        x.w = W, x.h = H, ox = sx, oy = sy;
        px.resize(size_t(W) * H);
    }
    void arrow(int ax, int y, bool back, u32 col) {
        float d = (back ? 1 : -1) * scale, cx = ax + p(20), cy = y;
        float at[][2] = {{-6, -3}, {3, -3}, {6, -1.5f}, {7, 1}, {6, 3.5f}, {3, 5}, {-2, 5}, {-6, -3}, {-2.5f, -6.5f}, {-6, -3}, {-2.5f, .5f}};
        for (int i : {0, 1, 2, 3, 4, 5, 7, 9}) stroke(cx + at[i][0] * d, cy + at[i][1] * scale, cx + at[i + 1][0] * d, cy + at[i + 1][1] * scale, 1.7f * scale, col);
    }
    void footTouch(int fy, int fh) {
        if (editing || keys) {
            static const char *all[] = {"\u00d7", "=", "(", ")", ":", ",", "+", "-", "*", "/", "\u2713"};
            for (int i = 0, n = std::size(all); i < n; i++) {
                int a = x.w * i / n, w = x.w * (i + 1) / n - a;
                bool end = !i || i == n - 1;
                if (!end) round(a + p(1), fy + p(5), w - p(2), fh - p(10), p(6), t.hover);
                text(a + (w - textW(all[i], Bold)) / 2, midY(fy, fh), all[i], end ? t.accent : t.text, 0, 1 << 30, Bold);
                if (hit(a, fy, w, fh)) { if (end) keys = false; if (!end || editing) key(!i ? 0xff1b : i == n - 1 ? 0xff0d : all[i][0], false, false, false); again = true; }
            }
            return;
        }
        int w = p(40), ax = x.w - p(4);
        rect(ax - 2 * w - p(4), fy, x.w, fh, t.bg);
        arrow(ax - 2 * w, fy + fh / 2, true, B.undo.empty() ? t.edge : t.text), arrow(ax - w, fy + fh / 2, false, B.redo.empty() ? t.edge : t.text);
        for (int i : {0, 1}) if (hit(ax - (2 - i) * w, fy, w, fh)) { act(i ? Redo : Undo); again = true; }
    }
    void draw() {
        scene();
        if (!menu.empty() && clickX >= 0) {
            int w = menuW(), h = menuH();
            int i = menuAt(clickY);
            if (hit(menuX, menuY, w, h)) { if (i >= 0) {
                Act a = menu[i].act;
                chosen = i;
                menu.clear();
                if (fingers && (editing || prompt || typing) && (a == SelectAll || a == Copy || a == Cut || a == Paste)) key(a == SelectAll ? 'a' : a == Copy ? 'c' : a == Cut ? 'x' : 'v', true, false, false);
                else act(a);
            } }
            else { menu.clear(); clickX = clickY = -1; }
            scene();
        }
        if (asking || settings || palette || smart) { modalX = clickX; modalY = clickY; clickX = clickY = -1; }
        if (help && clickX >= 0) { help = false; clickX = clickY = -1; }
        if (prompt && clickX >= 0) {
            int w = std::min(p(620), x.w - p(fingers ? 16 : 40)), ax = (x.w - w) / 2, ay = bar() + p(8);
            int n = std::min<int>(list.size(), 12), from = std::clamp(pickItem - 11, 0, std::max(0, (int)list.size() - n));
            if (hit(ax, ay + p(62), w, n * p(26))) { pickItem = from + (my - ay - p(62)) / p(26); accept(); }
            else if (!(clickX >= ax && clickX < ax + w && clickY >= ay && clickY < ay + p(62))) { prompt = after = None; clickX = clickY = -1; }
        }
        int th = 0, at = p(12), dots = x.w - p(44);
        const Cell *q = cell(r, c);
        rect(0, 0, x.w, bar(), t.bg);
        string name = refStr({c, std::max(0, rowAt(r))});
        if (r1() - r0() >= rowMax()) name = colName(c0()) + (c != c2 ? ":" + colName(c1()) : "");
        else if (c1() - c0() >= MaxCols - 1) name = std::to_string(rowAt(r0()) + 1) + (r != r2 ? ":" + std::to_string(rowAt(r1()) + 1) : "");
        else if (!one()) name = refStr({c0(), std::max(0, rowAt(r0()))}) + ":" + refStr({c1(), std::max(0, rowAt(r1()))});
        int nameW = std::max(p(64), textW(name) + p(24)), fx = p(12) + nameW + p(10), edge = dots - p(8);
        bool full_ = fingers && editing;
        round(p(12), p(9), nameW, p(28), p(7), over(p(12), p(9), nameW, p(28)) ? t.hover : t.select);
        text(p(12) + (nameW - textW(name)) / 2, midY(p(9), p(28)), name, t.accent);
        if (tapped(p(12), p(9), nameW, p(28))) act(Goto);
        if (full_) edge = x.w;
        else {
        bool top_ = !menu.empty() && menu[0].act == Open;
        if (top_ || over(dots, p(8), p(32), p(30))) round(dots, p(8), p(32), p(30), p(7), t.hover);
        for (int i = -1; i <= 1; i++) round(dots + p(16) + i * p(6) - p(1), bar() / 2 - p(1), std::max(3, p(3)), std::max(3, p(3)), p(2), t.muted);
        if (tapped(dots, p(8), p(32), p(30))) { act(MainMenu); menuX = x.w - menuW() - p(12); menuY = bar(); }
        const char *ai = fingers && chat ? "Close" : "AI";
        edge -= textW(ai) + p(20);
        if (int b = edge; button(b, p(11), ai, chat)) act(Assistant);
        edge -= p(8);
        if (!fresh.empty()) { edge -= textW("Update") + p(20); if (int b = edge; button(b, p(11), install.pid ? "Updating" : "Update", true)) act(Update); edge -= p(8); }
        string file = B.path.empty() ? "" : B.path.substr(B.path.rfind('/') + 1);
        if (B.dirty) {
            int w = textW("Save") + p(24);
            edge -= w;
            bool on = over(edge, p(9), w, p(28));
            round(edge, p(9), w, p(28), p(7), t.accent, on ? 220 : 255);
            text(edge + p(12), midY(p(9), p(28)), "Save", t.bg);
            if (tapped(edge, p(9), w, p(28))) act(Save);
            edge -= p(12);
        }
        if (int w = fingers && x.w < p(600) ? 0 : std::min(textW(file), x.w / 4); w) {
            text(edge - w, midY(0, bar()), file, t.muted, edge - w, edge);
            edge -= w + p(12);
            if (B.dirty) { round(edge, bar() / 2 - p(3), p(6), p(6), p(3), t.accent); edge -= p(10); }
        }
        }
        if (editing) {
            if (clickY >= th && clickY < bar() && clickX >= fx && clickX < edge) inBar = true;
            field(line, fx, th, edge - fx - p(12), bar(), inBar);
        } else {
            if (q) text(fx, midY(th, bar()), string_view(source(*q)).substr(0, 2000), t.text, fx, edge - p(12));
            if (hit(fx, th, edge - p(12) - fx, bar())) { startEdit(); if (editing) inBar = true; }
        }

        barEnd = edge - p(12);
        int fy = footY(), fh = x.h - fy;
        rect(0, fy, x.w, fh, t.bg);
        bool pad = fingers && (editing || keys);
        int first = 0, room = fingers ? x.w - p(92) : x.w / 2, ty = fy + (fh - p(24)) / 2;
        for (int w = 0, s = B.cur; !fingers && s >= 0; s--) if ((w += textW(B.sheets[s].name) + p(24)) > room && s < B.cur) { first = s + 1; break; }
        int farX = clickX;
        if (fingers) {
            int all = at + textW("+") + p(24), a = 0, b = 0;
            for (int s = 0; s < (int)B.sheets.size(); s++) { int w = textW(B.sheets[s].name) + p(24); if (s == B.cur) a = all - textW("+") - p(24), b = a + w; all += w; }
            if (std::exchange(tabSeen, B.cur) != B.cur) tabX = std::min(std::max(tabX, b + p(48) - room), a - p(48));
            tabX = std::clamp(tabX, 0, std::max(0, all - room));
            at -= tabX;
            if (clickY >= fy && clickX >= room) clickX = -1;
        }
        for (int s = first; s < (int)B.sheets.size() && at < room && !pad; s++) {
            int from = at;
            bool alt = altX >= 0 && altY >= fy && (!fingers || altX < room);
            if (button(at, ty, B.sheets[s].name.c_str(), s == B.cur)) { if (clicks > 1) act(RenameSheet); else if (s != B.cur) go(s); }
            if (alt && altX >= from && altX < at) { if (s != B.cur) go(s); menu = {{"Rename", "", RenameSheet}, {"Delete", "", DeleteSheet}}; menuX = from; menuY = fy - menuH(); menuPick = -1; }
        }
        if (!pad && at < room && button(at, ty, "+")) act(AddSheet);
        if (fingers && farX >= room) clickX = farX;
        altX = altY = -1;
        summary();
        string foot = csv.buf ? "Loading " + std::to_string(B.sheets[0].rows.size()) + " rows..." : sumText;
        if (fingers) {
            footTouch(fy, fh);
            if (foot.empty()) foot = status;
            if (!foot.empty() && !editing && !smart && side() != x.w) {
                auto rows = wrap(foot, wide() - p(114));
                int w = std::min(textW(foot) + p(28), wide() - p(86)), h = p(14) + rows.size() * p(19), ax = p(8), ay = fy - h - p(10);
                popup(ax, ay, w, h);
                for (size_t i = 0; i < rows.size(); i++) text(ax + p(14), midY(ay + p(7) + i * p(19), p(19)), string_view(foot).substr(rows[i].first, rows[i].second), t.muted);
            }
            foot.clear();
        }
        int fw = textW(foot);
        text(wide() - fw - p(16), midY(fy, fh), foot, t.muted, at);
        if (!fingers) text(at + p(4), midY(fy, fh), status, t.muted, 0, wide() - fw - p(28));

        if (chat) drawChat();
        if (editing) hints();
        if (prompt) drawPrompt();
        if (!menu.empty()) {
            int w = menuW(), h = menuH();
            menuX = std::clamp(menuX, 0, std::max(0, x.w - w));
            menuY = std::clamp(menuY, fingers ? std::min(0, x.h - h) : 0, std::max(0, x.h - h));
            if (!fingers && menuAt(my) >= 0 && over(menuX, menuY, w, h)) menuPick = menuAt(my);
            popup(menuX, menuY, w, h);
            for (int i = 0, ay = menuY + p(6); i < (int)menu.size(); i++, ay += rowM()) {
                const char *label = menu[i].label;
                if (*label == '-') { label++; rect(menuX + p(12), ay + p(4), w - p(24), 1, t.edge); ay += p(9); }
                if (menuPick == i) round(menuX + p(6), ay, w - p(12), rowM(), p(6), t.hover);
                text(menuX + p(16), midY(ay, rowM()), label, t.text);
                text(menuX + w - p(16) - textW(hintOf(menu[i])), midY(ay, rowM()), hintOf(menu[i]), t.muted);
            }
        }
        if (help) drawHelp();
        clickX = modalX, clickY = modalY;
        modalX = modalY = -1;
        if (palette) drawPalette();
        if (fab()) drawFab();
        if (smart) drawDeck();
        if (settings && !asking) drawSettings();
        if (asking) drawQuestion();
        clickX = clickY = -1;
        if (again) { again = false; draw(); return; }
#ifdef __EMSCRIPTEN__
        x.board(fingers && (editing || prompt || typing || keys));
#endif
        x.image(px);
    }
    int rowM() const { return p(fingers ? 38 : 30); }
    string hintOf(const Item &i) const { string h = i.hint; return fingers && (h.starts_with("Ctrl") || h == "Del" || h == "F1") ? string() : string(chord(h.c_str())); }
    int menuW() const { int w = 0; for (auto &i : menu) w = std::max(w, textW(i.label) + textW(hintOf(i)) + p(64)); return std::max(w, p(180)); }
    int menuH() const { int h = p(12); for (auto &i : menu) h += rowM() + (*i.label == '-' ? p(9) : 0); return h; }
    int menuAt(int y) const { int ay = menuY + p(6); for (int i = 0; i < (int)menu.size(); i++) { if (*menu[i].label == '-') ay += p(9); if (y >= ay && y < ay + rowM()) return i; ay += rowM(); } return -1; }
    int altX = -1, altY = -1, modalX = -1, modalY = -1;
    vector<std::pair<u32, u32>> wrap(string_view s, int w) {
        vector<std::pair<u32, u32>> v;
        size_t from = 0, gap = 0;
        float at = 0;
        for (size_t i = 0; i < s.size();) {
            size_t was = i;
            u32 cp = decode(s, i);
            if (cp == '\n') { v.push_back({from, was - from}); from = gap = i; at = 0; continue; }
            at += advance(cp);
            if (cp == ' ') gap = i;
            if (at <= w || was == from) continue;
            size_t cut = gap > from ? gap : was;
            v.push_back({from, cut - from});
            from = gap = cut;
            at = textW(s.substr(from, i - from));
        }
        v.push_back({from, s.size() - from});
        return v;
    }
    void stroke(float x0, float y0, float x1, float y1, float w, u32 col) {
        for (int j = std::min(y0, y1) - w; j <= std::max(y0, y1) + w; j++) for (int i = std::min(x0, x1) - w; i <= std::max(x0, x1) + w; i++) {
            float dx = x1 - x0, dy = y1 - y0, k = std::clamp(((i + .5f - x0) * dx + (j + .5f - y0) * dy) / (dx * dx + dy * dy), 0.f, 1.f);
            if (i >= 0 && j >= 0 && i < x.w && j < x.h) dot(i, j, col, 255 * std::clamp(w / 2 + .5f - hypotf(i + .5f - x0 - k * dx, j + .5f - y0 - k * dy), 0.f, 1.f));
        }
    }
    bool dropdown(int &ax, int y, const string &label, u32 col, int style = 0) {
        int w = textW(label, style) + p(32), h = p(26), was = ax;
        if (menu.empty() && over(ax, y, w, h)) round(ax, y, w, h, p(7), t.hover);
        text(ax + p(10), midY(y, h), label, col, 0, 1 << 30, style);
        float cx = ax + w - p(14), cy = y + h / 2.f, d = 3.5f * scale;
        stroke(cx - d, cy - d / 2, cx, cy + d / 2, 1.4f * scale, t.muted);
        stroke(cx, cy + d / 2, cx + d, cy - d / 2, 1.4f * scale, t.muted);
        ax += w;
        return tapped(was, y, w, h);
    }
    static string nice(string s) { if (s.starts_with("claude-")) s.erase(0, 7); if (s == "xhigh") return "Extra high"; if (!s.empty() && s.find('-') == string::npos) s[0] = up(s[0]); return s; }
    void drawChat() {
        int ax = x.w - side(), w = side(), y0 = bar(), lh = p(20), in = w - p(64), at = ax + p(8), bx = ax + p(12), bw = w - p(24);
        u32 back = mix(t.bg, t.hover, .6) & 0xffffff;
        rect(ax, y0, w, x.h - y0, back);
        auto rows = wrap(chatLine.s, in);
        int caret = 0;
        while (caret + 1 < (int)rows.size() && rows[caret + 1].first <= chatLine.b) caret++;
        int n = std::min<int>(rows.size(), 6), first = std::max(0, caret - n + 1), bh = std::max(n, 2) * lh + p(56), by = x.h - bh - p(12), head = y0 + p(44), y = by - p(16) + chatScroll;
        if (agent.notes.empty()) {
            int ty = head + p(12);
            if (by - ty > p(110)) text(ax + p(18), ty, "What do you need?", t.text, 0, 1 << 30, Bold);
            ty += p(32);
            for (auto [name, more] : {std::pair{"Explain this workbook", "What each sheet holds and how they connect"}, {"Find mistakes", "Broken formulas, odd values, duplicates"}, {"Summarize", "Totals and key figures in a new sheet"}, {"Improve the format", "Headers, numbers, widths and colors"}}) {
                if (ty + p(56) > by - p(56)) break;
                round(bx, ty, bw, p(56), p(10), menu.empty() && over(bx, ty, bw, p(56)) ? t.select : t.panel);
                round(bx, ty, bw, p(56), p(10), t.edge, 255, 1);
                text(bx + p(14), ty + p(10), name, t.text);
                text(bx + p(14), ty + p(29), more, t.muted, 0, bx + bw - p(8));
                if (hit(bx, ty, bw, p(56))) { chatLine.set(string(name) + ": " + more); sendChat(); }
                ty += p(64);
            }
            string where = "Cells it reads are sent to " + (agent.api() && !agent.url.empty() ? agent.url : agent.kind % 2 ? "OpenAI" : "Anthropic") + ". " + (fingers ? string("Undo") : string(chord("Ctrl+Z"))) + " undoes its changes to cells.";
            auto l = wrap(where, w - p(36));
            for (size_t i = 0; i < l.size(); i++) text(ax + p(18), by - p(12) - int(l.size() - i) * lh, string_view(where).substr(l[i].first, l[i].second), t.muted);
        }
        if (agent.busy()) {
            y -= lh;
            i64 ms = clockMs() - began;
            for (int i = 0; i < 3; i++) round(ax + p(18) + i * p(10), y + p(6), p(6), p(6), p(3), t.accent, 90 + 165 * std::max(0., sin(ms / 220. - i * .9)));
            if (ms > 2000) text(ax + p(54), y, std::to_string(ms / 1000) + " s", t.muted);
            y -= p(14);
        }
        for (size_t i = agent.notes.size(); i-- && (y > head || i + 1 == agent.notes.size());) {
            auto &m = agent.notes[i];
            bool me = m.who == 'u', tool = m.who == 't';
            if (m.width != in || m.size != m.s.size()) m.lines = wrap(m.s, in), m.width = in, m.size = m.s.size();
            int h = m.lines.size() * lh, tx = ax + p(tool ? 34 : 18);
            y -= h + (me ? p(16) : 0);
            if (me && y < by) {
                int widest = 0;
                for (auto [a, k] : m.lines) widest = std::max(widest, textW(string_view(m.s).substr(a, k)));
                tx = bx + bw - widest - p(12);
                round(tx - p(12), y, widest + p(24), h + p(16), p(12), t.select);
            }
            if (m.who == 'a' && menu.empty() && !prompt && my > head && my < by - p(8) && over(bx, y - p(5), bw, h + p(8))) {
                round(bx, std::max(head, y - p(5)), bw, std::min(by - p(8), y + h + p(3)) - std::max(head, y - p(5)), p(8), t.panel);
                if (clickY > head && clickY < by - p(8) && hit(bx, y - p(5), bw, h + p(8))) { clip.clear(); clipText = m.s; own(); say("Answer copied"); }
            }
            bool more = tool && i && agent.notes[i - 1].who == 't';
            if (tool && y < by) {
                if (more) rect(ax + p(22), y - p(8), std::max(1, p(1)), p(14), t.edge);
                round(ax + p(20), y + p(6), p(6), p(6), p(3), t.accent);
            }
            for (size_t k = 0; k < m.lines.size(); k++) if (int ty = y + (me ? p(8) : 0) + k * lh; ty > head - lh && ty < by) text(tx, ty, string_view(m.s).substr(m.lines[k].first, m.lines[k].second), m.who == 'e' ? 0xe0565b : tool ? t.muted : t.text);
            y -= p(more ? 3 : 14);
        }
        chatTop = head - y;
        rect(ax, y0, w, p(44), back);
        rect(ax, by - p(8), w, x.h - by + p(8), back);
        rect(ax, y0, 1, x.h - y0, t.edge);
        if (dropdown(at, y0 + p(9), Agent::names[agent.kind], t.text, Bold)) { act(AgentMenu); menuX = ax + p(8); menuY = y0 + p(38); }
        at += p(4);
        if (agent.web && button(at, y0 + p(10), "Web search", true)) act(WebSearch);
        if (!agent.notes.empty()) { at = x.w - p(12) - textW("New chat") - p(20); if (button(at, y0 + p(10), "New chat")) act(NewChat); }
        chatIn = by;
        round(bx, by, bw, bh, p(12), t.panel);
        round(bx, by, bw, bh, p(12), typing ? t.accent : t.edge, 255, 1);
        if (chatLine.s.empty()) text(ax + p(26), by + p(12), "Ask or request a change", t.muted);
        int cx = ax + p(16), cy = x.h - p(46), sx = bx + bw - p(36), sy = x.h - p(48);
        if (int was = cx; dropdown(cx, cy, agent.model.empty() ? "Default model" : nice(agent.model).substr(0, 16), t.muted)) { act(ModelMenu); menuX = was; menuY = cy - menuH(); }
        if (int was = cx; dropdown(cx, cy, (agent.effort.empty() ? "Default" : nice(agent.effort)) + " effort", t.muted)) { act(EffortMenu); menuX = was; menuY = cy - menuH(); }
        bool ready = agent.busy() || !chatLine.s.empty();
        float mx_ = sx + p(14), my_ = sy + p(14), d = 4.5f * scale;
        round(sx, sy, p(28), p(28), p(14), ready ? t.accent : t.edge, ready && over(sx, sy, p(28), p(28)) ? 220 : 255);
        if (agent.busy()) round(mx_ - p(4), my_ - p(4), p(9), p(9), p(2), t.bg);
        else for (auto [ox, oy] : {std::pair{0.f, d}, {-d, 0.f}, {d, 0.f}}) stroke(mx_ + ox, my_ + oy, mx_, my_ - d, 1.8f * scale, ready ? t.bg : t.muted);
        if (tapped(sx, sy, p(28), p(28))) { if (agent.busy()) agent.stop(); else sendChat(); }
        for (int i = 0; i < n; i++) {
            auto [a, k] = rows[first + i];
            string_view s = string_view(chatLine.s).substr(a, k);
            int tx = ax + p(26), ty = by + p(12) + i * lh;
            size_t lo = std::clamp<size_t>(chatLine.lo(), a, a + k) - a, hi = std::clamp<size_t>(chatLine.hi(), a, a + k) - a;
            if (typing && hi > lo) rect(tx + textW(s.substr(0, lo)), ty, textW(s.substr(lo, hi - lo)), lh, isDark ? 0x2c4f47 : 0xcdeae4);
            text(tx, ty, s, t.text);
            if (typing && first + i == caret) rect(tx + textW(s.substr(0, chatLine.b - a)), ty, std::max(1, p(1)), p(16), t.accent);
            if (hit(bx, ty, bw, lh)) { size_t z = 0; string v(s); Line l; l.s = v; while (z < k && tx + textW(s.substr(0, l.right(z))) - p(3) < mx) z = l.right(z); chatLine.a = chatLine.b = a + z; }
        }
        if (clickX >= ax && clickY >= y0) clickX = clickY = -1;
    }
    i64 began = 0;
    int chatTop = 0, chatIn = 0;
    void sendChat() {
        if (agent.busy() || chatLine.s.find_first_not_of(" \n") == string::npos) return;
        if (agent.api() && agent.url.empty() && agent.key().empty()) { askFor(ApiKey); return; }
        mkdir(agent.home.c_str(), 0755);
        chatScroll = 0;
        began = clockMs();
        agent.send(chatLine.s, live.fd < 0 ? "" : live.path);
        chatLine.set("");
    }
    string onTool(const string &name, const Json &args, bool &ok) {
        reap(true);
        Area a{B.cur, c0(), std::max(0, rowAt(r0())), c1(), std::max(0, rowAt(std::min(r1(), std::max(r0(), rowCount() - 1))))};
        picked = B.sheets[B.cur].name + "!" + areaStr(a);
        if (name == "show") {
            ok = true;
            try {
                Area z = args.has("range") ? areaArg(args, "range") : Area{sheetArg(args), 0, 0, 0, 0};
                if (z.sh != B.cur) go(z.sh);
                if (args.has("filter")) {
                    Span q;
                    string at = args["column"].text() + "1";
                    const char *p = at.c_str();
                    if (!scanSpan(p, q) || *p) refuse("Give a column letter");
                    move(0, q.a.c);
                    filter(args["filter"].text());
                    return filtered ? status : "Showing all rows";
                }
                filtered = false;
                move(z.r0, z.c0);
                r2 = z.r1, c2 = z.c1;
                return "Selected " + areaStr(z);
            } catch (const std::exception &e) { ok = false; return e.what(); }
        }
        string s = name == "open" ? (ok = false, "Not available here") : tryTool(name, args, ok);
        if (filtered && (name == "structure" || name == "sort" || name == "undo")) { filtered = false; flt.clear(); move(0, c); }
        title();
        return s;
    }
    bool service() {
        bool any = live.serve([&](const string &n, const Json &a, bool &ok) { return onTool(n, a, ok); });
#ifdef __EMSCRIPTEN__
        any |= x.serve([&](const string &n, const Json &a, bool &ok) { return onTool(n, a, ok); });
#endif
        any |= agent.pump();
        if (check.pid && check.pump()) { check.finish(); string v = parseJson(check.out)["tag_name"].s; if (newer(v, RULO_VERSION)) fresh = v; any = true; }
        if (install.pid && install.pump()) { string e = install.out; bool ok = !install.finish(); say(ok ? "Updated to " + fresh + ". Restart Rulo to use it" : e.substr(0, e.find('\n'))); fresh.clear(); any = true; }
        return any;
    }
    void checkUpdate() {
        string mark = agent.home + "/checked";
        if (!updates || time(nullptr) - stamp(mark) / 1000000000 < 86400) return;
        mkdir(agent.home.c_str(), 0755);
        if (writeFile(mark, {""})) check.start(fetch(latestUrl()));
    }
    int hintX = 0, hintY = 0, hintW = 0, hintH = 0;
    void hints() {
        hintH = 0;
        auto m = matches();
        const Fn *f = m.empty() ? enclosing() : nullptr;
        if ((m.empty() && !f) || line.s[0] != '=') return;
        int ax = inBar ? p(86) : std::max(0, colX(c)), ay = inBar ? bar() : rowY(r) + rowH() + p(2), n = f ? 1 : m.size(), w = 0;
        auto label = [](const Fn *g) { return string(g->name) + "(" + g->sig + ")"; };
        if (f) w = textW(label(f)); else for (auto *g : m) w = std::max(w, textW(label(g)));
        w += p(28);
        int lh = p(fingers ? 38 : 26), h = n * lh + p(12);
        ax = std::clamp(ax, 0, std::max(0, x.w - w));
        if (ay + h > footY()) ay = rowY(r) - h - p(2);
        if (fingers) ay = std::max(ay, bar());
        popup(ax, ay, w, h);
        if (fingers && !f) hintX = ax, hintY = ay, hintW = w, hintH = h;
        for (int i = 0; i < n; i++) {
            const Fn *g = f ? f : m[i];
            int ty = ay + p(6) + i * lh;
            if (!f && i == std::max(0, pickItem)) round(ax + p(4), ty, w - p(8), lh, p(6), t.hover);
            int e = text(ax + p(14), midY(ty, lh), g->name, t.accent);
            text(e, midY(ty, lh), string("(") + g->sig + ")", t.muted);
        }
    }
    void drawPrompt() {
        const char *what = prompt == Open ? "Open file" : prompt == SaveAs ? B.sheets.size() > 1 ? "Save as (only .xlsx keeps every sheet)" : "Save as (.csv, .tsv or .xlsx)" : prompt == Find ? "Find in this sheet" : prompt == Goto ? "Go to cell" : prompt == RenameSheet ? "Rename sheet" : prompt == ApiKey ? "API key (kept in a private file on this computer)" : prompt == Model ? "Model (empty for the default)" : prompt == ChartTitle ? "Chart title" : prompt == ChartRange ? "Cells to draw, with their headers and labels" : prompt == Address ? "API address (empty for the default)" : "Show rows where this column contains (or >100, <=5, =text)";
        int w = std::min(p(620), x.w - p(fingers ? 16 : 40)), ax = (x.w - w) / 2, ay = bar() + p(8), n = std::min<int>(list.size(), 12), from = std::clamp(pickItem - 11, 0, std::max(0, (int)list.size() - n));
        popup(ax, ay, w, p(64) + (n ? n * p(26) + p(6) : 0));
        if (fingers && prompt == Filter) what = "Rows containing (or >100, <=5, =text)";
        text(ax + p(18), midY(ay + p(7), p(24)), what, t.muted, 0, ax + w - p(8));
        Line shown = ask;
        if (prompt == ApiKey) shown.s.assign(ask.s.size(), '*');
        field(shown, ax + p(18), ay + p(28), w - p(36), p(30), true);
        ask.a = shown.a, ask.b = shown.b;
        for (int i = 0; i < n; i++) {
            string &s = list[from + i];
            int ty = ay + p(62) + i * p(26);
            if (over(ax, ty, w, p(26)) || from + i == pickItem) round(ax + p(6), ty, w - p(12), p(26), p(6), from + i == pickItem ? t.select : t.hover);
            text(ax + p(18), midY(ty, p(26)), s.substr(s.rfind('/', s.size() - 2) + 1), s.back() == '/' ? t.accent : t.text, 0, ax + w - p(10));
        }
    }
    void dim() { for (u32 &q : px) q = isDark ? (q >> 1 & 0x7f7f7f) : 0xffffff - ((0xffffff - q) >> 1 & 0x7f7f7f) - 0x303030 + ((0xffffff - q) >> 3 & 0x1f1f1f); }
    int choice(int right, int ay, const vector<const char *> &labels, int cur) {
        int w = p(6), got = -1;
        for (auto *l : labels) w += textW(l) + p(24);
        int at = right - w;
        round(at, ay, w, p(32), p(8), t.hover);
        at += p(3);
        for (int i = 0; i < (int)labels.size(); i++) {
            int k = textW(labels[i]) + p(24);
            if (i == cur) round(at, ay + p(3), k, p(26), p(6), t.accent);
            text(at + p(12), midY(ay, p(32)), labels[i], i == cur ? t.bg : over(at, ay, k, p(32)) ? t.text : t.muted);
            if (tapped(at, ay, k, p(32))) got = i;
            at += k;
        }
        return got;
    }
    void drawSettings() {
        static const int waits[] = {0, 5, 30, 300};
        static const float sizes[] = {.9f, 1, 1.2f, 1.45f};
        dim();
        bool slim = x.w < p(440);
        int step_ = !fingers ? p(46) : std::min(p(slim ? 68 : 46), (x.h - p(100)) / 5), h = fingers ? 5 * step_ + p(100) : p(390), w = std::min(p(500), x.w), ax = (x.w - w) / 2, ay = std::max(0, (x.h - h) / 2), right = ax + w - p(24), i, cur = 0;
        popup(ax, ay, w, h);
        text(ax + p(24), midY(ay + p(16), p(28)), "Settings", t.text, 0, 1 << 30, true);
        auto row = [&](int n, const char *label) { int y = ay + p(60) + n * step_; text(ax + p(24), midY(slim ? y - p(6) : y, p(slim ? 24 : 32)), label, t.text); return slim ? y + p(18) : y; };
        bool changed = false;
        auto set = [&](auto &v, auto to) { v = to; changed = true; };
        if ((i = choice(right, row(0, "Appearance"), {"Light", "Dark"}, isDark)) >= 0) { set(isDark, i == 1); t = isDark ? dark : light; }
        for (int k = 0; k < 4; k++) if (waits[k] == autosave) cur = k;
        if ((i = choice(right, row(1, "Autosave"), {"Off", "5 s", "30 s", "5 min"}, cur)) >= 0) set(autosave, waits[i]);
        cur = -1;
        for (int k = 0; k < 4; k++) if (fabsf(sizes[k] - zoom) < .04f) cur = k;
        if ((i = choice(right, row(2, "Text size"), {"Small", "Normal", "Large", "Huge"}, cur)) >= 0) { setZoom(sizes[i]); changed = true; }
        if ((i = choice(right, row(3, "Grid lines"), {"Show", "Hide"}, !gridLines)) >= 0) set(gridLines, i == 0);
        if ((i = choice(right, row(4, "Keep first row visible"), {"On", "Off"}, !header)) >= 0) { set(header, i == 0); frozen() = header; top = 0; }
#ifndef __EMSCRIPTEN__
        if ((i = choice(right, row(5, "Check for updates"), {"Daily", "Never"}, !updates)) >= 0) set(updates, i == 0);
#endif
        text(ax + p(24), ay + h - p(44), fingers ? "Autosave needs a file with a name." : "Autosave writes to files that already have a name.", t.muted, 0, right);
        if (changed) { keep(); again = true; }
        if (clickX >= 0 && !hit(ax, ay, w, h)) { settings = false; again = true; }
    }
    bool again = false;
    void drawQuestion() {
        dim();
        bool unsaved = asking == New || asking == Open || asking == Quit;
        int w = std::min(p(420), x.w - (fingers ? p(16) : 0)), h = p(150), ax = (x.w - w) / 2, ay = std::max(0, (x.h - h) / 2), at = ax + w - p(20);
        popup(ax, ay, w, h);
        text(ax + p(24), ay + p(22), question, t.text, 0, ax + w, true);
        auto rows = fingers ? wrap(detail, w - p(44)) : vector<std::pair<u32, u32>>{{0, detail.size()}};
        for (size_t i = 0; i < rows.size(); i++) text(ax + p(24), ay + p(46) + (fingers ? i * p(18) : p(4)), string_view(detail).substr(rows[i].first, rows[i].second), t.muted, 0, ax + w - p(10));
        const char *yes = unsaved ? "Save" : asking == DeleteSheet ? "Delete" : asking == Recover ? "Recover" : "Replace", *labels[] = {yes, unsaved ? "Don't save" : nullptr, "Cancel"};
        for (int i = 0; i < 3; i++) {
            if (!labels[i]) continue;
            int k = textW(labels[i]) + p(28), y = ay + h - p(50);
            at -= k;
            round(at, y, k, p(32), p(8), i ? over(at, y, k, p(32)) ? t.edge : t.hover : t.accent, i ? 255 : over(at, y, k, p(32)) ? 220 : 255);
            text(at + p(14), midY(y, p(32)), labels[i], i ? t.text : t.bg);
            if (tapped(at, y, k, p(32))) { answer(i); again = true; return; }
            at -= p(8);
        }
    }
    void drawHelp() {
        static const char *rows[][2] = {
            {"Type or F2", "Edit cell"}, {"=", "Start a formula, then click cells to insert them"}, {"Enter / Tab", "Confirm and move down / right"}, {"Esc", "Cancel"},
            {"Ctrl+Arrows", "Jump to the edge of the data"}, {"Shift+Arrows", "Extend selection"}, {"Ctrl+G", "Go to cell"}, {"Ctrl+F, F3", "Find, find next"},
            {"Ctrl+Shift+L", "Filter by the current column"}, {"Ctrl+D", "Fill down (or drag the corner dot)"}, {"Ctrl+B, I, U", "Bold, italic, underline"}, {"Ctrl+Z, Ctrl+Y", "Undo, redo"},
            {"Ctrl+O, Ctrl+N", "Open, new"}, {"Ctrl+S, Ctrl+Shift+S", "Save, save as"}, {"Ctrl+PgUp / PgDn", "Previous / next sheet"}, {"Ctrl + / - / 0", "Zoom"}, {"Ctrl+,", "Settings"}, {"Ctrl+T", "Light / dark mode"},
#ifndef __EMSCRIPTEN__
            {"Ctrl+Q", "Quit"}
#endif
        };
        static const char *taps[][2] = {{"Tap twice", "Edit the cell"}, {"Round button, or hold", "Actions for what you selected"}, {"Drag the dots", "Extend the selection"}, {"Two fingers", "Zoom the sheet"}, {"Tap a letter", "Select the column, then drag its edge"}, {"= in a cell", "Start a formula, then tap cells"}};
        if (fingers) {
            int w = std::min(p(420), x.w - p(16)), h = std::size(taps) * p(46) + p(56), ax = (x.w - w) / 2, ay = std::max(0, (x.h - h) / 2);
            popup(ax, ay, w, h);
            text(ax + p(20), ay + p(16), "Gestures", t.accent, 0, 1 << 30, true);
            for (int i = 0; i < (int)std::size(taps); i++) text(ax + p(20), ay + p(46) + i * p(46), taps[i][0], t.text), text(ax + p(20), ay + p(65) + i * p(46), taps[i][1], t.muted, 0, ax + w - p(8));
            return;
        }
        int w = p(520), n = std::size(rows), h = n * p(26) + p(50), ax = std::max(0, (x.w - w) / 2), ay = std::max(0, (x.h - h) / 2);
        popup(ax, ay, w, h);
        text(ax + p(20), ay + p(14), "Keyboard shortcuts", t.accent, 0, 1 << 30, true);
        for (int i = 0; i < n; i++) { text(ax + p(20), ay + p(42) + i * p(26), chord(rows[i][0]), t.text); text(ax + p(190), ay + p(42) + i * p(26), rows[i][1], t.muted); }
    }

    void key(u32 k, bool ctrl, bool shift, bool alt) {
        if (k >= 0xffb0 && k <= 0xffb9) k = '0' + k - 0xffb0;
        else if (k >= 0xffaa && k <= 0xffaf) k = '*' + k - 0xffaa;
        else if (k >= 0xff95 && k <= 0xff9f) { static const u32 nav[] = {0xff50, 0xff51, 0xff52, 0xff53, 0xff54, 0xff55, 0xff56, 0xff57, 0, 0, 0xffff}; k = nav[k - 0xff95]; }
        if (k == 0xff8d) k = 0xff0d;
        if (k == 0xfe20) { k = 0xff09; shift = true; }
        if (!k || (k >= 0xffe1 && k <= 0xffee) || k == 0xff7f || (k >= 0xfe01 && k <= 0xfe11)) return;
        if (asking) { if (k == 0xff1b) answer(2); else if (k == 0xff0d) answer(0); return; }
        if (settings) { if (k == 0xff1b || k == 0xff0d || (ctrl && k == ',')) settings = false; else if (ctrl && k == 't') act(ToggleTheme); return; }
        if (help) { help = false; return; }
        if (palette) { palette = None; return; }
        if (smart) { smart = false; return; }
        u32 low = ctrl && k >= 'A' && k <= 'Z' ? k + 32 : k;
        if (!menu.empty()) {
            int n = menu.size();
            if (k == 0xff52 || k == 0xff54) { menuPick = (menuPick + (k == 0xff54 ? 1 : n - (menuPick >= 0))) % n; mx = my = -1; return; }
            Act a = k == 0xff0d && menuPick >= 0 ? menu[menuPick].act : None;
            chosen = menuPick;
            menu.clear();
            act(a);
            return;
        }
        if (ctrl && !alt) {
            Act a = None;
            switch (low) {
            case 's': a = shift ? SaveAs : Save; break;
            case 'o': a = Open; break;
            case 'n': a = New; break;
            case 'q': case 'w': a = Quit; break;
            case 'f': a = Find; break;
            case 'g': a = Goto; break;
            case 't': a = ToggleTheme; break;
            case ',': a = Settings; break;
            case 'j': a = Assistant; break;
            case '=': case '+': a = ZoomIn; break;
            case '-': a = ZoomOut; break;
            case '0': a = ZoomReset; break;
            }
            if (a) { if (a != ToggleTheme && a < ZoomIn) prompt = None; act(a); return; }
            if (low == 'v') { if (editing || prompt || typing) x.ask(now); else act(Paste); return; }
            Line &l = prompt ? ask : editing ? line : chatLine;
            if ((editing || prompt || (typing && l.a != l.b)) && (low == 'c' || low == 'x')) {
                if (l.a != l.b) { clip.clear(); clipText = l.s.substr(l.lo(), l.hi() - l.lo()); own(); if (low == 'x') l.insert(""); }
                return;
            }
        }
        string ch;
        if (!ctrl && k >= 0xfe50 && k <= 0xfe5b) { deadKey = k; return; }
        if (!ctrl) {
            u32 u = k >= 32 && k < 256 && k != 127 ? k : k >= 0x1000000 && k < 0x1110000 ? k - 0x1000000 : k == 0x20ac ? k : 0;
            if (deadKey && u) {
                static const std::pair<u32, const char *> marks[] = {{0xfe50, "aàeèiìoòuùAÀEÈIÌOÒUÙ"}, {0xfe51, "aáeéiíoóuúAÁEÉIÍOÓUÚyýYÝ"}, {0xfe52, "aâeêiîoôuûAÂEÊIÎOÔUÛ"}, {0xfe53, "nñNÑaãoõAÃOÕ"}, {0xfe57, "uüUÜaäeëiïoöAÄEËIÏOÖ"}, {0xfe5b, "cçCÇ"}};
                static const std::pair<u32, char> alone[] = {{0xfe50, '`'}, {0xfe51, '\''}, {0xfe52, '^'}, {0xfe53, '~'}, {0xfe57, '"'}, {0xfe5b, ','}};
                u32 was = 0;
                for (auto [d, m] : marks) if (d == deadKey) for (size_t i = 0, n = strlen(m); i < n;) { u32 a = decode({m, n}, i), b = decode({m, n}, i); if (a == u) was = b; }
                if (was) u = was;
                else for (auto [d, m] : alone) if (d == deadKey) { ch = m; if (u == ' ' || u == u32(m)) u = 0; }
            }
            if (u) ch += utf8(u);
        }
        deadKey = 0;
        if (prompt) {
            if (k == 0xff1b) { prompt = None; after = None; }
            else if (k == 0xff0d) accept();
            else if (k == 0xff09 && !list.empty()) { ask.set(list[std::max(0, pickItem)]); refresh(); }
            else if ((k == 0xff52 || k == 0xff54) && !list.empty()) pickItem = std::clamp(pickItem + (k == 0xff54 ? 1 : -1), 0, (int)list.size() - 1);
            else if (!ch.empty()) { ask.insert(ch); refresh(); }
            else if (ask.key(low, ctrl, shift)) refresh();
            return;
        }
        if (typing && !editing && !(ctrl && (low == 'z' || low == 'y'))) {
            if (k == 0xff1b) typing = false;
            else if (k == 0xff0d && !shift) sendChat();
            else if (k == 0xff0d || !ch.empty()) chatLine.insert(k == 0xff0d ? "\n" : ch);
            else if (k == 0xff55 || k == 0xff56) scrollChat(k == 0xff55 ? p(200) : -p(200));
            else chatLine.key(low, ctrl, shift);
            return;
        }
        int dv = (k == 0xff54) - (k == 0xff52), dk = (k == 0xff53) - (k == 0xff51);
        if (editing) {
            auto m = matches();
            if (k == 0xff1b) { editing = picking = false; return; }
            if (!m.empty() && dv) { pickItem = std::clamp(std::max(0, pickItem) + dv, 0, (int)m.size() - 1); return; }
            if (!m.empty() && (k == 0xff09 || (k == 0xff0d && pickItem >= 0))) { complete(m[std::clamp(pickItem, 0, (int)m.size() - 1)]); return; }
            if ((dv || dk) && quick && canPick()) {
                if (!picking) pr2 = r, pc2 = c, pr = r, pc = c;
                pickRef(std::clamp(pr2 + dv, 0, rowMax()), std::clamp(pc2 + dk, 0, MaxCols - 1), shift);
                return;
            }
            if (k == 0xff0d || k == 0xff09 || ((dv || dk) && quick && line.s[0] != '=') || (dv && !inBar)) {
                commit();
                if (k == 0xff0d) dv = shift ? -1 : 1;
                if (k == 0xff09) dk = shift ? -1 : 1;
                hop(dv, dk);
                return;
            }
            if (!ch.empty()) { picking = false; line.insert(ch); pickItem = -1; }
            else if (line.key(low, ctrl, shift)) { picking = false; pickItem = -1; }
            return;
        }
        if (held >= 0 && (k == 0xffff || k == 0xff08)) { act(ChartDelete); return; }
        if (held >= 0 && !ctrl) { held = -1; if (k == 0xff1b) return; }
        if (ctrl) switch (low) {
        case 'z': act(shift ? Redo : Undo); return;
        case 'y': act(Redo); return;
        case 'c': act(Copy); return;
        case 'x': act(Cut); return;
        case 'b': act(BoldText); return;
        case 'i': act(ItalicText); return;
        case 'u': act(UnderlineText); return;
        case 'd': act(FillDown); return;
        case 'a': act(SelectAll); return;
        case 'l': if (shift) act(filtered ? Unfilter : Filter); return;
        case 0xff55: case 0xff56: go((B.cur + (k == 0xff56 ? 1 : B.sheets.size() - 1)) % B.sheets.size()); return;
        }
        int v = shift ? r2 : r, h = shift ? c2 : c;
        if (dv || dk) {
            if (ctrl) { int j = jump(v, h, dv, dk); dv ? move(j, h, shift) : move(v, j, shift); }
            else hop(dv, dk, shift);
            if (dv < 0 && r2 < frozen()) top = 0;
        } else if (k == 0xff50) { move(ctrl ? 0 : v, 0, shift); if (ctrl) top = 0; }
        else if (k == 0xff57) { csv.finish(); move(ctrl ? std::max(0, rowCount() - 1) : v, std::max(0, colCount() - 1), shift); }
        else if (k == 0xff55 || k == 0xff56) { int n = rowsShown() - frozen(); if (k == 0xff55) n = -n; top = std::clamp(top + n, 0, rowMax()); move(v + n, h, shift); }
        else if (k == 0xff0d || k == 0xff09) hop(k == 0xff0d ? shift ? -1 : 1 : 0, k == 0xff09 ? shift ? -1 : 1 : 0);
        else if (k == 0xffbf) startEdit();
        else if (k == 0xffbe) act(Help);
        else if (k == 0xffc0) act(FindNext);
        else if (k == 0xffff || k == 0xff08) act(Clear);
        else if (k == 0xff1b) { if (cutting) { cutting = false; clip.clear(); } status.clear(); move(r, c); }
        else if (!ch.empty() && rowAt(r) >= 0) { status.clear(); editing_("", true); line.insert(ch); }
    }
    bool onHandle(int ax, int ay) const { return !editing && c1() >= left && abs(ax - colX(c1()) - colW(c1())) <= p(5) && abs(ay - rowY(r1()) - rowH()) <= p(5) && (r1() < frozen() || r1() >= top + frozen()); }
    int onEdge(int ax, int ay) const {
        if (ay < gridY() || ay >= gridY() + headH()) return -1;
        if (fingers) return r1() >= rowMax() && c1() < MaxCols - 1 && c1() >= left && abs(colX(c1()) + colW(c1()) - ax) <= u(18) ? c1() : -1;
        for (int k = left, e = headW() - ox; k < MaxCols && e < x.w; k++) if (abs((e += colW(k)) - ax) <= p(4)) return k;
        return -1;
    }
    bool inGrid(int ay) const { return ay >= gridY() && ay < footY(); }
    void scrollChat(int d) { chatScroll = std::clamp(chatScroll + d, 0, std::max(0, chatScroll + std::max(0, chatTop))); }
    void press(int b, bool shift, bool ctrl) {
        bool inChat = chat && mx >= x.w - side() && my >= bar() && menu.empty() && !prompt && !help && !settings && !asking && !palette;
        if (inChat && (b == 4 || b == 5)) { scrollChat((b == 4 ? p(20) : -p(20)) * x.lines); return; }
        if (inChat && b != 1) return;
        if (b >= 4 && b <= 7) {
            if (!menu.empty() || settings || asking || help || palette) return;
            if (ctrl) { setZoom(zoom + (b == 4 ? .1f : -.1f)); return; }
            if (!list.empty() && prompt) { pickItem = std::clamp(pickItem + (b == 5 ? 1 : -1), 0, (int)list.size() - 1); return; }
            bool side = b > 5 || shift;
            int d = b == 5 || b == 7 ? 1 : -1;
            if (side) left = std::clamp(left + d, 0, MaxCols - 1);
            else top = std::clamp(top + d * x.lines, 0, std::max(top, spanRows() - rowsShown() / 2) + (filtered ? 0 : 3));
            if (filtered) top = std::min(top, std::max(0, rowCount() - 1 - frozen()));
            return;
        }
        if (b != 1 && b != 3) return;
        int near = fingers ? u(24) : 5;
        clicks = b == 1 && now - lastClick < 350 && abs(mx - clickX0) < near && abs(my - clickY0) < near ? clicks + 1 : 1;
        lastClick = now;
        clickX0 = mx, clickY0 = my;
        if (fingers) {
            status.clear();
            if (b == 3 && (editing || prompt || typing) && menu.empty() && !asking) {
                menu = {{"Paste", "", Paste}, {"Select all", "", SelectAll}, {"Copy", "", Copy}, {"Cut", "", Cut}};
                menuX = mx, menuY = my, menuPick = -1;
                return;
            }
            if (b == 1 && editing && hintH && menu.empty() && over(hintX, hintY, hintW, hintH)) { complete(matches()[std::clamp((my - hintY - p(6)) / p(38), 0, int(matches().size()) - 1)]); return; }
        }
        if (inChat) { commit(); typing = !fingers || (my >= chatIn && my < x.h - p(52)); clickX = mx; clickY = my; return; }
        if (inGrid(my) && menu.empty()) typing = false;
        bool pop = !menu.empty() || prompt || help || settings || asking || palette || smart;
        if (pop && fingers) lastClick = now - 1000;
        if (!pop && b == 1 && fab() && over(fabX() - u(4), fabY() - u(4), u(58), u(58))) { lastClick = now - 1000; openDeck(); return; }
        if (pop || !inGrid(my)) { if (b == 1 || pop) { clickX = mx; clickY = my; } if (b == 3) { menu.clear(); altX = mx; altY = my; } return; }
        int hw = headW(), y0 = gridY() + headH(), sx, sy, sl;
        if (fingers && b == 1 && clicks > 1 && !editing && held < 0 && my >= y0 && mx >= hw) { startEdit(); return; }
        if (b == 1 && !fingers) {
            thumb(true, sx, sy, sl);
            if (mx >= sx - p(4) && my > y0) { grab = my >= sy && my < sy + sl ? my - sy : sl / 2; drag = ScrollV; motion(); return; }
            thumb(false, sx, sy, sl);
            if (my >= sy - p(3) && mx > hw) { grab = mx >= sx && mx < sx + sl ? mx - sx : sl / 2; drag = ScrollH; motion(); return; }
            if (int e = onEdge(mx, my); e >= 0) {
                if (clicks > 1) { fit(B.sheets[B.cur], e); return; }
                drag = Sizing, dragCol = e, dragX = mx, dragW = colW(e);
                return;
            }
        }
        if (int e = fingers && b == 1 && clicks > 1 ? onEdge(mx, my) : -1; e >= 0) { fit(B.sheets[B.cur], e); return; }
        if (!editing && pickChart(b)) return;
        held = -1;
        int v = hitRow(my), k = hitCol(mx);
        if (editing && b == 1 && my >= y0 && mx >= hw) {
            if (v == r && k == c && !inBar) { clickX = mx; clickY = my; return; }
            if (canPick()) { pickRef(v, k, shift && picking); drag = Picking; return; }
        }
        commit();
        if (b == 1 && !fingers && onHandle(mx, my)) { drag = Filling; fr = r1(), fc = c1(); return; }
        if (b == 3 && v >= r0() && v <= r1() && k >= c0() && k <= c1() && my >= y0 && mx >= hw) {}
        else if (my < y0 && mx < hw) { act(SelectAll); return; }
        else if (my < y0) { if (b == 3 && k >= c0() && k <= c1() && r1() >= rowMax()) {} else { if (!shift) c = k; c2 = k; r = 0; r2 = rowMax(); } drag = SelCols; }
        else if (mx < hw) { if (b == 3 && v >= r0() && v <= r1() && c1() >= MaxCols - 1) {} else { if (!shift) r = v; r2 = v; c = 0; c2 = MaxCols - 1; } drag = SelRows; }
        else {
            move(v, k, shift);
            if (clicks > 1 && b == 1) { startEdit(); return; }
            drag = Selecting;
        }
        if (b == 3) {
            drag = Idle;
            if (fingers) { openDeck(); return; }
            choices(my < y0, my >= y0 && mx < hw);
            menuX = mx, menuY = my;
        }
    }
    void choices(bool cols, bool rows) {
        if (cols) menu = {{"Sort A to Z", "", SortUp}, {"Sort Z to A", "", SortDown}, {filtered ? "Clear filter" : "Filter", "Ctrl+Shift+L", filtered ? Unfilter : Filter}, {"-Insert left", "", ColLeft}, {"Insert right", "", ColRight}, {"Delete", "", ColDelete}};
        else if (rows) menu = {{"Insert above", "", RowAbove}, {"Insert below", "", RowBelow}, {"Delete", "", RowDelete}};
        else menu = {{"Cut", "Ctrl+X", Cut}, {"Copy", "Ctrl+C", Copy}, {"Paste", "Ctrl+V", Paste}, {"-Fill color", "", FillColor}, {"Text color", "", TextColor}, {"Style", "", StyleMenu}, {"Borders", "", BorderMenu}, {"Number format", "", FormatMenu}, {"-Clear", "Del", Clear}};
        if (!cols && !rows && !one()) menu.insert(menu.end() - 1, {{"-Merge cells", "", MergeCells}, {"Insert chart", "", AddChart}});
        else if (!cols && !rows && r0() + c0() != r1() + c1()) menu.insert(menu.end() - 1, {"-Split cells", "", SplitCells});
        menuPick = -1;
    }
    int clickX0 = 0, clickY0 = 0, tap = 0, tapX = 0, tapY = 0;
    u32 tapAt = 0;
    bool motion() {
        int v = hitRow(my), k = hitCol(std::max(mx, headW())), y0 = gridY() + headH(), sx, sy, sl;
        switch (drag) {
        case Sizing: {
            auto &w = B.sheets[B.cur].width;
            if (dragCol >= (int)w.size()) w.resize(dragCol + 1);
            w[dragCol] = std::clamp(int((dragW + mx - dragX) / gs), 20, 2000);
            return true;
        }
        case ScrollV: thumb(true, sx, sy, sl); top = std::clamp<double>(double(my - grab - y0) / std::max(1, footY() - y0 - p(12) - sl) * (spanRows() - rowsShown()), 0, std::max(0, spanRows() - rowsShown())); oy = 0; return true;
        case ScrollH: thumb(false, sx, sy, sl); left = std::clamp(int(double(mx - grab - headW()) / std::max(1, x.w - headW() - p(12) - sl) * (spanCols() - 10)), 0, spanCols() - 10); return true;
        case Moving: case Stretching:
            if (Chart *h = chosen_()) {
                if (drag == Moving) place(*h, mx - dragX, my - dragW);
                else { auto [ax, ay] = corner(*h); h->w = std::clamp(int((mx - ax + dragX) / gs), 160, 4000), h->h = std::clamp(int((my - ay + dragW) / gs), 120, 4000); }
            }
            return true;
        case Selecting:
            if (my < y0 && top) v = top + frozen() - 1;
            move(v, k, true);
            return true;
        case SelCols: c2 = k; return true;
        case SelRows: r2 = v; return true;
        case Picking: pickRef(v, k, true); return true;
        case Filling: {
            fr = r1(), fc = c1();
            int down = v > r1() ? v - r1() : v < r0() ? r0() - v : 0, side = k > c1() ? k - c1() : k < c0() ? c0() - k : 0;
            if (down * 1 >= side && down) fr = v; else if (side) fc = k;
            return true;
        }
        default: break;
        }
        x.point(onEdge(mx, my) >= 0 && !prompt && menu.empty() ? 1 : (my < bar() ? mx > p(86) && mx < barEnd : chat && mx >= wide() + p(12) && my >= chatIn && my < x.h - p(52)) ? 2 : 0);
        return true;
    }
    void release() {
        if (!menu.empty() && abs(mx - clickX0) + abs(my - clickY0) > p(8) && over(menuX, menuY, menuW(), menuH()) && menuAt(my) >= 0) { clickX = mx; clickY = my; }
        if ((drag == Moving || drag == Stretching) && chosen_()) {
            Chart now = *chosen_();
            *chosen_() = dragged;
            if (now.c != dragged.c || now.r != dragged.r || now.dx != dragged.dx || now.dy != dragged.dy || now.w != dragged.w || now.h != dragged.h) tune([&](Chart &h) { h = now; });
        }
        if (drag == Filling && (fr != r1() || fc != c1())) {
            int a0 = r0(), b0 = c0(), a1 = r1(), b1 = c1();
            fill(a0, b0, a1, b1, fr, fc);
            r = std::min(a0, fr), r2 = std::max(a1, fr), c = std::min(b0, fc), c2 = std::max(b1, fc);
        }
        drag = Idle;
    }
    void handle(Event &e) {
        int type = e.b[0] & 127, px = mx, py = my;
        if (type >= 2 && type <= 6) { now = e.at<u32>(4); if (type > 2 || !fingers) mx = e.at<i16>(24), my = e.at<i16>(26); }
        u16 state = e.at<u16>(28);
        if (type == 6 && e.b[1] && drag == Idle) { mx = px, my = py; return; }
        if (type == 4 && fingers && my < footY()) keys = false;
        if (type == 4) fromDeck = false;
        bool echo = now - tapAt < 50 && abs(mx - tapX) + abs(my - tapY) < 5;
        if (echo && ((type == 4 && e.b[1] == tap) || (type == 2 && !menu.empty()))) return;
        if ((type == 4 || type == 5) && (e.b[1] == 1 || e.b[1] == 3)) tap = e.b[1], tapAt = now, tapX = mx, tapY = my;
        if (type == 2) {
            bool was = editing;
            u32 k = x.sym(e.b[1], state);
            key(k, state & 4, state & 1, state & 8);
            keys = keys ? k != 0xff1b : was && !editing && (k == 0xff0d || k == 0xff09);
        }
        else if (type == 4) press(e.b[1], state & 1, state & 4);
        else if (type == 5) { if (e.b[1] == 1) { if (mx != px || my != py) motion(); release(); } }
        else if (type == 6) motion();
        else if (type == 12) x.shown.clear();
        else if (type == 22) { x.w = std::max<int>(1, e.at<u16>(20)); x.h = std::max<int>(1, e.at<u16>(22)); if (fingers && (editing || keys)) reveal(r, c); }
        else if (type == 29) { owner = false; clip.clear(); }
        else if (type == 30) x.offer(e, clipText);
        else if (type == 31 || type == 28) { if (auto s = x.receive(e)) fingers && owner && !clip.empty() && !editing && !prompt && !typing ? paste(vector(clip), true) : s->empty() ? say("Nothing to paste") : pasted(std::move(*s)); }
        else if (type == 33 && x.closing(e)) act(Quit);
        else if (type == 34) x.loadKeys();
#ifdef __EMSCRIPTEN__
        else if (type == 120) pan(e.at<i16>(24), e.at<i16>(26));
        else if (type == 121) {
            mx = e.at<i16>(24), my = e.at<i16>(26);
            if (!e.b[1]) { onTabs = my >= footY(); hold(); web.held = grabbed; }
            else { if (drag != Idle) release(); if (!inGrid(my) || !menu.empty() || chat || palette || smart) mx = my = -1; }
        }
        else if (type == 122) { onTabs = false; mx = e.at<i16>(24), my = e.at<i16>(26); if (u32 f = e.at<u32>(8)) pinch(f / 65536.f); else keep(); }
        else if (type == 126) { if (e.b[1]) act(Open); else openFile(x.file()); }
        else if (type == 125) say("Cannot open that file");
        else if (type == 123 && !asking) { known = x.recent(); if (!known.empty()) confirm(Recover, "Recover your unsaved changes?", (known[0].name + " was open when Rulo closed.").c_str()); }
#endif
#ifdef __APPLE__
        else if (type == 126) {
            string f = std::move(x.files.front());
            x.files.pop_front();
            if (B.path.empty() && B.undo.empty()) openFile(f);
            else {
                string me = selfPath(), out;
                Job::run({"open", "-n", "-a", me.substr(0, me.find(".app/") + 4), f}, out);
            }
        }
#endif
        else if (type == 127) { base = std::clamp(x.dpi(), 1.f, 4.f); setZoom(zoom); }
    }
    int run() {
        if (!x.open()) { fputs("rulo: cannot open a window\n", stderr); return 1; }
        if (!loadFont()) { fputs("rulo: no TrueType font found\n", stderr); return 1; }
        string pref = slurp(config());
        auto option = [&](const string &k) { size_t i = pref.starts_with(k + " ") ? 0 : pref.find("\n" + k + " "); if (i != string::npos && i) i++; return i == string::npos ? string() : pref.substr(i + k.size() + 1, pref.find('\n', i) - i - k.size() - 1); };
        isDark = option("theme") == "dark";
        t = isDark ? dark : light;
        autosave = std::clamp(atoi(option("autosave").c_str()), 0, 3600);
        gridLines = option("grid") != "0";
        header = option("header") != "0";
        updates = option("updates") != "0";
        agent.kind = std::clamp(atoi(option("agent").c_str()), 0, 3);
        agent.model = option("model"), agent.effort = option("effort"), agent.web = option("web") == "1", agent.url = option("address");
#ifdef __EMSCRIPTEN__
        updates = false;
        agent.kind = std::max<int>(agent.kind, Agent::Anthropic);
        fingers = x.touch();
#endif
        agent.home = config().substr(0, config().rfind('/'));
        agent.run = [this](const string &n, const Json &a, bool &ok) { return onTool(n, a, ok); };
        base = std::clamp(x.dpi(), 1.f, 4.f);
        if (const char *s = getenv("RULO_SCALE")) base = std::clamp(atof(s), .5, 4.);
        setZoom(option("zoom").empty() ? 1 : atof(option("zoom").c_str()));
        x.w = 1200 * base, x.h = 760 * base;
        if (csv.buf) csv.more(1);
        x.create("rulo", t.bg);
        int sheet = B.cur;
        reset();
        B.cur = sheet;
        live.open();
        morePath();
#if defined _WIN32 || defined __APPLE__
        x.refresh = [this] { Event e; while (x.next(e, 0)) handle(e); draw(); };
#endif
        checkUpdate();
        bool dirty = true;
        while (running && !x.dead) {
            Event e;
            bool any = false;
            int wait = tick();
#ifdef __EMSCRIPTEN__
            if (int d = draft(); d >= 0 && (wait < 0 || d < wait)) wait = d;
#endif
            x.also = {live.fd, agent.job.fd, check.fd, install.fd};
            bool pulse = chat && agent.busy();
            if (pulse && (wait < 0 || wait > 100)) wait = 100;
            while (x.next(e, any || dirty || csv.buf ? 0 : wait)) { handle(e); any = true; if ((e.b[0] & 127) == 4 || (e.b[0] & 127) == 5) break; }
            if (service() || wait == 30 || pulse) dirty = true;
            if (any || dirty) { draw(); dirty = false; }
            if (csv.buf) { csv.more(); if (!csv.buf) { Csv::touchAll(); } dirty = true; }
        }
        reap(true);
        live.close();
        agent.job.stop();
        return 0;
    }
};
inline int window() { static App a; return a.run(); }
