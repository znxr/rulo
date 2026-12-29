#pragma once
#include "font.hpp"
#include "mcp.hpp"

struct Display {
    int w = 1200, h = 760, cursor = -1, lines = 3, wide = 0;
    bool dead = false;
    std::array<int, 4> also{-1, -1, -1, -1};
    vector<u32> shown, out;
    int taken = 0;
    bool typing = false;
    Event last{};
    Web::File got{};

    bool open() {
        Mcp all;
        all.pinned = true;
        MAIN_THREAD_EM_ASM({ Rulo.tools(UTF8ToString($0)) }, ("[" + all.list() + "]").c_str());
        return true;
    }
    float dpi() const { return MAIN_THREAD_EM_ASM_DOUBLE({ return devicePixelRatio * Rulo.grow }); }
    void create(const string &title, u32) {
        int size = MAIN_THREAD_EM_ASM_INT({ return Rulo.size() });
        w = size >> 16, h = size & 65535;
        setTitle(title);
        point(0);
    }
    bool next(Event &e, int timeout) {
        std::unique_lock g(web.lock);
        auto ready = [] { return !web.events.empty(); };
        if (timeout < 0) web.knock.wait(g, ready);
        else if (!web.knock.wait_for(g, std::chrono::milliseconds(timeout), ready)) return false;
        memcpy(last.b, web.events.front().b, 32);
        web.events.pop_front();
        taken++;
        e = last;
        lines = e.b[2];
        return true;
    }
    template <class F> bool serve(F run) {
        std::deque<Web::Call> calls;
        { std::lock_guard g(web.lock); calls.swap(web.calls); }
        for (auto &c : calls) {
            bool ok = false;
            string text = run(c.name, parseJson(c.args), ok);
            MAIN_THREAD_EM_ASM({ Rulo.answer($0, UTF8ToString($1), $2) }, c.id, text.c_str(), ok);
        }
        return !calls.empty();
    }
    string file() {
        std::unique_lock g(web.lock);
        if (web.files.empty()) return "";
        auto &f = got = std::move(web.files.front());
        web.files.pop_front();
        g.unlock();
        string path = "/files/" + f.name;
        int fd = ::open(path.c_str(), O_CREAT | O_WRONLY | O_TRUNC, 0644);
        for (size_t i = 0; fd >= 0 && i < f.size;) { ssize_t n = write(fd, f.data + i, f.size - i); if (n <= 0) break; i += n; }
        if (fd >= 0) close(fd);
        free(f.data);
        return path;
    }
    bool waiting() { std::lock_guard g(web.lock); return !web.files.empty(); }
    void opened() { MAIN_THREAD_EM_ASM({ Rulo.opened($0) }, got.id); }
    void forget() { std::lock_guard g(web.lock); for (auto &f : web.files) free(f.data); web.files.clear(); }
    vector<Web::Known> recent() { std::lock_guard g(web.lock); return web.recent; }
    void recall(const string &id) { MAIN_THREAD_EM_ASM({ Rulo.recall(UTF8ToString($0)) }, id.c_str()); }
    bool bound() { return MAIN_THREAD_EM_ASM_INT({ return Rulo.bound() }); }
    void pick() { MAIN_THREAD_EM_ASM({ Rulo.pick() }); }
    bool touch() { return MAIN_THREAD_EM_ASM_INT({ return Rulo.touch }); }
    void board(bool on) {
        if (std::exchange(typing, on) != on) MAIN_THREAD_EM_ASM({ Rulo.board($0) }, on);
        web.drawn = taken;
    }
    void setTitle(const string &t) { MAIN_THREAD_EM_ASM({ Rulo.title(UTF8ToString($0)) }, t.c_str()); }
    void point(int c) {
        if (c == cursor) return;
        cursor = c;
        MAIN_THREAD_EM_ASM({ Rulo.point($0) }, c);
    }
    void image(const vector<u32> &px) {
        int a = 0, z = h;
        if (shown.size() == px.size() && wide == w) {
            auto same = [&](int y) { return !memcmp(&px[size_t(y) * w], &shown[size_t(y) * w], size_t(w) * 4); };
            while (a < z && same(a)) a++;
            while (z > a && same(z - 1)) z--;
        }
        if (a == z) return;
        size_t from = size_t(a) * w, n = size_t(z - a) * w;
        out.resize(n);
        for (size_t i = 0; i < n; i++) { u32 c = px[from + i]; out[i] = 0xff000000 | (c & 0xff00) | c >> 16 & 255 | (c & 255) << 16; }
        MAIN_THREAD_EM_ASM({ Rulo.paint($0, $1, $2, $3, $4) }, out.data(), w, h, a, z - a);
        shown = px, wide = w;
    }
    void own(const string &text, u32) { MAIN_THREAD_EM_ASM({ Rulo.copy(UTF8ToString($0)) }, text.c_str()); }
    void ask(u32) {
        std::unique_lock g(web.lock);
        bool here = !web.pasted.empty();
        g.unlock();
        if (here) web.push(31);
        else MAIN_THREAD_EM_ASM({ Rulo.paste() });
    }
    void offer(const Event &, const string &) {}
    std::optional<string> receive(const Event &) { std::lock_guard g(web.lock); return std::exchange(web.pasted, ""); }
    bool closing(const Event &) const { return true; }
    void loadKeys() {}
    u32 sym(u8, u16) const { return last.at<u32>(8); }
};

extern "C" {
EMSCRIPTEN_KEEPALIVE void web_event(int type, int detail, int x, int y, int state, int key, int count) { web.push(type, detail, x, y, state, key, count); }
EMSCRIPTEN_KEEPALIVE int web_idle() { emscripten_main_thread_process_queued_calls(); return web.drawn == web.sent; }
EMSCRIPTEN_KEEPALIVE int web_held() { return web.held; }
EMSCRIPTEN_KEEPALIVE void web_text(char *s) { { std::lock_guard g(web.lock); web.pasted = s; } free(s); }
EMSCRIPTEN_KEEPALIVE void web_file(char *name, char *data, size_t n, int id, int flags, char *as) { { std::lock_guard g(web.lock); web.files.push_back({name, data, n, id, flags, as}); } free(name), free(as); web.push(126, flags & 1); }
EMSCRIPTEN_KEEPALIVE void web_recent(char *s, int offer) {
    vector<Web::Known> all;
    std::istringstream in(s);
    for (Web::Known k; std::getline(in, k.id, '\t') && std::getline(in, k.name, '\t') && std::getline(in, k.hint);) all.push_back(k);
    { std::lock_guard g(web.lock); web.recent = std::move(all); }
    free(s);
    if (offer) web.push(123);
}
EMSCRIPTEN_KEEPALIVE void web_call(int id, char *name, char *args) { { std::lock_guard g(web.lock); web.calls.push_back({id, name, args}); } free(name), free(args); web.push(124); }
EMSCRIPTEN_KEEPALIVE void web_reply(int id, char *s) { { std::lock_guard g(web.lock); web.replies[id] = s; } free(s); web.push(124); }
}
