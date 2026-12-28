#pragma once
#include "font.hpp"
#include <functional>

struct Display {
    HWND win = nullptr;
    int w = 1200, h = 760, cursor = -1, lines = 3;
    bool dead = false, owning = false, nested = false;
    std::array<int, 4> also{-1, -1, -1, -1};
    vector<u32> shown;
    std::function<void()> refresh;

    std::deque<Event> queue;
    Event last{};
    HCURSOR cursors[3]{};
    HANDLE knock = CreateEventA(nullptr, false, false, nullptr);
    int listening = -1, wheel[2]{};
    u32 caption = ~0u;
    wchar_t half = 0;
    string pasted;

    template <class T> static void put(Event &e, int at, T v) { memcpy(e.b + at, &v, sizeof v); }
    static u16 mods() { auto on = [](int k) { return GetKeyState(k) < 0; }; return on(VK_SHIFT) | on(VK_CONTROL) << 2 | on(VK_MENU) << 3; }
    void push(u8 type, u8 detail = 0, int ax = 0, int ay = 0, u16 state = mods(), u32 key = 0) {
        Event e{{type, detail, 3}};
        put<u32>(e, 4, GetMessageTime());
        put<u32>(e, 8, key);
        put<i16>(e, 24, ax);
        put<i16>(e, 26, ay);
        put<u16>(e, 28, state);
        queue.push_back(e);
    }
    void press(u32 key, u16 state = mods()) {
        POINT p;
        GetCursorPos(&p);
        ScreenToClient(win, &p);
        push(2, 0, p.x, p.y, state, key);
    }
    bool special(WPARAM k) {
        static const std::pair<int, u32> keys[] = {{VK_BACK, 0xff08}, {VK_TAB, 0xff09}, {VK_RETURN, 0xff0d}, {VK_ESCAPE, 0xff1b}, {VK_HOME, 0xff50}, {VK_LEFT, 0xff51}, {VK_UP, 0xff52}, {VK_RIGHT, 0xff53}, {VK_DOWN, 0xff54}, {VK_PRIOR, 0xff55}, {VK_NEXT, 0xff56}, {VK_END, 0xff57}, {VK_INSERT, 0xff63}, {VK_DELETE, 0xffff}};
        for (auto [vk, key] : keys) if (int(k) == vk) { press(key); return true; }
        if (k >= VK_F1 && k <= VK_F12) { press(0xffbe + k - VK_F1); return true; }
        if ((mods() & 12) != 4) return false;
        u32 c = MapVirtualKeyA(k, MAPVK_VK_TO_CHAR) & 0xffff;
        if (c >= 'A' && c <= 'Z') c += 32;
        if (c > 32) press(c);
        return c > 32;
    }
    LRESULT on(UINT m, WPARAM a, LPARAM b) {
        int ax = i16(LOWORD(b)), ay = i16(HIWORD(b));
        switch (m) {
        case WM_CLOSE: push(33); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: ValidateRect(win, nullptr); push(12); if (nested && refresh) refresh(); return 0;
        case WM_ENTERSIZEMOVE: nested = true; return 0;
        case WM_EXITSIZEMOVE: nested = false; return 0;
        case WM_SIZE:
            if (a == SIZE_MINIMIZED) return 0;
            push(22);
            put<u16>(queue.back(), 20, LOWORD(b));
            put<u16>(queue.back(), 22, HIWORD(b));
            if (nested && refresh) refresh();
            return 0;
        case WM_DPICHANGED: {
            auto r = (RECT *)b;
            push(127);
            SetWindowPos(win, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_LBUTTONDOWN: SetCapture(win); push(4, 1, ax, ay); return 0;
        case WM_RBUTTONDOWN: push(4, 3, ax, ay); return 0;
        case WM_LBUTTONUP: push(5, 1, ax, ay); ReleaseCapture(); return 0;
        case WM_RBUTTONUP: push(5, 3, ax, ay); return 0;
        case WM_MOUSEMOVE: push(6, 0, ax, ay); return 0;
        case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL: {
            bool side = m == WM_MOUSEHWHEEL;
            POINT p{ax, ay};
            ScreenToClient(win, &p);
            int &sum = wheel[side];
            int unit = side ? WHEEL_DELTA : WHEEL_DELTA / 3, n = (sum += GET_WHEEL_DELTA_WPARAM(a)) / unit;
            if (!n) return 0;
            sum -= n * unit;
            push(4, side ? n > 0 ? 7 : 6 : n > 0 ? 4 : 5, p.x, p.y);
            queue.back().b[2] = u8(std::min(abs(n), 60));
            return 0;
        }
        case WM_KEYDOWN: case WM_SYSKEYDOWN:
            if (m == WM_SYSKEYDOWN && (a < VK_PRIOR || a > VK_DOWN)) break;
            special(a);
            return 0;
        case WM_CHAR: {
            u32 c = u32(a);
            if (IS_HIGH_SURROGATE(c)) { half = wchar_t(c); return 0; }
            if (IS_LOW_SURROGATE(c)) c = 0x10000 + ((half - 0xd800) << 10) + (c - 0xdc00);
            if (c >= 32 && c != 127) press(c < 256 ? c : 0x1000000 | c, mods() & 1);
            return 0;
        }
        case WM_SETCURSOR: if (LOWORD(b) == HTCLIENT) { SetCursor(cursors[std::max(cursor, 0)]); return 1; } break;
        case WM_DESTROYCLIPBOARD: if (!owning) push(29); return 0;
        }
        return DefWindowProcW(win, m, a, b);
    }
    static LRESULT CALLBACK proc(HWND hwnd, UINT m, WPARAM a, LPARAM b) {
        if (m == WM_NCCREATE) { auto d = (Display *)((CREATESTRUCTW *)b)->lpCreateParams; d->win = hwnd; SetWindowLongPtrW(hwnd, GWLP_USERDATA, LONG_PTR(d)); }
        auto d = (Display *)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
        return d ? d->on(m, a, b) : DefWindowProcW(hwnd, m, a, b);
    }
    bool next(Event &e, int timeout) {
        for (MSG m; !nested && PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) {
            bool ctrl = m.message == WM_KEYDOWN && (mods() & 12) == 4;
            if (!ctrl) TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        if (queue.empty() && timeout) {
            if (also[0] != listening) WSAEventSelect(listening = also[0], knock, FD_ACCEPT);
            bool jobs = also[1] >= 0 || also[2] >= 0 || also[3] >= 0;
            MsgWaitForMultipleObjectsEx(1, &knock, jobs && (timeout < 0 || timeout > 20) ? 20 : DWORD(timeout), QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        }
        if (queue.empty()) return false;
        e = last = queue.front();
        queue.pop_front();
        lines = e.b[2];
        return true;
    }
    bool open() {
        LPCSTR shapes[] = {IDC_ARROW, IDC_SIZEWE, IDC_IBEAM};
        for (int i = 0; i < 3; i++) cursors[i] = LoadCursorA(nullptr, shapes[i]);
        return true;
    }
    float dpi() const { return (win ? GetDpiForWindow(win) : GetDpiForSystem()) / 96.f; }
    static std::wstring wide(string_view s) {
        std::wstring o(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0), 0);
        MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), o.data(), int(o.size()));
        return o;
    }
    void create(const string &title, u32) {
        HINSTANCE me = GetModuleHandleW(nullptr);
        WNDCLASSEXW c{sizeof c};
        c.lpfnWndProc = proc, c.hInstance = me, c.lpszClassName = L"rulo";
        c.hIcon = LoadIconW(me, MAKEINTRESOURCEW(1));
        RegisterClassExW(&c);
        RECT r{0, 0, w, h}, area;
        AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, false, 0, GetDpiForSystem());
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
        int ow = std::min(r.right - r.left, area.right - area.left), oh = std::min(r.bottom - r.top, area.bottom - area.top);
        CreateWindowExW(0, L"rulo", wide(title).c_str(), WS_OVERLAPPEDWINDOW, area.left + (area.right - area.left - ow) / 2, area.top + (area.bottom - area.top - oh) / 2, ow, oh, nullptr, nullptr, me, this);
        GetClientRect(win, &r);
        w = r.right, h = r.bottom;
        point(0);
        ShowWindow(win, SW_SHOWDEFAULT);
    }
    void setTitle(const string &t) { SetWindowTextW(win, wide(t).c_str()); }
    void point(int c) {
        if (c == cursor) return;
        cursor = c;
        SetCursor(cursors[c]);
    }
    void image(const vector<u32> &px) {
        if (px.size() != size_t(w) * h) return;
        int a = 0, z = h;
        if (shown.size() == px.size()) {
            auto same = [&](int y) { return !memcmp(&px[size_t(y) * w], &shown[size_t(y) * w], size_t(w) * 4); };
            while (a < z && same(a)) a++;
            while (z > a && same(z - 1)) z--;
        }
        if (a < z) {
            BITMAPINFO i{{sizeof i.bmiHeader, w, a - z, 1, 32, BI_RGB}};
            HDC dc = GetDC(win);
            SetDIBitsToDevice(dc, 0, a, w, z - a, 0, 0, 0, z - a, &px[size_t(a) * w], &i, DIB_RGB_COLORS);
            ReleaseDC(win, dc);
        }
        if (u32 c = px[0] & 0xffffff; c != caption) {
            caption = c;
            BOOL dark = (c >> 8 & 255) < 128;
            COLORREF bar = RGB(c >> 16, c >> 8, c);
            DwmSetWindowAttribute(win, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof dark);
            DwmSetWindowAttribute(win, DWMWA_CAPTION_COLOR, &bar, sizeof bar);
        }
        shown = px;
    }
    bool clipboard() { for (int i = 0; i < 20; i++) { if (OpenClipboard(win)) return true; Sleep(5); } return false; }
    void own(const string &text, u32) {
        if (!clipboard()) return;
        string crlf;
        for (char c : text) { if (c == '\n') crlf += '\r'; crlf += c; }
        std::wstring s = wide(crlf);
        owning = true;
        EmptyClipboard();
        owning = false;
        if (HGLOBAL m = GlobalAlloc(GMEM_MOVEABLE, s.size() * 2 + 2)) {
            memcpy(GlobalLock(m), s.c_str(), s.size() * 2 + 2);
            GlobalUnlock(m);
            if (!SetClipboardData(CF_UNICODETEXT, m)) GlobalFree(m);
        }
        CloseClipboard();
    }
    void ask(u32) {
        pasted.clear();
        if (clipboard()) {
            if (HANDLE m = GetClipboardData(CF_UNICODETEXT)) {
                auto s = (const wchar_t *)GlobalLock(m);
                int n = int(wcsnlen(s, GlobalSize(m) / 2));
                pasted.resize(WideCharToMultiByte(CP_UTF8, 0, s, n, nullptr, 0, nullptr, nullptr));
                WideCharToMultiByte(CP_UTF8, 0, s, n, pasted.data(), int(pasted.size()), nullptr, nullptr);
                GlobalUnlock(m);
            }
            CloseClipboard();
        }
        push(31);
    }
    void offer(const Event &, const string &) {}
    std::optional<string> receive(const Event &) { return std::move(pasted); }
    bool closing(const Event &) const { return true; }
    void loadKeys() {}
    u32 sym(u8, u16) const { return last.at<u32>(8); }
};
