#pragma once
#include "formula.hpp"
#include <map>
#include <unordered_map>

#define FN [](Args &a, Ctx &x) -> Value
#define NUM(v, i) double v = 0; { Value t_ = arg(a, x, i); if (t_.t == Err) return t_; if (!toDouble(t_, v)) return err("#VALUE!"); }
#define OPT(v, i, d) double v = d; if ((int)a.size() > (i) && a[i].op != '0') { Value t_ = arg(a, x, i); if (t_.t == Err) return t_; if (!toDouble(t_, v)) return err("#VALUE!"); }
#define STR(v, i) string v; { Value t_ = arg(a, x, i); if (t_.t == Err) return t_; v = show(t_); }
#define LIST(v, from, count) vector<double> v; { vector<Node> k_(a.begin() + (from), a.begin() + (count)); Value e_ = numbers(k_, x, [&](double d) { v.push_back(d); }); if (e_.t) return e_; }
#define MATH(name, expr) {name, "number", 1, FN { NUM(v, 0); return num(expr); }}
#define PART(name, expr) {name, "date", 1, FN { NUM(v, 0); int y, m, d; civil(int(floor(v)), y, m, d); long s = std::lround((v - floor(v)) * 86400); (void)s; return num(expr); }}

inline Value arg(Args &a, Ctx &x, size_t i) { return i < a.size() ? eval(a[i], x) : Value{}; }
inline bool truth(const Value &v) { return v.t == Str ? upper(v.s) == "TRUE" : v.n != 0; }

inline bool area(const Node &n, Ctx &x, Area &a) {
    if (n.op == 'r') { a = placed(n, x); return true; }
    if (n.op != 'f') return false;
    string_view f = n.fn->name;
    if (f == "INDIRECT") {
        string s = show(eval(n.k[0], x));
        const char *p = s.c_str();
        Span q;
        if (!scanSpan(p, q) || *p) return false;
        a = {q.sheet.empty() ? x.sh : sheetIndex(q.sheet), std::min(q.a.c, q.b.c), std::max(0, std::min(q.a.r, q.b.r)), std::max(q.a.c, q.b.c), q.a.r < 0 ? MaxRows : std::max(q.a.r, q.b.r)};
        return a.sh >= 0;
    }
    if (f == "OFFSET" && area(n.k[0], x, a)) {
        double v[4] = {0, 0, double(a.r1 - a.r0 + 1), double(a.c1 - a.c0 + 1)};
        for (size_t i = 1; i < n.k.size() && i < 5; i++) if (n.k[i].op != '0' && !toDouble(eval(n.k[i], x), v[i - 1])) return false;
        for (double d : v) if (!(fabs(d) <= MaxRows)) return false;
        a.r0 += v[0], a.c0 += v[1], a.r1 = a.r0 + v[2] - 1, a.c1 = a.c0 + v[3] - 1;
        return a.r0 >= 0 && a.c0 >= 0 && a.r1 >= a.r0 && a.c1 >= a.c0 && a.c1 < MaxCols;
    }
    return false;
}

inline size_t chars(string_view s) { size_t n = 0; for (char c : s) n += (c & 0xC0) != 0x80; return n; }
inline size_t offset(string_view s, size_t n) {
    size_t i = 0;
    while (i < s.size() && n--) for (i++; i < s.size() && (s[i] & 0xC0) == 0x80;) i++;
    return i;
}
inline string utf8(u32 c) {
    if (c < 0x80) return {char(c)};
    if (c < 0x800) return {char(0xC0 | c >> 6), char(0x80 | (c & 63))};
    if (c < 0x10000) return {char(0xE0 | c >> 12), char(0x80 | (c >> 6 & 63)), char(0x80 | (c & 63))};
    return {char(0xF0 | c >> 18), char(0x80 | (c >> 12 & 63)), char(0x80 | (c >> 6 & 63)), char(0x80 | (c & 63))};
}
inline u32 decode(string_view s, size_t &i) {
    u8 c = s[i++];
    int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (!n || i + n > s.size()) return c;
    u32 v = c & (63 >> n);
    for (int k = 0; k < n; k++) { if ((s[i + k] & 0xC0) != 0x80) return c; v = v << 6 | (s[i + k] & 63); }
    i += n;
    return v;
}

inline string textFmt(const Value &val, const string &f) {
    double v;
    if (!toDouble(val, v)) return val.s;
    static const char *months[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    static const char *names[] = {"Saturday", "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday"};
    string u = upper(f), out;
    if (u.find_first_of("YDHS") != string::npos || u.find("MM") != string::npos) {
        int y, m, d;
        long s = std::lround((v - floor(v)) * 86400);
        civil(int(floor(v)), y, m, d);
        bool time = false, pm = u.find("AM/PM") != string::npos;
        for (size_t i = 0; i < u.size();) {
            if (u.compare(i, 5, "AM/PM") == 0) { out += s >= 43200 ? "PM" : "AM"; i += 5; continue; }
            size_t n = 1;
            char c = u[i], b[16] = "";
            if (!strchr("YMDHS", c)) { out += f[i++]; continue; }
            while (i + n < u.size() && u[i + n] == c) n++;
            const char *w = n > 1 ? "%02d" : "%d";
            if (c == 'Y') snprintf(b, sizeof b, n > 2 ? "%04d" : "%02d", n > 2 ? y : y % 100);
            else if (c == 'H') { int h = s / 3600; snprintf(b, sizeof b, w, pm ? (h + 11) % 12 + 1 : h); }
            else if (c == 'S') snprintf(b, sizeof b, w, int(s % 60));
            else if (c == 'M' && (time || u.compare(i + n, 2, ":S") == 0)) snprintf(b, sizeof b, w, int(s / 60 % 60));
            else if (n > 2) out += string(c == 'M' ? months[m - 1] : names[((int)floor(v) % 7 + 7) % 7]).substr(0, n == 3 ? 3 : 20);
            else snprintf(b, sizeof b, w, c == 'M' ? m : d);
            if (c != 'M' || n < 3) out += b;
            time = c == 'H';
            i += n;
        }
        return out;
    }
    size_t a = f.find_first_of("0#"), e = f.find_last_of("0#");
    if (a == string::npos) return f == "@" ? show(val) : f;
    string pic = f.substr(a, e - a + 1);
    size_t dot = pic.find('.');
    int dec = dot == string::npos ? 0 : pic.size() - dot - 1, whole = std::count(pic.begin(), pic.begin() + std::min(dot, pic.size()), '0');
    if (f.find('%') != string::npos) v *= 100;
    string s = fixed(fabs(v), dec, pic.find(',') != string::npos);
    int have = dec ? s.size() - dec - 1 : s.size();
    if (have < whole) s.insert(0, whole - have, '0');
    for (int i = pic.size() - 1; dec && i > (int)dot && pic[i] == '#' && s.back() == '0'; i--) s.pop_back();
    if (dec && !digit(s.back())) s.pop_back();
    return (v < 0 ? "-" : "") + f.substr(0, a) + s + f.substr(e + 1);
}

struct Index { u64 at = 0; bool usable = true; std::unordered_map<string, int> first; };
inline std::map<std::pair<int, int>, Index> indexes;
inline string indexKey(const Value &v) { double d = v.n + 0.0; return v.t == Str ? "s" + upper(v.s) : string(1, char('0' + v.t)) + string((char *)&d, sizeof d); }
inline const Index &indexOf(int sh, int c) {
    Index &x = indexes[{sh, c}];
    auto &s = B.sheets[sh];
    if (x.at >= std::max(B.base, c < (int)s.mod.size() ? s.mod[c] : 0) && x.at <= B.clock && x.at) return x;
    x = {B.clock, true, {}};
    for (int r = 0; r < (int)s.rows.size(); r++) {
        const Cell *p = find(sh, r, c);
        if (!p || (!p->len && p->kind != Form)) continue;
        if (p->kind == Form) { x.usable = false; x.first.clear(); break; }
        x.first.emplace(indexKey(literalValue(*p)), r);
    }
    return x;
}
inline Value lookup(const Value &key, const Area &a, bool vertical, int mode) {
    int n = vertical ? a.r1 - a.r0 : a.c1 - a.c0, best = -1;
    Value top;
    Crit c(key);
    bool pattern = c.pattern && c.op == '=';
    static std::map<std::pair<int, int>, int> uses;
    if (!mode && !pattern && vertical && n > 100 && key.t && key.t != Err && ++uses[{a.sh, a.c0}] > 3) {
        auto &x = indexOf(a.sh, a.c0);
        auto it = x.first.find(indexKey(key));
        if (x.usable && (it == x.first.end() || it->second >= a.r0)) return it == x.first.end() || it->second > a.r1 ? err("#N/A") : num(it->second - a.r0);
    }
    for (int i = 0; i <= n; i++) {
        Value v = vertical ? cellValue(a.sh, a.r0 + i, a.c0) : cellValue(a.sh, a.r0, a.c0 + i);
        if (v.t == Nil || v.t == Err) continue;
        if (mode == 0 && pattern ? c(v) : v.t == key.t && compare(v, key) == 0) { if (mode != 1) return num(i); best = i; top = v; continue; }
        if (!mode || v.t != key.t) continue;
        int d = compare(v, key);
        if ((mode == 1 ? d < 0 : d > 0) && (best < 0 || (mode == 1 ? compare(v, top) >= 0 : compare(v, top) < 0))) { best = i; top = v; }
    }
    return best < 0 ? err("#N/A") : num(best);
}
inline Value table(Args &a, Ctx &x, bool vertical) {
    Area t;
    Value key = arg(a, x, 0);
    if (key.t == Err) return key;
    if (!area(a[1], x, t)) return err("#VALUE!");
    t = clip(t);
    NUM(k, 2);
    OPT(approx, 3, 1);
    if (k < 1 || k > (vertical ? t.c1 - t.c0 : t.r1 - t.r0) + 1) return err("#REF!");
    Value i = lookup(key, t, vertical, approx ? 1 : 0);
    if (i.t == Err) return i;
    return vertical ? cellValue(t.sh, t.r0 + i.n, t.c0 + k - 1) : cellValue(t.sh, t.r0 + k - 1, t.c0 + i.n);
}
struct Tally {
    double sum = 0, n = 0, lo = INFINITY, hi = -INFINITY, hits = 0;
    u8 fmt = 0;
    double lost = 0;
    void sums(double d) { double t = sum + d; lost += fabs(sum) >= fabs(d) ? sum - t + d : d - t + sum; sum = t; }
    double total() const { return std::isfinite(lost) ? sum + lost : sum; }
    void add(double d) { sums(d); n++; lo = std::min(lo, d); hi = std::max(hi, d); }
    void add(const Tally &t) { sums(t.sum); lost += t.lost; n += t.n; hits += t.hits; lo = std::min(lo, t.lo); hi = std::max(hi, t.hi); if (!fmt) fmt = t.fmt; }
};
template <class F> Tally split(int from, int to, F f) {
    constexpr int parts = 8;
    Tally t[parts];
    if (hasForm || to - from < 50000) { f(from, to, t[0]); return t[0]; }
    std::atomic<int> next = 0;
    parallel(cores(), [&](int) { for (int i; (i = next++) < parts;) f(from + long(to - from) * i / parts, from + long(to - from) * (i + 1) / parts, t[i]); });
    for (int i = 1; i < parts; i++) t[0].add(t[i]);
    return t[0];
}
inline Value matching(Args &a, Ctx &x, int out, size_t from, Tally &total) {
    vector<Area> ranges;
    vector<Crit> crits;
    Area o;
    if (!area(a[out], x, o)) return err("#VALUE!");
    for (size_t i = from; i + 1 < a.size() && (from || i < 1); i += 2) {
        Area r;
        if (!area(a[i], x, r)) return err("#VALUE!");
        ranges.push_back(r);
        crits.push_back(Crit(arg(a, x, i + 1)));
    }
    if (ranges.empty()) return err("#N/A");
    int last = -1;
    for (auto &r : ranges) last = std::max(last, clip(r).r1 - r.r0);
    Value bad;
    total = split(0, last + 1, [&](int from, int to, Tally &t) { for (int i = from; i < to; i++)
        for (int j = 0; j <= ranges[0].c1 - ranges[0].c0; j++) {
            bool ok = true;
            for (size_t k = 0; k < ranges.size() && ok; k++) ok = matches(crits[k], ranges[k].sh, ranges[k].r0 + i, ranges[k].c0 + j);
            if (!ok) continue;
            t.hits++;
            Value v = cellValue(o.sh, o.r0 + i, o.c0 + j);
            if (v.t == Err) { if (!bad.t) bad = v; }
            else if (v.t == Num) { t.add(v.n); if (!t.fmt) t.fmt = v.fmt; }
        } });
    return bad;
}
inline Value tally(Args &a, Ctx &x, int out, size_t from, char kind) {
    Tally t;
    Value e = matching(a, x, out, from, t);
    if (e.t) return e;
    if (kind == 'c') return num(t.hits);
    if (kind == 'a' && !t.n) return err("#DIV/0!");
    return num(kind == 's' ? t.total() : kind == 'a' ? t.total() / t.n : !t.n ? 0 : kind == 'l' ? t.lo : t.hi, t.fmt);
}
inline Value totals(Args &a, Ctx &x, char kind, size_t from = 0) {
    Tally t;
    Area k;
    Value e;
    if (a.size() == from + 1 && !hasForm && area(a[from], x, k) && clip(k).r1 - k.r0 >= 50000) {
        k = clip(k);
        t = split(k.r0, k.r1 + 1, [&](int r, int end, Tally &t) {
            for (; r < end; r++) {
                Row row = B.sheets[k.sh].rows[r];
                for (int c = k.c0; c <= k.c1 && c < (int)row.n; c++) {
                    double d;
                    u8 m;
                    if (row.c[c].len && row.c[c].kind == Raw && toNum(row.c[c].text(), d, m)) { t.add(d); if (!t.fmt) t.fmt = row.c[c].fmt ? row.c[c].fmt : m; }
                }
            }
        });
        e.fmt = t.fmt;
    } else e = numbers(a, x, [&](double d) { t.add(d); }, from);
    if (e.t) return e;
    if (kind == 'a' && !t.n) return err("#DIV/0!");
    return num(kind == 's' ? t.total() : kind == 'a' ? t.total() / t.n : !t.n ? 0 : kind == 'l' ? t.lo : t.hi, e.fmt);
}
inline Value spread(const vector<double> &v, bool sample, bool root) {
    if (v.size() < (sample ? 2 : 1)) return err("#DIV/0!");
    double m = 0, s = 0;
    for (double d : v) m += d / v.size();
    for (double d : v) s += (d - m) * (d - m);
    s /= v.size() - sample;
    return num(root ? sqrt(s) : s);
}
inline Value quantile(vector<double> v, double p) {
    if (v.empty() || !(p >= 0 && p <= 1)) return err("#NUM!");
    std::sort(v.begin(), v.end());
    double k = p * (v.size() - 1);
    size_t i = k;
    return num(v[i] + (i + 1 < v.size() ? (k - i) * (v[i + 1] - v[i]) : 0));
}
inline double annuity(double r, double n, double pmt, double pv, double fv, double due) {
    if (r == 0) return pv + pmt * n + fv;
    double g = pow(1 + r, n);
    return pv * g + pmt * (1 + r * due) * (g - 1) / r + fv;
}
template <class F> Value solve(F f, double g) {
    double a = g, b = g + 0.01, fa = f(a), fb = f(b);
    for (int i = 0; i < 200 && fabs(fb) > 1e-11; i++) {
        double c = b - fb * (b - a) / (fb - fa);
        if (!std::isfinite(c)) return err("#NUM!");
        if (c <= -1) c = (b - 1) / 2;
        a = b, fa = fb, b = c, fb = f(b);
        if (fabs(a - b) < 1e-14) break;
    }
    return std::isfinite(fb) && fabs(fb) < 1e-4 ? num(b, Percent) : err("#NUM!");
}
inline bool weekend(double d) { int w = ((int)floor(d) % 7 + 7) % 7; return w < 2; }
inline Value shiftMonth(double v, int by, bool end) {
    int y, m, d;
    civil(int(floor(v)), y, m, d);
    double first = dateOf(y, m + by, 1);
    civil(int(first), y, m, by);
    return num(first + (end ? monthDays(y, m) : std::min(d, monthDays(y, m))) - 1, Date);
}
inline Value logic(Args &a, Ctx &x, char op) {
    Value e;
    int n = 0, t = 0;
    each(a, x, [&](const Value &v, bool r) { if (v.t == Err) e = v; else if (v.t != Nil && !(r && v.t == Str)) { n++; t += truth(v); } });
    if (e.t) return e;
    return n ? boolean(op == '&' ? t == n : op == '|' ? t > 0 : t & 1) : err("#VALUE!");
}
inline Value search(Args &a, Ctx &x, bool exact) {
    STR(what, 0); STR(in, 1); OPT(from, 2, 1);
    if (!exact) { what = upper(what); in = upper(in); }
    if (from < 1 || from > chars(in) + 1) return err("#VALUE!");
    size_t p = in.find(what, offset(in, from - 1));
    return p == string::npos ? err("#VALUE!") : num(chars(string_view(in).substr(0, p)) + 1);
}
inline Value size(Args &a, Ctx &x, bool rows) {
    Area r;
    if (!area(a[0], x, r)) return err("#VALUE!");
    return num(rows ? r.r1 - r.r0 + 1 : r.c1 - r.c0 + 1);
}

inline const Fn fns[] = {
    {"SUM", "number1, number2, ...", 1, FN { return totals(a, x, 's'); }},
    {"AVERAGE", "number1, number2, ...", 1, FN { return totals(a, x, 'a'); }},
    {"MIN", "number1, number2, ...", 1, FN { return totals(a, x, 'l'); }},
    {"MAX", "number1, number2, ...", 1, FN { return totals(a, x, 'h'); }},
    {"COUNT", "value1, value2, ...", 1, FN { double n = 0; each(a, x, [&](const Value &v, bool) { n += v.t == Num; }); return num(n); }},
    {"COUNTA", "value1, value2, ...", 1, FN { double n = 0; each(a, x, [&](const Value &v, bool) { n += v.t != Nil; }); return num(n); }},
    {"COUNTBLANK", "range", 1, FN {
        Area r;
        if (!area(a[0], x, r)) return err("#VALUE!");
        double n = double(r.r1 - r.r0 + 1) * (r.c1 - r.c0 + 1);
        each(a, x, [&](const Value &v, bool) { n -= v.t != Nil && !(v.t == Str && v.s.empty()); });
        return num(n); }},
    {"PRODUCT", "number1, number2, ...", 1, FN { double p = 1; Value e = numbers(a, x, [&](double d) { p *= d; }); return e.t ? e : num(p); }},
    {"SUMSQ", "number1, number2, ...", 1, FN { double p = 0; Value e = numbers(a, x, [&](double d) { p += d * d; }); return e.t ? e : num(p); }},
    {"SUMPRODUCT", "array1, array2, ...", 1, FN {
        vector<Mat> m;
        for (auto &k : a) m.push_back(matrix(k, x));
        double s = 0;
        for (size_t i = 0; i < m[0].v.size(); i++) {
            double p = 1;
            for (auto &k : m) {
                if (k.w != m[0].w) return err("#VALUE!");
                Value v = i < k.v.size() ? k.v[i] : Value{};
                if (v.t == Err) return v;
                p *= v.t == Num || (v.t == Bool && m.size() == 1) ? v.n : 0;
            }
            s += p;
        }
        return num(s); }},
    {"SUMIF", "range, criterion, [sum_range]", 2, FN { return tally(a, x, a.size() > 2 ? 2 : 0, 0, 's'); }},
    {"AVERAGEIF", "range, criterion, [average_range]", 2, FN { return tally(a, x, a.size() > 2 ? 2 : 0, 0, 'a'); }},
    {"COUNTIF", "range, criterion", 2, FN {
        Area r;
        if (!area(a[0], x, r)) return err("#VALUE!");
        Crit c(arg(a, x, 1));
        r = clip(r);
        return num(split(r.r0, r.r1 + 1, [&](int i, int end, Tally &t) { for (; i < end; i++) for (int j = r.c0; j <= r.c1; j++) t.hits += matches(c, r.sh, i, j); }).hits); }},
    {"SUMIFS", "sum_range, range1, criterion1, ...", 3, FN { return tally(a, x, 0, 1, 's'); }},
    {"AVERAGEIFS", "average_range, range1, criterion1, ...", 3, FN { return tally(a, x, 0, 1, 'a'); }},
    {"MINIFS", "range, range1, criterion1, ...", 3, FN { return tally(a, x, 0, 1, 'l'); }},
    {"MAXIFS", "range, range1, criterion1, ...", 3, FN { return tally(a, x, 0, 1, 'h'); }},
    {"COUNTIFS", "range1, criterion1, ...", 2, FN { vector<Node> k(a.begin(), a.end()); k.insert(k.begin(), a[0]); return tally(k, x, 0, 1, 'c'); }},
    {"SUBTOTAL", "function_code, range1, ...", 2, FN {
        NUM(k, 0);
        int f = int(k) % 100;
        if (f == 1 || f == 4 || f == 5 || f == 9) return totals(a, x, f == 1 ? 'a' : f == 4 ? 'h' : f == 5 ? 'l' : 's', 1);
        double n = 0;
        if (f == 2 || f == 3) { each(a, x, [&](const Value &v, bool) { n += f == 2 ? v.t == Num : v.t != Nil; }, 1); return num(n); }
        return err("#VALUE!"); }},
    {"IF", "condition, value_if_true, [value_if_false]", 2, FN {
        Value c = arg(a, x, 0);
        return c.t == Err ? c : truth(c) ? arg(a, x, 1) : a.size() > 2 ? arg(a, x, 2) : boolean(false); }},
    {"IFS", "condition1, value1, condition2, value2, ...", 2, FN {
        for (size_t i = 0; i + 1 < a.size(); i += 2) { Value c = arg(a, x, i); if (c.t == Err) return c; if (truth(c)) return arg(a, x, i + 1); }
        return err("#N/A"); }},
    {"IFERROR", "value, value_if_error", 2, FN { Value v = arg(a, x, 0); return v.t == Err ? arg(a, x, 1) : v; }},
    {"IFNA", "value, value_if_na", 2, FN { Value v = arg(a, x, 0); return v.t == Err && v.s == "#N/A" ? arg(a, x, 1) : v; }},
    {"SWITCH", "expression, case1, value1, ..., [default]", 3, FN {
        Value v = arg(a, x, 0);
        size_t i = 1;
        for (; i + 1 < a.size(); i += 2) if (compare(v, arg(a, x, i)) == 0) return arg(a, x, i + 1);
        return i < a.size() ? arg(a, x, i) : err("#N/A"); }},
    {"CHOOSE", "index, value1, value2, ...", 2, FN { NUM(i, 0); return i < 1 || i >= a.size() ? err("#VALUE!") : arg(a, x, i); }},
    {"AND", "condition1, condition2, ...", 1, FN { return logic(a, x, '&'); }},
    {"OR", "condition1, condition2, ...", 1, FN { return logic(a, x, '|'); }},
    {"XOR", "condition1, condition2, ...", 1, FN { return logic(a, x, '^'); }},
    {"NOT", "condition", 1, FN { Value v = arg(a, x, 0); return v.t == Err ? v : boolean(!truth(v)); }},
    {"TRUE", "", 0, FN { return boolean(true); }},
    {"FALSE", "", 0, FN { return boolean(false); }},
    {"NA", "", 0, FN { return err("#N/A"); }},
    {"ISBLANK", "value", 1, FN { return boolean(arg(a, x, 0).t == Nil); }},
    {"ISNUMBER", "value", 1, FN { return boolean(arg(a, x, 0).t == Num); }},
    {"ISTEXT", "value", 1, FN { return boolean(arg(a, x, 0).t == Str); }},
    {"ISLOGICAL", "value", 1, FN { return boolean(arg(a, x, 0).t == Bool); }},
    {"ISERROR", "value", 1, FN { return boolean(arg(a, x, 0).t == Err); }},
    {"ISNA", "value", 1, FN { Value v = arg(a, x, 0); return boolean(v.t == Err && v.s == "#N/A"); }},
    {"ISEVEN", "number", 1, FN { NUM(v, 0); return boolean(fmod(trunc(v), 2) == 0); }},
    {"ISODD", "number", 1, FN { NUM(v, 0); return boolean(fmod(trunc(v), 2) != 0); }},
    MATH("ABS", fabs(v)), MATH("INT", floor(v)), MATH("SQRT", sqrt(v)), MATH("EXP", exp(v)), MATH("LN", v > 0 ? log(v) : NAN),
    MATH("LOG10", v > 0 ? log10(v) : NAN), MATH("SIN", sin(v)), MATH("COS", cos(v)), MATH("TAN", tan(v)), MATH("ASIN", asin(v)),
    MATH("ACOS", acos(v)), MATH("ATAN", atan(v)), MATH("RADIANS", v * M_PI / 180), MATH("DEGREES", v * 180 / M_PI),
    MATH("SIGN", (v > 0) - (v < 0)), MATH("FACT", v < 0 ? NAN : std::round(tgamma(trunc(v) + 1))),
    MATH("EVEN", copysign(ceil(fabs(v) / 2) * 2, v)), MATH("ODD", copysign(ceil((fabs(v) + 1) / 2) * 2 - 1, v < 0 ? -1 : 1)),
    {"ATAN2", "x, y", 2, FN { NUM(u, 0); NUM(v, 1); return num(atan2(v, u)); }},
    {"PI", "", 0, FN { return num(M_PI); }},
    {"LOG", "number, [base]", 1, FN { NUM(v, 0); OPT(b, 1, 10); return v > 0 && b > 0 && b != 1 ? num(r15(log(v) / log(b))) : err("#NUM!"); }},
    {"POWER", "base, exponent", 2, FN { NUM(v, 0); NUM(p, 1); return num(pow(v, p)); }},
    {"MOD", "number, divisor", 2, FN { NUM(v, 0); NUM(d, 1); return d == 0 ? err("#DIV/0!") : num(v - d * floor(v / d)); }},
    {"QUOTIENT", "numerator, denominator", 2, FN { NUM(v, 0); NUM(d, 1); return d == 0 ? err("#DIV/0!") : num(trunc(v / d)); }},
    {"ROUND", "number, [digits]", 1, FN { NUM(v, 0); OPT(d, 1, 0); return num(roundTo(v, d)); }},
    {"ROUNDUP", "number, [digits]", 1, FN { NUM(v, 0); OPT(d, 1, 0); double p = pow(10, trunc(d)); return num(copysign(ceil(r15(fabs(v) * p)) / p, v)); }},
    {"ROUNDDOWN", "number, [digits]", 1, FN { NUM(v, 0); OPT(d, 1, 0); double p = pow(10, trunc(d)); return num(trunc(r15(v * p)) / p); }},
    {"TRUNC", "number, [digits]", 1, FN { NUM(v, 0); OPT(d, 1, 0); double p = pow(10, trunc(d)); return num(trunc(r15(v * p)) / p); }},
    {"CEILING", "number, [factor]", 1, FN { NUM(v, 0); OPT(f, 1, 1); return num(f == 0 ? 0 : r15(ceil(r15(v / f)) * f)); }},
    {"FLOOR", "number, [factor]", 1, FN { NUM(v, 0); OPT(f, 1, 1); return num(f == 0 ? 0 : r15(floor(r15(v / f)) * f)); }},
    {"GCD", "number1, number2, ...", 1, FN { double g = 0; Value e = numbers(a, x, [&](double d) { d = fabs(trunc(d)); while (d) { double t = fmod(g, d); g = d; d = t; } }); return e.t ? e : num(g); }},
    {"LCM", "number1, number2, ...", 1, FN { double l = 1; Value e = numbers(a, x, [&](double d) { d = fabs(trunc(d)); double g = l, b = d; while (b) { double t = fmod(g, b); g = b; b = t; } l = g ? l / g * d : 0; }); return e.t ? e : num(l); }},
    {"COMBIN", "n, k", 2, FN { NUM(n, 0); NUM(k, 1); if (k < 0 || k > n || n > 1e6) return err("#NUM!"); double r = 1; for (int i = 1; i <= k; i++) r = r * (n - k + i) / i; return num(std::round(r)); }},
    {"RAND", "", 0, FN { return num(rand() / (RAND_MAX + 1.0)); }},
    {"RANDBETWEEN", "low, high", 2, FN { NUM(l, 0); NUM(h, 1); return h < l ? err("#NUM!") : num(ceil(l) + floor(rand() / (RAND_MAX + 1.0) * (floor(h) - ceil(l) + 1))); }},
    {"MEDIAN", "number1, number2, ...", 1, FN { LIST(v, 0, a.size()); return quantile(v, 0.5); }},
    {"PERCENTILE", "range, fraction", 2, FN { LIST(v, 0, 1); NUM(p, 1); return quantile(v, p); }},
    {"QUARTILE", "range, quartile", 2, FN { LIST(v, 0, 1); NUM(p, 1); return quantile(v, trunc(p) / 4); }},
    {"MODE", "number1, number2, ...", 1, FN {
        LIST(v, 0, a.size());
        std::sort(v.begin(), v.end());
        size_t best = 1;
        double m = 0;
        for (size_t i = 0, j; i < v.size(); i = j) { for (j = i; j < v.size() && v[j] == v[i];) j++; if (j - i > best) { best = j - i; m = v[i]; } }
        return best > 1 ? num(m) : err("#N/A"); }},
    {"STDEV", "number1, number2, ...", 1, FN { LIST(v, 0, a.size()); return spread(v, true, true); }},
    {"STDEVP", "number1, number2, ...", 1, FN { LIST(v, 0, a.size()); return spread(v, false, true); }},
    {"VAR", "number1, number2, ...", 1, FN { LIST(v, 0, a.size()); return spread(v, true, false); }},
    {"VARP", "number1, number2, ...", 1, FN { LIST(v, 0, a.size()); return spread(v, false, false); }},
    {"LARGE", "range, k", 2, FN { LIST(v, 0, 1); NUM(k, 1); if (k < 1 || k > v.size()) return err("#NUM!"); std::sort(v.rbegin(), v.rend()); return num(v[size_t(k) - 1]); }},
    {"SMALL", "range, k", 2, FN { LIST(v, 0, 1); NUM(k, 1); if (k < 1 || k > v.size()) return err("#NUM!"); std::sort(v.begin(), v.end()); return num(v[size_t(k) - 1]); }},
    {"RANK", "number, range, [ascending]", 2, FN {
        NUM(n, 0); LIST(v, 1, 2); OPT(up, 2, 0);
        double r = 1;
        bool hit = false;
        for (double d : v) { r += up ? d < n : d > n; hit |= d == n; }
        return hit ? num(r) : err("#N/A"); }},
    {"CORREL", "range1, range2", 2, FN {
        LIST(u, 0, 1); LIST(v, 1, 2);
        if (u.size() != v.size() || u.empty()) return err("#N/A");
        double mu = 0, mv = 0, p = 0, q = 0, r = 0;
        for (size_t i = 0; i < u.size(); i++) mu += u[i] / u.size(), mv += v[i] / v.size();
        for (size_t i = 0; i < u.size(); i++) p += (u[i] - mu) * (v[i] - mv), q += (u[i] - mu) * (u[i] - mu), r += (v[i] - mv) * (v[i] - mv);
        return q * r == 0 ? err("#DIV/0!") : num(p / sqrt(q * r)); }},
    {"VLOOKUP", "key, range, column_index, [approximate]", 3, FN { return table(a, x, true); }},
    {"HLOOKUP", "key, range, row_index, [approximate]", 3, FN { return table(a, x, false); }},
    {"XLOOKUP", "key, lookup_range, result_range, [if_missing], [match_mode]", 3, FN {
        Area l, r;
        Value key = arg(a, x, 0);
        if (key.t == Err) return key;
        if (!area(a[1], x, l) || !area(a[2], x, r)) return err("#VALUE!");
        OPT(mode, 4, 0);
        l = clip(l);
        bool v = l.c0 == l.c1;
        Value i = lookup(key, l, v, mode == -1 ? 1 : mode == 1 ? -1 : 0);
        if (i.t == Err) return a.size() > 3 && a[3].op != '0' ? arg(a, x, 3) : i;
        return v ? cellValue(r.sh, r.r0 + i.n, r.c0) : cellValue(r.sh, r.r0, r.c0 + i.n); }},
    {"MATCH", "key, range, [match_type]", 2, FN {
        Area r;
        Value key = arg(a, x, 0);
        if (key.t == Err) return key;
        if (!area(a[1], x, r)) return err("#VALUE!");
        OPT(mode, 2, 1);
        r = clip(r);
        Value i = lookup(key, r, r.c0 == r.c1, mode > 0 ? 1 : mode < 0 ? -1 : 0);
        return i.t == Err ? i : num(i.n + 1); }},
    {"INDEX", "range, row, [column]", 2, FN {
        Area r;
        if (!area(a[0], x, r)) return err("#VALUE!");
        NUM(i, 1); OPT(j, 2, 1);
        if (a.size() < 3 && r.r0 == r.r1) { j = i; i = 1; }
        if (i < 1 || j < 1 || i > r.r1 - r.r0 + 1.0 || j > r.c1 - r.c0 + 1) return err("#REF!");
        return cellValue(r.sh, r.r0 + int(i) - 1, r.c0 + int(j) - 1); }},
    {"INDIRECT", "reference_text", 1, FN { return err("#REF!"); }},
    {"OFFSET", "reference, rows, columns, [height], [width]", 3, FN { return err("#REF!"); }},
    {"ROW", "[reference]", 0, FN { Area r; return num((a.size() && area(a[0], x, r) ? r.r0 : x.r) + 1); }},
    {"COLUMN", "[reference]", 0, FN { Area r; return num((a.size() && area(a[0], x, r) ? r.c0 : x.c) + 1); }},
    {"ROWS", "range", 1, FN { return size(a, x, true); }},
    {"COLUMNS", "range", 1, FN { return size(a, x, false); }},
    {"ADDRESS", "row, column", 2, FN { NUM(r, 0); NUM(c, 1); return r < 1 || c < 1 || c > MaxCols ? err("#VALUE!") : str("$" + colName(c - 1) + "$" + std::to_string(long(r))); }},
    {"LEN", "text", 1, FN { STR(s, 0); return num(chars(s)); }},
    {"LEFT", "text, [count]", 1, FN { STR(s, 0); OPT(n, 1, 1); return n < 0 ? err("#VALUE!") : str(s.substr(0, offset(s, n))); }},
    {"RIGHT", "text, [count]", 1, FN { STR(s, 0); OPT(n, 1, 1); size_t l = chars(s); return n < 0 ? err("#VALUE!") : str(s.substr(offset(s, n > l ? 0 : l - size_t(n)))); }},
    {"MID", "text, start, count", 3, FN { STR(s, 0); NUM(p, 1); NUM(n, 2); if (p < 1 || n < 0) return err("#VALUE!"); s = s.substr(offset(s, p - 1)); return str(s.substr(0, offset(s, n))); }},
    {"UPPER", "text", 1, FN { STR(s, 0); return str(upper(s)); }},
    {"LOWER", "text", 1, FN { STR(s, 0); for (char &c : s) if (c >= 'A' && c <= 'Z') c += 32; return str(s); }},
    {"PROPER", "text", 1, FN { STR(s, 0); bool w = false; for (char &c : s) { c = w ? (c >= 'A' && c <= 'Z' ? c + 32 : c) : up(c); w = alpha(c) || c < 0; } return str(s); }},
    {"TRIM", "text", 1, FN { STR(s, 0); string o; for (char c : s) if (c != ' ' || (!o.empty() && o.back() != ' ')) o += c; if (!o.empty() && o.back() == ' ') o.pop_back(); return str(o); }},
    {"CONCAT", "value1, value2, ...", 1, FN { string s; Value e; each(a, x, [&](const Value &v, bool) { if (v.t == Err) e = v; s += show(v); }); return e.t ? e : str(s); }},
    {"CONCATENATE", "value1, value2, ...", 1, FN { string s; for (size_t i = 0; i < a.size(); i++) { STR(t, i); s += t; } return str(s); }},
    {"TEXTJOIN", "delimiter, ignore_empty, text1, ...", 3, FN {
        STR(d, 0);
        bool skip = truth(arg(a, x, 1)), first = true;
        string s;
        Value e;
        each(a, x, [&](const Value &v, bool) { if (v.t == Err) e = v; string t = show(v); if (skip && t.empty()) return; if (!first) s += d; first = false; s += t; }, 2);
        return e.t ? e : str(s); }},
    {"SUBSTITUTE", "text, search, replacement, [occurrence]", 3, FN {
        STR(s, 0); STR(f, 1); STR(t, 2); OPT(k, 3, 0);
        if (f.empty()) return str(s);
        string o;
        int n = 0;
        size_t i = 0, p;
        while ((p = s.find(f, i)) != string::npos) { o.append(s, i, p - i); o += ++n == k || !k ? t : f; i = p + f.size(); }
        return str(o + s.substr(i)); }},
    {"REPLACE", "text, start, count, replacement", 4, FN { STR(s, 0); NUM(p, 1); NUM(n, 2); STR(t, 3); if (p < 1 || n < 0) return err("#VALUE!"); size_t i = offset(s, p - 1); string tail = s.substr(i); return str(s.substr(0, i) + t + tail.substr(offset(tail, n))); }},
    {"FIND", "search, text, [start]", 2, FN { return search(a, x, true); }},
    {"SEARCH", "search, text, [start]", 2, FN { return search(a, x, false); }},
    {"EXACT", "text1, text2", 2, FN { STR(s, 0); STR(t, 1); return boolean(s == t); }},
    {"REPT", "text, count", 2, FN { STR(s, 0); NUM(n, 1); if (n < 0 || n * s.size() > 1e6) return err("#VALUE!"); string o; for (int i = 0; i < int(n); i++) o += s; return str(o); }},
    {"CHAR", "code", 1, FN { NUM(n, 0); return n < 1 || n > 0x10FFFF ? err("#VALUE!") : str(utf8(n)); }},
    {"CODE", "text", 1, FN { STR(s, 0); size_t i = 0; return s.empty() ? err("#VALUE!") : num(decode(s, i)); }},
    {"TEXT", "value, format", 2, FN { Value v = arg(a, x, 0); STR(f, 1); return v.t == Err ? v : str(textFmt(v, f)); }},
    {"VALUE", "text", 1, FN { NUM(v, 0); return num(v); }},
    {"N", "value", 1, FN { Value v = arg(a, x, 0); return v.t == Err ? v : num(v.n); }},
    {"T", "value", 1, FN { Value v = arg(a, x, 0); return v.t == Err || v.t == Str ? v : str(""); }},
    {"TODAY", "", 0, FN { time_t t = time(nullptr); tm l = *localtime(&t); return num(days(l.tm_year + 1900, l.tm_mon + 1, l.tm_mday), Date); }},
    {"NOW", "", 0, FN { time_t t = time(nullptr); tm l = *localtime(&t); return num(days(l.tm_year + 1900, l.tm_mon + 1, l.tm_mday) + (l.tm_hour * 3600 + l.tm_min * 60 + l.tm_sec) / 86400.0, DateTime); }},
    {"DATE", "year, month, day", 3, FN { NUM(y, 0); NUM(m, 1); NUM(d, 2); if (fabs(y) > 9999 || fabs(m) > 1e5 || fabs(d) > 1e7) return err("#NUM!"); return num(dateOf(y < 1900 ? y + 1900 : y, m, d), Date); }},
    {"DATEVALUE", "text", 1, FN { NUM(v, 0); return num(floor(v), Date); }},
    {"TIME", "hour, minute, second", 3, FN { NUM(h, 0); NUM(m, 1); NUM(s, 2); return num((h * 3600 + m * 60 + s) / 86400); }},
    PART("YEAR", y), PART("MONTH", m), PART("DAY", d), PART("HOUR", s / 3600 % 24), PART("MINUTE", s / 60 % 60), PART("SECOND", s % 60),
    {"WEEKDAY", "date, [type]", 1, FN { NUM(v, 0); OPT(t, 1, 1); int w = ((int)floor(v) % 7 + 7) % 7; return num(t == 1 ? (w + 6) % 7 + 1 : t == 2 ? (w + 5) % 7 + 1 : (w + 5) % 7); }},
    {"WEEKNUM", "date", 1, FN { NUM(v, 0); int y, m, d; civil(floor(v), y, m, d); int j = days(y, 1, 1); return num((int(floor(v)) - j + ((j % 7) + 6) % 7) / 7 + 1); }},
    {"DAYS", "end, start", 2, FN { NUM(e, 0); NUM(s, 1); return num(floor(e) - floor(s)); }},
    {"EDATE", "date, months", 2, FN { NUM(v, 0); NUM(m, 1); return fabs(m) > 1e5 ? err("#NUM!") : shiftMonth(v, m, false); }},
    {"EOMONTH", "date, months", 2, FN { NUM(v, 0); NUM(m, 1); return fabs(m) > 1e5 ? err("#NUM!") : shiftMonth(v, m, true); }},
    {"DATEDIF", "start, end, unit", 3, FN {
        NUM(s, 0); NUM(e, 1); STR(u, 2);
        if (e < s) return err("#NUM!");
        int y0, m0, d0, y1, m1, d1;
        civil(floor(s), y0, m0, d0);
        civil(floor(e), y1, m1, d1);
        int m = (y1 - y0) * 12 + m1 - m0 - (d1 < d0);
        u = upper(u);
        return u == "D" ? num(floor(e) - floor(s)) : u == "M" ? num(m) : u == "Y" ? num(m / 12) : u == "YM" ? num(m % 12) : err("#NUM!"); }},
    {"NETWORKDAYS", "start, end, [holidays]", 2, FN {
        NUM(s, 0); NUM(e, 1);
        if (fabs(e - s) > 1e6) return err("#NUM!");
        vector<double> h;
        numbers(a, x, [&](double d) { h.push_back(d); }, 2);
        double n = 0, l = floor(std::min(s, e)), r = floor(std::max(s, e));
        for (double d = l; d <= r; d++) n += !weekend(d) && std::find(h.begin(), h.end(), d) == h.end();
        return num(e < s ? -n : n); }},
    {"WORKDAY", "start, days, [holidays]", 2, FN {
        NUM(s, 0); NUM(n, 1);
        if (fabs(n) > 1e6) return err("#NUM!");
        vector<double> h;
        numbers(a, x, [&](double d) { h.push_back(d); }, 2);
        s = floor(s);
        for (int k = abs(int(n)); k > 0;) { s += n < 0 ? -1 : 1; k -= !weekend(s) && std::find(h.begin(), h.end(), s) == h.end(); }
        return num(s, Date); }},
    {"PMT", "rate, periods, present_value, [future_value], [due]", 3, FN { NUM(r, 0); NUM(n, 1); NUM(p, 2); OPT(f, 3, 0); OPT(d, 4, 0); return num(-annuity(r, n, 0, p, f, d) / annuity(r, n, 1, 0, 0, d), Money); }},
    {"FV", "rate, periods, payment, [present_value], [due]", 3, FN { NUM(r, 0); NUM(n, 1); NUM(p, 2); OPT(v, 3, 0); OPT(d, 4, 0); return num(-annuity(r, n, p, v, 0, d), Money); }},
    {"PV", "rate, periods, payment, [future_value], [due]", 3, FN { NUM(r, 0); NUM(n, 1); NUM(p, 2); OPT(f, 3, 0); OPT(d, 4, 0); return num(-annuity(r, n, p, 0, f, d) / pow(1 + r, n), Money); }},
    {"NPER", "rate, payment, present_value, [future_value], [due]", 3, FN { NUM(r, 0); NUM(p, 1); NUM(v, 2); OPT(f, 3, 0); OPT(d, 4, 0); if (r == 0) return p == 0 ? err("#NUM!") : num(-(v + f) / p); double k = p * (1 + r * d) / r; return num(log((k - f) / (v + k)) / log(1 + r)); }},
    {"RATE", "periods, payment, present_value, [future_value], [due], [guess]", 3, FN { NUM(n, 0); NUM(p, 1); NUM(v, 2); OPT(f, 3, 0); OPT(d, 4, 0); OPT(g, 5, 0.1); return solve([&](double r) { return annuity(r, n, p, v, f, d); }, g); }},
    {"NPV", "rate, value1, value2, ...", 2, FN { NUM(r, 0); double s = 0, k = 1; Value e = numbers(a, x, [&](double d) { s += d / (k *= 1 + r); }, 1); return e.t ? e : num(s, Money); }},
    {"IRR", "values, [guess]", 1, FN { LIST(v, 0, 1); OPT(g, 1, 0.1); if (v.size() < 2) return err("#NUM!"); return solve([&](double r) { double s = 0, k = 1; for (double d : v) { s += d / k; k *= 1 + r; } return s; }, g); }},
};
inline const Fn *findFn(const string &name) {
    for (auto &f : fns) if (name == f.name) return &f;
    return nullptr;
}

inline u32 mix(u32 a, u32 b, float t) {
    u32 o = 0;
    for (int k = 0; k < 24; k += 8) o |= u32((a >> k & 255) * (1 - t) + (b >> k & 255) * t + .5f) << k;
    return o;
}
struct Dress { Look look; u8 style = 0; };
inline Dress conditional(int sh, int r, int c, Dress d) {
    Dress top;
    for (Rule &q : B.sheets[sh].rules) {
        bool in = false;
        for (auto &a : q.on) in |= r >= a.r0 && r <= a.r1 && c >= a.c0 && c <= a.c1;
        if (!in) continue;
        if (!q.scale.empty()) {
            Value v = cellValue(sh, r, c);
            if (v.t != Num || top.look.fill) continue;
            if (q.at != B.clock) {
                q.at = B.clock;
                vector<double> all;
                for (Area a : q.on) { a = clip(a); for (int i = a.r0; i <= a.r1; i++) for (int j = a.c0; j <= a.c1; j++) if (Value k = cellValue(sh, i, j); k.t == Num) all.push_back(k.n); }
                std::sort(all.begin(), all.end());
                q.points.clear();
                for (auto &s : q.scale) {
                    double lo = all.empty() ? 0 : all[0], hi = all.empty() ? 0 : all.back();
                    q.points.push_back(s.type == "min" ? lo : s.type == "max" ? hi : s.type == "percent" ? lo + (hi - lo) * s.value / 100 : s.type == "percentile" ? quantile(all, s.value / 100).n : s.value);
                }
            }
            size_t i = 0, n = q.points.size();
            while (i + 2 < n && v.n > q.points[i + 1]) i++;
            double span = q.points[i + 1] - q.points[i], t = span ? std::clamp((v.n - q.points[i]) / span, 0., 1.) : 0;
            top.look.fill = mix(q.scale[i].color, q.scale[i + 1].color, t) | 0xff000000;
            continue;
        }
        int dr = r - q.on[0].r0, dc = c - q.on[0].c0;
        if (q.gen != B.gen) { q.root = Parser{q.test.c_str(), {sh, q.on[0].r0, q.on[0].c0}}.parse(); q.gen = B.gen; }
        Ctx x{sh, r, c, dr, dc};
        Value v = eval(q.root, x);
        if (v.t == Err || !truth(v)) continue;
        if (!top.look.fill) top.look.fill = q.look.fill;
        if (!top.look.ink) top.look.ink = q.look.ink;
        top.style |= q.style;
        if (q.stop) break;
    }
    if (top.look.fill) d.look.fill = top.look.fill;
    if (top.look.ink) d.look.ink = top.look.ink;
    d.style |= top.style;
    return d;
}
