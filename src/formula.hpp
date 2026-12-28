#pragma once
#include "sheet.hpp"

struct Ctx { int sh, r, c, dr = 0, dc = 0; };
inline Area placed(const Node &n, const Ctx &x) {
    Area a = n.a;
    if (!(x.dr | x.dc)) return a;
    if (!(n.fixed & 1)) a.c0 += x.dc;
    if (!(n.fixed & 2)) a.r0 += x.dr;
    if (!(n.fixed & 4)) a.c1 += x.dc;
    if (!(n.fixed & 8)) a.r1 += x.dr;
    if (a.c0 > a.c1) std::swap(a.c0, a.c1);
    if (a.r0 > a.r1) std::swap(a.r0, a.r1);
    return a;
}
using Args = const vector<Node>;
struct Fn { const char *name, *sig; int min; Value (*run)(Args &, Ctx &); };
const Fn *findFn(const string &name);

Value eval(const Node &, Ctx &);
Value cellValue(int sh, int r, int c);

struct Parser {
    const char *p;
    Ctx x;
    Cell self{};
    int depth = 0;
    bool bad = false;

    void ws() { while (*p == ' ' || *p == '\n' || *p == '\t' || *p == '\r') p++; }
    bool eat(char c) { ws(); return *p == c ? p++, true : false; }
    Node fail(const char *e = "#ERROR!") { bad = true; return {'e', 0, e}; }
    Node bin(char op, Node a, Node b) { Node n{op}; n.k.push_back(std::move(a)); n.k.push_back(std::move(b)); return n; }

    Node expr(int level = 0) {
        static const char *ops[] = {"=<>", "&", "+-", "*/", "^"};
        if (level == 5) return unary();
        if (++depth > 1000) return fail();
        Node l = expr(level + 1);
        for (ws(); *p && strchr(ops[level], *p) && !bad; ws()) {
            char op = *p++;
            if (op == '<' && *p == '>') { op = '!'; p++; }
            else if ((op == '<' || op == '>') && *p == '=') { op = op == '<' ? 'l' : 'g'; p++; }
            l = bin(op, std::move(l), expr(level + 1));
        }
        depth--;
        return l;
    }
    Node unary() {
        ws();
        if (*p == '-' || *p == '+') {
            char c = *p++;
            if (++depth > 1000) return fail();
            Node v = unary();
            depth--;
            if (c == '+') return v;
            Node n{'u'};
            n.k.push_back(std::move(v));
            return n;
        }
        Node n = atom();
        while (eat('%')) { Node m{'%'}; m.k.push_back(std::move(n)); n = std::move(m); }
        return n;
    }
    Node atom() {
        ws();
        if (eat('(')) { Node n = expr(); return eat(')') ? n : fail(); }
        if (*p == '"') {
            Node n{'s'};
            for (p++; *p && (*p != '"' || p[1] == '"'); p++) { if (*p == '"') p++; n.s += *p; }
            return *p ? p++, n : fail();
        }
        if (digit(*p) || *p == '.') {
            Node n{'n'};
            const char *e = p;
            while (digit(*e) || *e == '.') e++;
            if (up(*e) == 'E' && (digit(e[1]) || ((e[1] == '-' || e[1] == '+') && digit(e[2])))) for (e += 2; digit(*e);) e++;
            auto [q, ec] = std::from_chars(p, e, n.n);
            if (ec != std::errc() || q == p) return fail();
            p = q;
            return n;
        }
        if (*p == '#') {
            Node n{'e'};
            while (*p == '#' || *p == '/' || *p == '!' || *p == '?' || alpha(*p)) n.s += *p++;
            return n;
        }
        Span s;
        if (scanSpan(p, s)) {
            int sh = s.sheet.empty() ? x.sh : sheetIndex(s.sheet);
            if (sh < 0) return {'e', 0, "#REF!"};
            Node n{'r'};
            n.a = {sh, std::min(s.a.c, s.b.c), s.a.r < 0 ? 0 : std::min(s.a.r, s.b.r), std::max(s.a.c, s.b.c), s.a.r < 0 ? MaxRows : std::max(s.a.r, s.b.r)};
            bool flipC = s.a.c > s.b.c, flipR = s.a.r > s.b.r, whole = s.a.r < 0;
            n.fixed = (flipC ? s.b.ac : s.a.ac) | (whole || (flipR ? s.b.ar : s.a.ar)) << 1 | (flipC ? s.a.ac : s.b.ac) << 2 | (whole || (flipR ? s.a.ar : s.b.ar)) << 3;
            B.edges.insert({sh, n.a.c0, n.a.c1, x.sh, x.c});
            return n;
        }
        string id;
        while (word(*p)) id += up(*p++);
        if (id.empty()) return fail();
        if (id.starts_with("_XLFN.")) id = id.substr(6);
        if (id.starts_with("_XLWS.")) id = id.substr(6);
        if (!eat('(')) {
            if (id == "TRUE" || id == "FALSE") return {'b', double(id == "TRUE")};
            return {'e', 0, "#NAME?"};
        }
        Node n{'f'};
        n.fn = findFn(id);
        if (id == "NOW" || id == "TODAY" || id == "RAND" || id == "RANDBETWEEN" || id == "INDIRECT" || id == "OFFSET") B.vol.insert({x.sh, x.c});
        if (!eat(')')) {
            do {
                ws();
                n.k.push_back(*p == ',' || *p == ';' || *p == ')' ? Node{'0'} : expr());
            } while (!bad && (eat(',') || eat(';')));
            if (!eat(')')) return fail();
        }
        if (!n.fn) return {'e', 0, "#NAME?"};
        if ((int)n.k.size() < n.fn->min) return {'e', 0, "#N/A"};
        return n;
    }
    Node parse() {
        Node n = expr();
        ws();
        return bad || *p ? Node{'e', 0, "#ERROR!"} : n;
    }
};

inline int evalDepth = 0;
inline Value compute(Formula *f, Ctx x) {
    if (f->busy) return err("#CYCLE!");
    if (evalDepth > 6000) return err("#DEPTH!");
    if (f->gen != B.gen) {
        f->root = Parser{f->src.c_str() + 1, x}.parse();
        f->gen = B.gen;
        f->at = 0;
    }
    f->busy = true;
    evalDepth++;
    Value v = eval(f->root, x);
    evalDepth--;
    f->busy = false;
    if (v.t == Nil) v = num(0);
    if (v.t == Err && v.s == "#NAME?" && f->cached.t) v = f->cached;
    f->val = v;
    f->at = B.clock;
    return v;
}
inline bool fresh(int sh, int c, Formula *f) {
    auto &m = B.sheets[sh].mod;
    return f->gen == B.gen && f->at >= std::max(B.base, c < (int)m.size() ? m[c] : 0);
}
inline Value literalValue(const Cell &c) {
    if (!c.len) return {};
    string_view s = c.text();
    Value v;
    if (c.kind == Raw) {
        if (toNum(s, v.n, v.fmt)) { v.t = Num; return v; }
        if (s.size() == 4 && upper(s) == "TRUE") return boolean(true);
        if (s.size() == 5 && upper(s) == "FALSE") return boolean(false);
    }
    return str(string(s));
}
inline Value cellValue(int sh, int r, int c) {
    const Cell *p = find(sh, r, c);
    if (!p) return {};
    if (p->kind != Form) return literalValue(*p);
    Formula *f = p->f;
    if (fresh(sh, c, f)) return f->val;
    if (evalDepth > 60 && !f->busy) {
        int k = r;
        for (const Cell *q; (q = find(sh, k - 1, c)) && q->kind == Form && !fresh(sh, c, q->f) && !q->f->busy;) k--;
        for (; k < r; k++) compute(find(sh, k, c)->f, {sh, k, c});
        if (fresh(sh, c, f)) return f->val;
    }
    return compute(f, {sh, r, c});
}
inline string display(int sh, int r, int c) {
    const Cell *p = find(sh, r, c);
    if (!p) return "";
    if (p->kind == Text || (p->kind == Raw && !p->fmt)) return string(p->text());
    return show(cellValue(sh, r, c), p->fmt, p->dec);
}
inline Value evaluate(const string &src) {
    Ctx x{B.cur, MaxRows, MaxCols};
    Node n = Parser{src.c_str() + (src[0] == '='), x}.parse();
    Value v = eval(n, x);
    return v;
}

inline Area clip(Area a) {
    if (a.sh < 0 || a.sh >= (int)B.sheets.size() || a.r0 < 0 || a.c0 < 0) return {0, 0, 0, -1, -1};
    a.r1 = std::min(a.r1, (int)B.sheets[a.sh].rows.size() - 1);
    return a;
}
inline bool toDouble(const Value &v, double &d) {
    u8 f;
    d = v.n;
    return v.t == Str ? toNum(v.s, d, f) : v.t != Err;
}
inline int compare(const Value &a, const Value &b) {
    if (a.t == Nil && b.t != Nil) return -compare(b, a);
    if (b.t == Nil) return a.t == Nil ? 0 : a.t == Str ? !a.s.empty() : (a.n > 0) - (a.n < 0);
    if (a.t != b.t) return a.t < b.t ? -1 : 1;
    if (a.t != Str) return (a.n > b.n) - (a.n < b.n);
    size_t n = std::min(a.s.size(), b.s.size());
    for (size_t i = 0; i < n; i++) if (int d = (u8)up(a.s[i]) - (u8)up(b.s[i])) return d < 0 ? -1 : 1;
    return (a.s.size() > n) - (b.s.size() > n);
}
inline bool wild(const char *p, const char *s) {
    const char *star = nullptr, *back = nullptr;
    while (*s) {
        if (*p == '*') { star = ++p; back = s; continue; }
        bool esc = *p == '~' && p[1];
        if (*p && ((!esc && *p == '?') || up(p[esc]) == up(*s))) { p += 1 + esc; s++; continue; }
        if (!star) return false;
        p = star;
        s = ++back;
    }
    while (*p == '*') p++;
    return !*p;
}
struct Crit {
    char op = '=';
    Value v;
    bool pattern = false;
    Crit(Value c) : v(std::move(c)) {
        if (v.t != Str) return;
        string s = v.s;
        size_t n = 0;
        if (s.starts_with("<>")) { op = '!'; n = 2; }
        else if (s.starts_with("<=")) { op = 'l'; n = 2; }
        else if (s.starts_with(">=")) { op = 'g'; n = 2; }
        else if (s[0] == '<' || s[0] == '>' || s[0] == '=') { op = s[0]; n = 1; }
        Cell k;
        s = s.substr(n);
        k.s = s.data();
        k.len = s.size();
        v = literalValue(k);
        pattern = v.t == Str && (op == '=' || op == '!') && s.find_first_of("*?~") != string::npos;
    }
    bool operator()(const Value &x) const {
        if (pattern) return (x.t == Str && wild(v.s.c_str(), x.s.c_str())) == (op == '=');
        if (v.t == Nil) return (x.t == Nil || (x.t == Str && x.s.empty())) == (op == '=');
        if (x.t != v.t) return op == '!';
        int d = compare(x, v);
        return op == '=' ? !d : op == '!' ? d : op == '<' ? d < 0 : op == '>' ? d > 0 : op == 'l' ? d <= 0 : d >= 0;
    }
};

inline bool matches(const Crit &k, int sh, int r, int c) {
    const Cell *p = find(sh, r, c);
    if (p && p->kind != Form && p->len) {
        if (k.v.t == Str && k.op == '=' && !k.pattern) {
            if (p->len != k.v.s.size()) return false;
            for (u32 i = 0; i < p->len; i++) if (up(p->s[i]) != up(k.v.s[i])) return false;
            return true;
        }
        Value v;
        if (k.v.t == Num && p->kind == Raw) { v.t = toNum(p->text(), v.n, v.fmt) ? Num : Str; return k(v); }
    }
    return k(cellValue(sh, r, c));
}

inline Value binary(char op, const Value &a, const Value &b) {
    if (a.t == Err) return a;
    if (b.t == Err) return b;
    if (op == '&') return str(show(a) + show(b));
    if (strchr("=!<>lg", op)) {
        int d = compare(a, b);
        return boolean(op == '=' ? !d : op == '!' ? d : op == '<' ? d < 0 : op == '>' ? d > 0 : op == 'l' ? d <= 0 : d >= 0);
    }
    double x, y;
    if (!toDouble(a, x) || !toDouble(b, y)) return err("#VALUE!");
    bool da = a.fmt >= Date, db = b.fmt >= Date;
    u8 f = op == '-' && da && db ? General : da ? a.fmt : db ? b.fmt : a.fmt == Money || b.fmt == Money ? Money : General;
    switch (op) {
    case '+': return num(x + y, f);
    case '-': return num(x - y, f);
    case '*': return num(x * y, da || db ? General : f);
    case '/': return y == 0 ? err("#DIV/0!") : num(x / y, da || db || b.fmt == Money ? General : f);
    }
    return num(pow(x, y));
}
inline Value unaryOp(char op, Value v) {
    double d;
    if (v.t == Err) return v;
    if (!toDouble(v, d)) return err("#VALUE!");
    return op == 'u' ? num(-d, v.fmt) : num(d / 100);
}
inline bool area(const Node &n, Ctx &x, Area &a);

struct Mat { int w = 0, h = 0; vector<Value> v; };
inline bool wide(const Node &n, Ctx &x) {
    Area a;
    if (area(n, x, a)) return a.c1 > a.c0 || a.r1 > a.r0;
    if (n.op == 'f') return false;
    for (auto &k : n.k) if (wide(k, x)) return true;
    return false;
}
inline Mat matrix(const Node &n, Ctx &x) {
    Area a;
    Mat m;
    if (area(n, x, a)) {
        a = clip(a);
        m.w = a.c1 - a.c0 + 1;
        m.h = std::max(0, a.r1 - a.r0 + 1);
        for (int r = a.r0; r <= a.r1; r++) for (int c = a.c0; c <= a.c1; c++) m.v.push_back(cellValue(a.sh, r, c));
        return m;
    }
    if (!wide(n, x)) return {1, 1, {eval(n, x)}};
    m = matrix(n.k[0], x);
    if (n.k.size() == 1) { for (auto &v : m.v) v = unaryOp(n.op, v); return m; }
    Mat l = std::move(m), r = matrix(n.k[1], x), o{std::max(l.w, r.w), std::max(l.h, r.h), {}};
    auto pick = [](Mat &m, int i, int j) {
        if (m.h == 1) i = 0;
        if (m.w == 1) j = 0;
        return i < m.h && j < m.w ? m.v[i * m.w + j] : err("#N/A");
    };
    for (int i = 0; i < o.h; i++) for (int j = 0; j < o.w; j++) o.v.push_back(binary(n.op, pick(l, i, j), pick(r, i, j)));
    return o;
}
template <class F> void each(Args &a, Ctx &x, F f, size_t from = 0) {
    for (size_t i = from; i < a.size(); i++) {
        Area k;
        if (area(a[i], x, k)) {
            k = clip(k);
            for (int r = k.r0; r <= k.r1; r++) {
                int e = std::min(k.c1, (int)B.sheets[k.sh].rows[r].n - 1);
                for (int c = k.c0; c <= e; c++) f(cellValue(k.sh, r, c), true);
            }
        } else if (wide(a[i], x)) for (auto &v : matrix(a[i], x).v) f(v, true);
        else f(eval(a[i], x), false);
    }
}
template <class F> Value numbers(Args &a, Ctx &x, F f, size_t from = 0) {
    Value e;
    auto one = [&](const Value &v, bool ranged) {
        double d;
        if (v.t == Err) { if (!e.t) e = v; }
        else if (ranged ? v.t == Num : v.t != Nil) { if (toDouble(v, d)) { f(d); if (!e.fmt) e.fmt = v.fmt; } else if (!e.t) e = err("#VALUE!"); }
    };
    for (size_t i = from; i < a.size(); i++) {
        Area k;
        if (!area(a[i], x, k)) { each({a[i]}, x, one); continue; }
        k = clip(k);
        for (int r = k.r0; r <= k.r1; r++) {
            Row row = B.sheets[k.sh].rows[r];
            for (int c = k.c0; c <= k.c1 && c < (int)row.n; c++) {
                const Cell &p = row.c[c];
                double d;
                u8 m;
                if (p.kind == Form) one(cellValue(k.sh, r, c), true);
                else if (p.len && p.kind == Raw && toNum(p.text(), d, m)) { f(d); if (!e.fmt) e.fmt = p.fmt ? p.fmt : m; }
            }
        }
    }
    return e;
}

inline Value eval(const Node &n, Ctx &x) {
    switch (n.op) {
    case '0': return {};
    case 'n': return num(n.n);
    case 's': return str(n.s);
    case 'b': return boolean(n.n);
    case 'e': return {Err, 0, 0, n.s};
    case 'f': {
        Area a;
        if (area(n, x, a)) return a.c0 == a.c1 && a.r0 == a.r1 ? cellValue(a.sh, a.r0, a.c0) : err("#VALUE!");
        return n.fn->run(n.k, x);
    }
    case 'r': {
        Area a = placed(n, x);
        if (a.c0 != a.c1 || a.r0 != a.r1) return err("#VALUE!");
        Value v = cellValue(a.sh, a.r0, a.c0);
        const Cell *p = find(a.sh, a.r0, a.c0);
        if (p && p->fmt >= Money && v.t == Num) v.fmt = p->fmt;
        return v;
    }
    case 'u': case '%': return unaryOp(n.op, eval(n.k[0], x));
    }
    return binary(n.op, eval(n.k[0], x), eval(n.k[1], x));
}
