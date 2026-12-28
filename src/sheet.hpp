#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_set>
#include <vector>

using std::string, std::string_view, std::vector;
using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using u64 = uint64_t;
using i64 = int64_t;
#include "os.hpp"

constexpr int MaxCols = 16384, MaxRows = 100000000;

inline int cores() { static int n = std::clamp<int>(std::thread::hardware_concurrency(), 1, 8); return n; }
#ifdef __APPLE__
struct Thread {
    pthread_t id;
    template <class F> Thread(F f, int i) {
        pthread_attr_t a;
        pthread_attr_init(&a);
        pthread_attr_setstacksize(&a, 120 << 20);
        auto job = new auto([f, i] { f(i); });
        if (pthread_create(&id, &a, [](void *p) -> void * { auto j = (decltype(job))p; (*j)(); delete j; return nullptr; }, job)) { fputs("rulo: out of memory\n", stderr); _Exit(1); }
        pthread_attr_destroy(&a);
    }
    void join() { pthread_join(id, nullptr); }
};
#else
using Thread = std::thread;
#endif
template <class F> void parallel(int n, F f) {
    vector<Thread> t;
    for (int i = 1; i < n; i++) t.emplace_back(f, i);
    f(0);
    for (auto &x : t) x.join();
}
inline char *arena(size_t n) {
    static thread_local char *p = nullptr;
    static thread_local size_t left = 0, grow = 1 << 18;
    n = (n + 15) & ~size_t(15);
    if (n > left) {
        size_t size = std::max(n, grow);
        grow = std::min(grow * 4, size_t(64) << 20);
        p = (char *)mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (p == MAP_FAILED) { fputs("rulo: out of memory\n", stderr); _Exit(1); }
        left = size;
    }
    p += n;
    left -= n;
    return p - n;
}

enum Kind : u8 { Raw, Text, Form };
enum Fmt : u8 { General, Number, Money, Percent, Date, DateTime };
enum Style : u8 { Bold = 1, Left = 2, Center = 4, Right = 8, Italic = 16, Underline = 32, Strike = 64 };
enum Type : u8 { Nil, Num, Str, Bool, Err };

struct Value {
    Type t = Nil;
    u8 fmt = General;
    double n = 0;
    string s;
};
inline Value num(double n, u8 fmt = General) { return std::isfinite(n) ? Value{Num, fmt, n, {}} : Value{Err, 0, 0, "#NUM!"}; }
inline Value str(string s) { return {Str, 0, 0, std::move(s)}; }
inline Value boolean(bool b) { return {Bool, 0, double(b), {}}; }
inline Value err(const char *s) { return {Err, 0, 0, s}; }

struct Fn;
struct Area { int sh, c0, r0, c1, r1; };
struct Node {
    char op = 'e';
    double n = 0;
    string s;
    Area a{};
    const Fn *fn = nullptr;
    vector<Node> k;
    u8 fixed = 0;
};
struct Formula {
    string src;
    Value val, cached;
    Node root;
    u64 at = 0;
    u32 gen = 0;
    bool busy = false;
};
struct Cell {
    union { const char *s = nullptr; Formula *f; };
    u32 len = 0;
    u16 kind : 2 = Raw, fmt : 3 = General, dec : 4 = 2, style : 7 = 0;
    u16 look = 0;
    void dress(const Cell &o) { fmt = o.fmt, dec = o.dec, style = o.style, look = o.look; }
    bool plain() const { return !fmt && !style && !look; }
    string_view text() const { return kind == Form ? string_view(f->src) : string_view(s, len); }
};
struct Row {
    Cell *c = nullptr;
    u32 n = 0, cap = 0;
    Cell &at(u32 i) {
        if (i >= cap) {
            u32 m = std::max(i + 1, cap * 2);
            Cell *d = (Cell *)arena(m * sizeof(Cell));
            if (n) memcpy((void *)d, c, n * sizeof(Cell));
            for (u32 j = n; j < m; j++) d[j] = Cell{};
            c = d;
            cap = m;
        }
        if (i >= n) n = i + 1;
        return c[i];
    }
};
struct Look { u32 ink = 0, fill = 0; std::array<u32, 4> rim{}; auto operator<=>(const Look &) const = default; };
struct Stop { string type; double value = 0; u32 color = 0; };
struct Rule {
    vector<Area> on;
    string test;
    int priority = 0;
    bool stop = false;
    u8 style = 0;
    Look look;
    vector<Stop> scale{};
    Node root{};
    u32 gen = 0;
    u64 at = 0;
    vector<double> points{};
};
struct Series { string name; Area title{-1}, cat{-1}, val{-1}; u32 color = 0; };
struct Chart {
    enum { Column, Bar, Line, Pie };
    int kind = Column;
    bool stacked = false;
    string title;
    vector<Series> series;
    int r = 0, c = 0, dx = 0, dy = 0, w = 520, h = 300;
};
struct Sheet {
    string name;
    vector<Row> rows;
    vector<int> width;
    vector<u64> mod;
    int frozen = 0;
    vector<Rule> rules{};
    vector<Area> merged{};
    vector<Chart> charts{};
};
struct Edge {
    int sh, c0, c1, dsh, dc;
    auto operator<=>(const Edge &) const = default;
};
struct Step {
    enum { Swap, Rows, Cols, Order, Kit } k;
    int sh, r, c;
    Cell cell{};
    vector<u32> order{};
    u32 was = 0;
    std::shared_ptr<Sheet> kit{};
};
struct Book {
    vector<Sheet> sheets;
    vector<Look> looks{{}};
    int cur = 0;
    string path;
    char delim = ',';
    bool crlf = false, bom = false, comma = false, lossy = false, dirty = false, lined = false;
    u64 clock = 1, base = 1;
    size_t saved = 0;
    u32 gen = 1;
    std::set<Edge> edges;
    std::set<std::pair<int, int>> vol;
    vector<vector<Step>> undo, redo;
};
inline Book B;
inline std::atomic<bool> hasForm = false;
inline u16 lookId(Look l) {
    auto i = std::find(B.looks.begin(), B.looks.end(), l) - B.looks.begin();
    if (i == (i64)B.looks.size()) { if (i > 65535) return 0; B.looks.push_back(l); B.lined |= l.rim != Look{}.rim; }
    return i;
}

inline const Cell *find(int sh, int r, int c) {
    if (sh < 0 || sh >= (int)B.sheets.size() || r < 0 || c < 0) return nullptr;
    auto &rows = B.sheets[sh].rows;
    return r < (int)rows.size() && c < (int)rows[r].n ? &rows[r].c[c] : nullptr;
}
inline Cell get(int sh, int r, int c) { auto p = find(sh, r, c); return p ? *p : Cell{}; }

inline int days(int y, int m, int d) {
    y -= m <= 2;
    int era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400;
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468 + 25569;
}
inline void civil(int z, int &y, int &m, int &d) {
    z += 719468 - 25569;
    int era = (z >= 0 ? z : z - 146096) / 146097, doe = z - era * 146097;
    int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp + (mp < 10 ? 3 : -9);
    y = yoe + era * 400 + (m <= 2);
}
inline double dateOf(int y, int m, int d) {
    y += (m > 0 ? m - 1 : m - 12) / 12;
    m = ((m - 1) % 12 + 12) % 12 + 1;
    return days(y, m, 1) + d - 1;
}
inline int monthDays(int y, int m) { return m == 12 ? 31 : days(y, m + 1, 1) - days(y, m, 1); }
inline bool digit(char c) { return c >= '0' && c <= '9'; }
inline char up(char c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
inline bool alpha(char c) { return up(c) >= 'A' && up(c) <= 'Z'; }
inline bool word(char c) { return alpha(c) || digit(c) || c == '_' || c == '.' || c < 0; }
inline string upper(string_view s) { string o(s); for (char &c : o) c = up(c); return o; }

inline bool toNum(string_view s, double &out, u8 &fmt) {
    while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
    while (!s.empty() && s.back() == ' ') s.remove_suffix(1);
    fmt = General;
    if (s.empty() || s.size() > 40) return false;
    if (digit(s[0]) && s.size() < 16 && !B.comma) {
        static const double scale[] = {1, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12, 1e13, 1e14, 1e15};
        u64 m = 0;
        size_t i = 0, dot = 0;
        for (; i < s.size(); i++) {
            if (digit(s[i])) m = m * 10 + s[i] - '0';
            else if (s[i] == '.' && !dot) dot = i + 1;
            else break;
        }
        if (i == s.size()) {
            if (s[0] == '0' && s.size() > 1 && digit(s[1])) return false;
            out = double(m) / scale[dot ? s.size() - dot : 0];
            return true;
        }
    }
    char f = s[0];
    if (!digit(f) && f != '-' && f != '+' && f != '.' && f != '$' && f != ',') return false;
    if (s.size() >= 10 && s[4] == '-' && s[7] == '-') {
        int v[6]{}, pos[] = {0, 5, 8, 11, 14, 17};
        if (s.size() != 10 && s.size() != 16 && s.size() != 19) return false;
        for (int i = 0; i < 6 && pos[i] < (int)s.size(); i++)
            for (int j = pos[i], e = j + (i ? 2 : 4); j < e; j++) {
                if (!digit(s[j])) return false;
                v[i] = v[i] * 10 + s[j] - '0';
            }
        if (s.size() > 10 && ((s[10] != ' ' && s[10] != 'T') || s[13] != ':' || (s.size() > 16 && s[16] != ':'))) return false;
        if (v[1] < 1 || v[1] > 12 || v[2] < 1 || v[2] > monthDays(v[0], v[1]) || v[3] > 23 || v[4] > 59 || v[5] > 59) return false;
        out = days(v[0], v[1], v[2]) + (v[3] * 3600 + v[4] * 60 + v[5]) / 86400.0;
        fmt = s.size() > 10 ? DateTime : Date;
        return true;
    }
    bool neg = false;
    if (f == '-' || f == '+') { neg = f == '-'; s.remove_prefix(1); }
    if (!s.empty() && s[0] == '$') { fmt = Money; s.remove_prefix(1); }
    if (!s.empty() && s.back() == '%') { fmt = Percent; s.remove_suffix(1); }
    if (s.empty() || (s.size() > 1 && s[0] == '0' && digit(s[1]))) return false;
    char group = B.comma ? '.' : ',', point = B.comma ? ',' : '.', b[48];
    int n = 0, lead = 0, since = -1;
    bool dot = false, e = false;
    for (char c : s) {
        if (c == group) {
            if (dot || e || !lead || lead > 15 || (since >= 0 ? since != 3 : lead > 3)) return false;
            since = 0;
            continue;
        }
        if (c == point) {
            if (dot || e) return false;
            dot = true;
            c = '.';
        } else if (digit(c)) {
            if (!dot && !e) { lead++; if (since >= 0) since++; }
        } else if (up(c) == 'E') {
            if (e || !n) return false;
            e = true;
        } else if (!((c == '-' || c == '+') && e && up(b[n - 1]) == 'E')) return false;
        if (c == '+') continue;
        b[n++] = c;
    }
    if ((since >= 0 && since != 3) || lead > 15) return false;
    auto [p, ec] = std::from_chars(b, b + n, out);
    if (ec != std::errc() || p != b + n) return false;
    if (neg) out = -out;
    if (fmt == Percent) out /= 100;
    return true;
}

inline double r15(double v) { char b[40]; snprintf(b, sizeof b, "%.15g", v); return strtod(b, nullptr); }
inline double roundTo(double v, int d) {
    if (d > 15 || d < -300) return v;
    double p = pow(10, abs(d));
    return d >= 0 ? std::round(r15(v * p)) / p : std::round(r15(v / p)) * p;
}
inline string localize(string s) {
    if (B.comma) for (char &c : s) c = c == '.' ? ',' : c == ',' ? '.' : c;
    return s;
}
inline string fixed(double v, int dec, bool group) {
    char b[400];
    v = roundTo(v, dec);
    snprintf(b, sizeof b, "%.*f", dec, fabs(v));
    string s = b;
    if (group) for (int i = (int)s.size() - (dec ? dec + 1 : 0) - 3; i > 0; i -= 3) s.insert(i, 1, ',');
    return localize(v < 0 ? "-" + s : s);
}
inline string general(double v, int prec = 15) { char b[40]; snprintf(b, sizeof b, "%.*g", prec, v == 0 ? 0 : v); return b; }
inline string dateStr(double v, bool time) {
    if (v < -600000 || v > 2958466) return general(v);
    i64 sec = std::llround(v * 86400);
    int day = int(floor(sec / 86400.0)), y, m, d;
    sec -= i64(day) * 86400;
    civil(day, y, m, d);
    char b[64];
    int n = snprintf(b, sizeof b, "%04d-%02d-%02d", y, m, d);
    if (time) snprintf(b + n, sizeof b - n, " %02d:%02d:%02d", int(sec / 3600), int(sec / 60 % 60), int(sec % 60));
    return b;
}
inline string show(const Value &v, u8 fmt = General, int dec = 2) {
    if (v.t == Nil) return "";
    if (v.t == Str || v.t == Err) return v.s;
    if (v.t == Bool) return v.n ? "TRUE" : "FALSE";
    switch (fmt ? fmt : v.fmt) {
    case Number: return fixed(v.n, dec, true);
    case Money: { string s = fixed(fabs(v.n), dec, true); return (v.n < 0 ? "-$" : "$") + s; }
    case Percent: return fixed(v.n * 100, dec, false) + "%";
    case Date: return dateStr(v.n, false);
    case DateTime: return dateStr(v.n, true);
    }
    return localize(general(v.n));
}

inline string source(const Cell &c) {
    double d;
    u8 f;
    if (c.kind != Raw || c.fmt < Percent || !toNum(c.text(), d, f) || f) return string(c.text());
    return c.fmt == Percent ? localize(general(d * 100)) + "%" : dateStr(d, c.fmt == DateTime);
}
inline string colName(int c) {
    string s;
    for (c++; c > 0; c = (c - 1) / 26) s.insert(s.begin(), char('A' + (c - 1) % 26));
    return s;
}
struct Ref { int c = 0, r = -1; bool ac = false, ar = false; };
struct Span { string sheet; Ref a, b; bool range = false; };

inline bool scanRef(const char *&p, Ref &r) {
    const char *q = p;
    r = {};
    if (*q == '$') { r.ac = true; q++; }
    int n = 0, c = 0;
    while (alpha(*q) && n < 4) { c = c * 26 + up(*q++) - 'A' + 1; n++; }
    if (!n || n > 3 || c > MaxCols) return false;
    r.c = c - 1;
    const char *mark = q;
    if (*q == '$') { r.ar = true; q++; }
    if (digit(*q)) {
        i64 v = 0;
        while (digit(*q) && v <= MaxRows) v = v * 10 + *q++ - '0';
        if (v < 1 || v > MaxRows) return false;
        r.r = v - 1;
    } else { q = mark; r.ar = false; }
    if (word(*q) || *q == '(' || *q == '!') return false;
    p = q;
    return true;
}
inline bool scanSpan(const char *&p, Span &s) {
    const char *q = p;
    s = {};
    if (*q == '\'') {
        for (q++; *q && !(*q == '\'' && q[1] != '\''); q++) { if (*q == '\'') q++; s.sheet += *q; }
        if (*q++ != '\'' || *q++ != '!') return false;
    } else {
        const char *w = q;
        while (word(*w)) w++;
        if (w > q && *w == '!') { s.sheet.assign(q, w); q = w + 1; }
    }
    if (!scanRef(q, s.a)) return false;
    const char *w = q;
    if (*w == ':' && scanRef(++w, s.b) && (s.a.r < 0) == (s.b.r < 0)) { s.range = true; q = w; }
    else if (s.a.r < 0) return false;
    else s.b = s.a;
    p = q;
    return true;
}
inline string quoteSheet(const string &n) {
    bool plain = !n.empty() && !digit(n[0]);
    string q = "'";
    for (char c : n) { plain &= word(c) && c != '.'; q += c; if (c == '\'') q += c; }
    const char *p = n.c_str();
    Ref r;
    if (scanRef(p, r)) plain = false;
    return plain ? n : q + "'";
}
inline string refStr(const Ref &r) {
    return (r.ac ? "$" : "") + colName(r.c) + (r.r < 0 ? "" : (r.ar ? "$" : "") + std::to_string(r.r + 1));
}
template <class F> string mapRefs(const string &src, F f) {
    string out;
    for (const char *p = src.c_str(); *p;) {
        Span s;
        const char *q = p;
        if (*p == '"') {
            for (q++; *q && *q != '"'; q++) {}
            if (*q) q++;
        } else if (scanSpan(q, s)) {
            if (!f(s)) out += "#REF!";
            else {
                if (!s.sheet.empty()) out += quoteSheet(s.sheet) + "!";
                out += refStr(s.a);
                if (s.range) out += ":" + refStr(s.b);
            }
            p = q;
            continue;
        } else if (word(*p) || *p == '$') while (word(*q) || *q == '$') q++;
        else q++;
        out.append(p, q);
        p = q;
    }
    return out;
}
inline string moveRefs(const string &src, int dr, int dc) {
    return mapRefs(src, [&](Span &s) {
        for (Ref *r : {&s.a, &s.b}) {
            if (!r->ac) r->c += dc;
            if (!r->ar && r->r >= 0 && (r->r += dr) < 0) return false;
            if (r->c < 0 || r->c >= MaxCols) return false;
        }
        return true;
    });
}
inline int sheetIndex(const string &n) {
    for (int i = 0; i < (int)B.sheets.size(); i++) if (upper(B.sheets[i].name) == upper(n)) return i;
    return -1;
}

inline Cell literal(string_view s, Kind kind = Raw) {
    Cell c;
    char *p = arena(s.size() + 1);
    memcpy(p, s.data(), s.size());
    c.s = p;
    c.len = s.size();
    c.kind = kind;
    return c;
}
inline Cell formula(string s) {
    Cell c;
    c.kind = Form;
    hasForm = true;
    c.len = 1;
    c.f = new Formula;
    c.f->src = std::move(s);
    return c;
}
inline Cell typed(string s) {
    if (s.size() > 1 && s[0] == '\'') return literal(string_view(s).substr(1), Text);
    if (s.size() < 2 || s[0] != '=') return literal(s);
    int depth = 0;
    bool q = false;
    for (char c : s) {
        if (c == '"') q = !q;
        if (q) continue;
        depth += (c == '(') - (c == ')');
    }
    if (q) s += '"';
    while (depth-- > 0) s += ')';
    return formula(s);
}

inline void touch(int sh, int c) {
    B.clock++;
    vector<std::pair<int, int>> todo(B.vol.begin(), B.vol.end());
    todo.push_back({sh, c});
    std::set<std::pair<int, int>> seen(todo.begin(), todo.end());
    while (!todo.empty()) {
        auto [s, k] = todo.back();
        todo.pop_back();
        if (s >= (int)B.sheets.size()) continue;
        auto &mod = B.sheets[s].mod;
        if (k >= (int)mod.size()) mod.resize(k + 1);
        mod[k] = B.clock;
        for (auto &e : B.edges)
            if (e.sh == s && e.c0 <= k && k <= e.c1 && seen.insert({e.dsh, e.dc}).second) todo.push_back({e.dsh, e.dc});
    }
}
inline void reparse() {
    B.gen++;
    B.edges.clear();
    B.vol.clear();
    B.base = ++B.clock;
}

inline void run(Step &s, bool back) {
    auto &rows = B.sheets[s.sh].rows;
    if (s.k == Step::Swap) {
        if (s.r >= (int)rows.size()) rows.resize(s.r + 1);
        Row &row = rows[s.r];
        if (!back) s.was = row.n;
        std::swap(row.at(s.c), s.cell);
        if (back) row.n = s.was;
        return;
    }
    if (s.k == Step::Order) {
        vector<Row> old(rows.begin() + s.r, rows.begin() + s.r + s.order.size());
        for (size_t i = 0; i < old.size(); i++) (back ? rows[s.r + s.order[i]] : rows[s.r + i]) = old[back ? i : s.order[i]];
        return;
    }
    if (s.k == Step::Kit) {
        Sheet &h = B.sheets[s.sh];
        std::swap(h.rules, s.kit->rules), std::swap(h.merged, s.kit->merged), std::swap(h.charts, s.kit->charts);
        return;
    }
    bool isRow = s.k == Step::Rows;
    int at = isRow ? s.r : s.c, n = isRow ? s.c : s.r;
    if (back) n = -n;
    if (isRow) {
        if (at >= (int)rows.size()) return;
        if (n > 0) rows.insert(rows.begin() + at, n, Row{});
        else rows.erase(rows.begin() + at, rows.begin() + std::min((int)rows.size(), at - n));
        return;
    }
    auto &w = B.sheets[s.sh].width;
    if (at < (int)w.size()) {
        if (n > 0) w.insert(w.begin() + at, n, 0);
        else w.erase(w.begin() + at, w.begin() + std::min((int)w.size(), at - n));
    }
    int parts = rows.size() < 50000 ? 1 : cores();
    parallel(parts, [&](int part) { for (size_t i = rows.size() * part / parts, end = rows.size() * (part + 1) / parts; i < end; i++) {
        Row &r = rows[i];
        int len = r.n;
        if (at >= len) continue;
        if (n > 0) {
            r.at(len + n - 1);
            memmove((void *)(r.c + at + n), r.c + at, (len - at) * sizeof(Cell));
            for (int i = 0; i < n; i++) r.c[at + i] = Cell{};
        } else {
            int cut = std::min(-n, len - at);
            memmove((void *)(r.c + at), r.c + at + cut, (len - at - cut) * sizeof(Cell));
            for (int i = len - cut; i < len; i++) r.c[i] = Cell{};
            r.n = len - cut;
        }
    } });
}
inline void settle(const vector<Step> &steps) {
    std::set<std::pair<int, int>> cols;
    bool shape = false;
    for (auto &s : steps) {
        if (s.k == Step::Swap) cols.insert({s.sh, s.c});
        else if (s.k != Step::Kit) shape = true;
    }
    B.clock++;
    if (shape) reparse();
    else for (auto [s, c] : cols) touch(s, c);
    B.dirty = true;
}
inline void apply(vector<Step> steps) {
    if (steps.empty()) return;
    settle(steps);
    if (B.undo.size() < B.saved) B.saved = SIZE_MAX;
    B.undo.push_back(std::move(steps));
    B.redo.clear();
}
inline void step(vector<Step> &list, Step s) { run(s, false); list.push_back(std::move(s)); }
inline void put(vector<Step> &list, int sh, int r, int c, Cell cell) { step(list, {Step::Swap, sh, r, c, cell}); }
inline Step kit(int sh) {
    auto k = std::make_shared<Sheet>();
    Sheet &h = B.sheets[sh];
    k->rules = h.rules, k->merged = h.merged, k->charts = h.charts;
    return {Step::Kit, sh, 0, 0, {}, {}, 0, k};
}
inline bool holds(const Area &a, int r, int c) { return r >= a.r0 && r <= a.r1 && c >= a.c0 && c <= a.c1; }
inline bool meets(const Area &a, const Area &b) { return a.r0 <= b.r1 && b.r0 <= a.r1 && a.c0 <= b.c1 && b.c0 <= a.c1; }
inline Area grow(Area z, const vector<Area> &merged) {
    for (bool more = true; more;) {
        more = false;
        for (auto &m : merged) if (meets(m, z) && !(holds(z, m.r0, m.c0) && holds(z, m.r1, m.c1))) {
            z = {z.sh, std::min(z.c0, m.c0), std::min(z.r0, m.r0), std::max(z.c1, m.c1), std::max(z.r1, m.r1)};
            more = true;
        }
    }
    return z;
}
inline u64 spot(int r, int c) { return u64(r) << 16 | c; }
inline std::unordered_set<u64> covered(const Area &z) {
    std::unordered_set<u64> s;
    for (auto &m : B.sheets[z.sh].merged) if (meets(m, z))
        for (int r = std::max(m.r0, z.r0); r <= std::min(m.r1, z.r1); r++)
            for (int c = std::max(m.c0, z.c0); c <= std::min(m.c1, z.c1); c++) if (r != m.r0 || c != m.c0) s.insert(spot(r, c));
    return s;
}
inline void merge(vector<Step> &list, Area z, bool on) {
    Step k = kit(z.sh);
    z = grow(z, k.kit->merged);
    std::erase_if(k.kit->merged, [&](const Area &m) { return meets(m, z); });
    if (on) {
        k.kit->merged.push_back(z);
        Cell keep;
        for (int r = z.r0; r <= std::min(z.r1, (int)B.sheets[z.sh].rows.size() - 1); r++) for (int c = z.c0; c <= z.c1; c++) {
            const Cell *q = find(z.sh, r, c);
            if (!q || !q->len) continue;
            if (!keep.len) keep = *q;
            Cell bare;
            bare.dress(*q);
            put(list, z.sh, r, c, bare);
        }
        if (keep.len) { keep.dress(get(z.sh, z.r0, z.c0)); put(list, z.sh, z.r0, z.c0, keep); }
    }
    step(list, std::move(k));
}
inline void frame(vector<Step> &list, const Area &z, const string &kind, u32 line) {
    std::map<std::pair<u16, int>, u16> ids;
    static const int away[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    static const char *names[] = {"top", "bottom", "left", "right"};
    auto edge = [&](int r, int c, int s) {
        bool rim = !holds(z, r + away[s][0], c + away[s][1]);
        return kind == "all" || kind == "none" || (rim && (kind == "outside" || kind == names[s]));
    };
    for (int r = std::max(0, z.r0 - 1); r <= z.r1 + 1; r++) for (int c = std::max(0, z.c0 - 1); c <= std::min(z.c1 + 1, MaxCols - 1); c++) {
        bool in = holds(z, r, c);
        int mask = 0;
        for (int s = 0; s < 4; s++) if (int y = r + away[s][0], x = c + away[s][1]; in ? edge(r, c, s) : holds(z, y, x) && edge(y, x, s ^ 1)) mask |= 1 << s;
        if (!mask) continue;
        Cell q = get(z.sh, r, c);
        auto [it, fresh] = ids.insert({{q.look, mask | in << 4}, 0});
        if (fresh) {
            Look l = B.looks[q.look];
            for (int s = 0; s < 4; s++) if (mask >> s & 1) l.rim[s] = in ? line : 0;
            it->second = lookId(l);
        }
        if (q.look == it->second) continue;
        q.look = it->second;
        put(list, z.sh, r, c, q);
    }
}
inline bool travel(bool back) {
    auto &from = back ? B.undo : B.redo, &to = back ? B.redo : B.undo;
    if (from.empty()) return false;
    auto steps = std::move(from.back());
    from.pop_back();
    if (back) for (size_t i = steps.size(); i--;) run(steps[i], true);
    else for (auto &s : steps) run(s, false);
    settle(steps);
    to.push_back(std::move(steps));
    B.dirty = B.undo.size() != B.saved;
    return true;
}
inline bool shiftPair(int &a, int &b, int at, int n) {
    if (n > 0) { if (a >= at) a += n; if (b >= at && b < MaxRows) b += n; return true; }
    int end = at - n;
    if (a >= at && b < end) return false;
    a = a >= end ? a + n : std::min(a, at);
    b = b >= MaxRows ? b : b >= end ? b + n : b >= at ? at - 1 : b;
    return true;
}
inline string shiftRefs(const string &src, int own, int sh, bool isRow, int at, int n) {
    return mapRefs(src, [&](Span &p) {
        if ((p.sheet.empty() ? own : sheetIndex(p.sheet)) != sh) return true;
        int &a = isRow ? p.a.r : p.a.c, &b = isRow ? p.b.r : p.b.c;
        return a < 0 || shiftPair(a, b, at, n);
    });
}
inline void shiftKit(vector<Step> &list, int sh, bool isRow, int at, int n) {
    for (int s = 0; s < (int)B.sheets.size(); s++) {
        if (Sheet &h = B.sheets[s]; h.rules.empty() && h.charts.empty() && (s != sh || h.merged.empty())) continue;
        Step k = kit(s);
        auto gone = [&](Area &a) { return isRow ? !shiftPair(a.r0, a.r1, at, n) : !shiftPair(a.c0, a.c1, at, n); };
        if (s == sh) std::erase_if(k.kit->merged, [&](Area &a) { return gone(a) || (a.r0 == a.r1 && a.c0 == a.c1); });
        for (Chart &q : k.kit->charts) {
            for (Series &e : q.series) for (Area *a : {&e.title, &e.cat, &e.val}) if (a->sh == sh && gone(*a)) a->sh = -1;
            if (int &from = isRow ? q.r : q.c; s == sh && from >= at) from = n > 0 ? from + n : std::max(at, from + n);
        }
        vector<Rule> next;
        for (Rule q : B.sheets[s].rules) {
            int from = isRow ? q.on[0].r0 : q.on[0].c0;
            if (s == sh && n < 0 && from >= at && from < at - n) q.test = moveRefs(q.test, isRow ? at - n - from : 0, isRow ? 0 : at - n - from);
            q.test = shiftRefs(q.test, s, sh, isRow, at, n);
            if (s == sh) std::erase_if(q.on, gone);
            q.at = 0;
            if (!q.on.empty()) next.push_back(q);
        }
        k.kit->rules = std::move(next);
        step(list, std::move(k));
    }
}
inline void rewrite(vector<Step> &list, int sh, bool isRow, int at, int n) {
    if (!hasForm) return;
    for (int s = 0; s < (int)B.sheets.size(); s++)
        for (int r = 0; r < (int)B.sheets[s].rows.size(); r++)
            for (int c = 0; c < (int)B.sheets[s].rows[r].n; c++) {
                Cell cell = B.sheets[s].rows[r].c[c];
                if (cell.kind != Form) continue;
                string src = shiftRefs(cell.f->src, s, sh, isRow, at, n);
                if (src == cell.f->src) continue;
                Cell next = formula(src);
                next.dress(cell);
                put(list, s, r, c, next);
            }
}
inline void shift(int sh, bool isRow, int at, int n) {
    vector<Step> list;
    auto &rows = B.sheets[sh].rows;
    vector<std::pair<std::pair<int, int>, Cell>> kept;
    if (n < 0) {
        for (auto &m : B.sheets[sh].merged) if (int a = isRow ? m.r0 : m.c0, b = isRow ? m.r1 : m.c1; a >= at && a < at - n && b >= at - n) kept.push_back({isRow ? std::pair{at, m.c0} : std::pair{m.r0, at}, get(sh, m.r0, m.c0)});
        int r0 = isRow ? at : 0, r1 = isRow ? std::min((int)rows.size(), at - n) : rows.size();
        for (int r = r0; r < r1; r++)
            for (int c = isRow ? 0 : at; c < (isRow ? (int)rows[r].n : std::min((int)rows[r].n, at - n)); c++)
                put(list, sh, r, c, Cell{});
    }
    int size = rows.size(), all = n;
    if (isRow && n < 0) n = -std::min(-n, std::max(0, size - at));
    if (n) step(list, isRow ? Step{Step::Rows, sh, at, n} : Step{Step::Cols, sh, n, at});
    for (auto &[to, q] : kept) if (q.len) put(list, sh, to.first, to.second, q);
    rewrite(list, sh, isRow, at, all);
    shiftKit(list, sh, isRow, at, all);
    apply(std::move(list));
}
