#pragma once
#include "files.hpp"
#include <chrono>
#include <deque>
#include <functional>
#include <stdexcept>
#include <utility>

struct Json {
    enum Type { Null, Bool, Num, Str, Arr, Obj } t = Null;
    string_view raw;
    string s;
    double n = 0;
    vector<std::pair<string, Json>> k;
    const Json &operator[](string_view key) const { static const Json none; for (auto &[a, b] : k) if (t == Obj && a == key) return b; return none; }
    bool has(string_view key) const { return (*this)[key].t != Null; }
    string text(const string &other = "") const { return t == Str ? s : other; }
    int integer(int other) const { return t == Num ? int(std::clamp(n, -1e9, 1e9)) : other; }
};
struct JsonReader {
    const char *p, *e;
    bool bad = false;
    void space() { while (p < e && strchr(" \t\r\n", *p) && *p) p++; }
    u32 hex() { u32 v = 0; for (int i = 0; i < 4; i++, p++) { int d = p < e ? isdigit((u8)*p) ? *p - '0' : isxdigit((u8)*p) ? up(*p) - 'A' + 10 : -1 : -1; if (d < 0) { bad = true; return 0; } v = v * 16 + d; } return v; }
    string str() {
        string o;
        for (p++; p < e && *p != '"';) {
            if (*p != '\\') { o += *p++; continue; }
            if (++p >= e) break;
            char c = *p++;
            if (c != 'u') { o += c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c == 'b' ? '\b' : c == 'f' ? '\f' : c; continue; }
            u32 v = hex();
            if (v >= 0xD800 && v < 0xDC00 && e - p > 6 && p[0] == '\\' && p[1] == 'u') { p += 2; v = 0x10000 + ((v - 0xD800) << 10) + ((hex() - 0xDC00) & 0x3ff); }
            o += utf8(v);
        }
        if (p < e) p++; else bad = true;
        return o;
    }
    Json value(int depth = 0) {
        Json j;
        space();
        const char *from = p;
        if (p >= e || depth > 60) { bad = true; return j; }
        if (*p == '"') { j.t = Json::Str; j.s = str(); }
        else if (*p == '{' || *p == '[') {
            char end = *p++ == '{' ? '}' : ']';
            j.t = end == '}' ? Json::Obj : Json::Arr;
            for (space(); !bad && p < e && *p != end; space()) {
                string key;
                if (end == '}') { if (*p != '"') { bad = true; break; } key = str(); space(); if (p >= e || *p++ != ':') { bad = true; break; } }
                j.k.push_back({std::move(key), value(depth + 1)});
                space();
                if (p < e && *p == ',') p++;
                else if (p >= e || *p != end) bad = true;
            }
            if (p < e) p++; else bad = true;
        } else {
            while (p < e && !strchr(",]} \t\r\n", *p)) p++;
            string_view w(from, p - from);
            if (w == "true" || w == "false") { j.t = Json::Bool; j.n = w == "true"; }
            else if (w != "null") { char *z; string c(w); j.t = Json::Num; j.n = strtod(c.c_str(), &z); if (c.empty() || *z || c.find_first_not_of("0123456789+-.eE") != string::npos || (c.size() > 1 && c[c[0] == '-'] == '0' && isdigit(c[1 + (c[0] == '-')]))) bad = true; }
        }
        j.raw = {from, size_t(p - from)};
        return j;
    }
};
inline Json parseJson(string_view s) { JsonReader r{s.data(), s.data() + s.size()}; Json j = r.value(); r.space(); return r.bad || r.p != r.e ? Json{} : j; }
inline string jstr(string_view s) {
    string o = "\"";
    for (size_t i = 0; i < s.size();) {
        u8 c = s[i];
        int n = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
        for (int k = 1; k < n; k++) if (i + k >= s.size() || (s[i + k] & 0xC0) != 0x80) n = 0;
        if (!n) { o += "\\ufffd"; i++; continue; }
        if (c == '"' || c == '\\') { o += '\\'; o += c; }
        else if (c < 32) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o.append(s, i, n);
        i += n;
    }
    return o + '"';
}

inline long seen = 0;
inline string picked;

inline int addSheet(string name) {
    csv.finish();
    int n = B.sheets.size() + 1;
    while (name.empty() || sheetIndex(name) >= 0) name = "Sheet" + std::to_string(n++);
    B.sheets.push_back({name, {}, {}, {}});
    B.dirty = true;
    B.saved = SIZE_MAX;
    reparse();
    return B.sheets.size() - 1;
}
inline const char *badName(const string &s, int self) {
    if (sheetIndex(s) >= 0 && sheetIndex(s) != self) return "Another sheet has that name";
    return s.empty() || s.size() > 31 || s.find_first_of("[]:*?/\\") != string::npos ? "Use up to 31 characters, without [ ] : * ? / \\" : nullptr;
}
inline void renameSheet(int i, const string &s) {
    csv.finish();
    string was = B.sheets[i].name;
    auto swap = [&](Cell &q) { if (q.kind == Form) q.f->src = mapRefs(q.f->src, [&](Span &z) { if (upper(z.sheet) == upper(was)) z.sheet = s; return true; }); };
    for (auto &h : B.sheets) for (auto &row : h.rows) for (u32 k = 0; k < row.n; k++) swap(row.c[k]);
    for (auto &h : B.sheets) for (auto &q : h.rules) q.test = mapRefs(q.test, [&](Span &z) { if (upper(z.sheet) == upper(was)) z.sheet = s; return true; });
    for (auto *u : {&B.undo, &B.redo}) for (auto &l : *u) for (auto &q : l) if (q.k == Step::Swap) swap(q.cell);
    B.sheets[i].name = s;
    reparse();
    B.dirty = true;
    B.saved = SIZE_MAX;
}
inline void dropSheet(int i) {
    csv.finish();
    B.sheets.erase(B.sheets.begin() + i);
    auto fix = [&](Area &a) { a.sh = a.sh == i ? -1 : a.sh - (a.sh > i); };
    for (auto &h : B.sheets) {
        for (auto &q : h.rules) for (auto &a : q.on) fix(a);
        for (auto &m : h.merged) fix(m);
        for (auto &q : h.charts) for (auto &e : q.series) fix(e.title), fix(e.cat), fix(e.val);
    }
    B.undo.clear();
    B.redo.clear();
    B.cur = 0;
    reparse();
    B.dirty = true;
    B.saved = SIZE_MAX;
}
inline Chart chartOf(Area z, int kind) {
    Chart h;
    bool turn = z.c1 - z.c0 > z.r1 - z.r0;
    int n = turn ? z.c1 - z.c0 + 1 : z.r1 - z.r0 + 1, m = turn ? z.r1 - z.r0 + 1 : z.c1 - z.c0 + 1;
    auto at = [&](int i, int j) { return turn ? std::pair{z.r0 + j, z.c0 + i} : std::pair{z.r0 + i, z.c0 + j}; };
    auto span = [&](int i0, int i1, int j) { auto [a, b] = at(i0, j); auto [c, d] = at(i1, j); return Area{z.sh, b, a, d, c}; };
    auto kindAt = [&](int i, int j) { auto [r, c] = at(i, j); const Cell *q = find(z.sh, r, c); if (!q || !q->len) return -1; Value v = cellValue(z.sh, r, c); return v.t != Num ? 0 : v.fmt >= Date || q->fmt >= Date ? 2 : 1; };
    bool corner = n > 1 && m > 1 && kindAt(0, 0) < 0, head = corner, names = corner, date = false;
    for (int j = m > 1; j < std::min(m, 50); j++) head |= n > 1 && !kindAt(0, j);
    for (int i = head; i < std::min(n, 50); i++) { int k = kindAt(i, 0); names |= m > 1 && (k == 0 || k == 2); date |= k == 2; }
    if (names && !head) head = n > 1 && kindAt(0, 0) == 0 && m > 1 && kindAt(1, 0) == 2;
    h.kind = kind >= 0 ? kind : (names && date) || n > 40 ? Chart::Line : Chart::Column;
    for (int j = names; j < std::min(m, 60); j++) {
        Series s;
        if (head) s.title = span(0, 0, j);
        if (names) s.cat = span(head, n - 1, 0);
        s.val = span(head, n - 1, j);
        h.series.push_back(s);
    }
    return h;
}
inline bool sortRows(int sh, int from, int c, bool down) {
    csv.finish();
    for (auto &m : B.sheets[sh].merged) if (m.r1 >= from && m.r0 != m.r1) return false;
    int n = (int)B.sheets[sh].rows.size() - from;
    if (n < 2) return true;
    struct Key { union { double n; u64 head; }; const char *s; u32 len, i; u8 t; };
    vector<Key> keys(n);
    std::deque<string> texts;
    int parts = hasForm || n < 50000 ? 1 : cores();
    auto edge = [&](int i) { return long(n) * i / parts; };
    auto cmp = [](const Key &a, const Key &b) {
        if (a.t != b.t) return a.t < b.t ? -1 : 1;
        if (a.t == Num || a.t == Bool) return (a.n > b.n) - (a.n < b.n);
        if (a.head != b.head) return a.head < b.head ? -1 : 1;
        for (u32 i = 8, m = std::min(a.len, b.len); i < m; i++) if (int d = (u8)up(a.s[i]) - (u8)up(b.s[i])) return d;
        return (a.len > b.len) - (a.len < b.len);
    };
    auto less = [&](const Key &a, const Key &b) { return !a.t || !b.t ? a.t && !b.t : down ? cmp(b, a) < 0 : cmp(a, b) < 0; };
    parallel(parts, [&](int part) {
        for (int i = edge(part); i < edge(part + 1); i++) {
            const Cell *q = find(sh, from + i, c);
            Key &k = keys[i];
            k = {{0}, nullptr, 0, u32(i), Nil};
            u8 f;
            if (!q || (q->kind != Form && !q->len)) continue;
            if (q->kind == Raw && toNum(q->text(), k.n, f)) { k.t = Num; continue; }
            Value v = cellValue(sh, from + i, c);
            k.t = v.t, k.n = v.n;
            if (v.t != Str && v.t != Err) continue;
            if (q->kind == Form) { texts.push_back(v.s); k.s = texts.back().data(), k.len = texts.back().size(); }
            else k.s = q->s, k.len = q->len;
            k.head = 0;
            for (u32 j = 0; j < 8; j++) k.head = k.head << 8 | (j < k.len ? (u8)up(k.s[j]) : 0);
        }
        std::stable_sort(keys.begin() + edge(part), keys.begin() + edge(part + 1), less);
    });
    vector<Key> other(parts > 1 ? n : 0);
    for (int w = 1; w < parts; w *= 2) {
        parallel((parts + 2 * w - 1) / (2 * w), [&](int j) {
            auto at = [&](int i) { return keys.begin() + edge(std::min(i, parts)); };
            int a = 2 * w * j;
            std::merge(at(a), at(a + w), at(a + w), at(a + 2 * w), other.begin() + edge(a), less);
        });
        keys.swap(other);
    }
    Step s{Step::Order, sh, from, 0};
    s.order.resize(n);
    for (int i = 0; i < n; i++) s.order[i] = keys[i].i;
    vector<u32> order = s.order;
    vector<Step> st;
    step(st, std::move(s));
    if (!B.sheets[sh].merged.empty()) {
        Step k = kit(sh);
        vector<int> to(n);
        for (int i = 0; i < n; i++) to[order[i]] = from + i;
        for (auto &m : k.kit->merged) if (m.r0 >= from && m.r0 < from + n) m.r0 = m.r1 = to[m.r0 - from];
        step(st, std::move(k));
    }
    for (int i = 0; hasForm && i < n; i++) {
        Row row = B.sheets[sh].rows[from + i];
        for (u32 k = 0; k < row.n; k++) if (row.c[k].kind == Form && (int)order[i] != i) {
            Cell o = row.c[k];
            int was = from + order[i];
            Cell q = formula(mapRefs(o.f->src, [&](Span &z) {
                for (Ref *e : {&z.a, &z.b}) if (z.sheet.empty() && !e->ar && e->r == was) e->r = from + i;
                return true;
            }));
            q.dress(o);
            put(st, sh, from + i, k, q);
        }
    }
    apply(std::move(st));
    return true;
}

struct Tool { const char *name, *about, *schema; bool reads; };
#define SHEET "\"sheet\":{\"type\":\"string\",\"description\":\"Sheet name. Default: the active sheet\"}"
#define RANGE "\"range\":{\"type\":\"string\",\"description\":\"A1:C9, B2, C:C or 5:5\"}"
inline const Tool tools[] = {
    {"overview", "Describe the workbook: file, sheets with their size, active sheet and the cells the user has selected. Call it first.", R"({"type":"object","properties":{}})", true},
    {"read", "Read cells as tab separated text with row numbers and column letters. Long results are cut and say where to continue.", "{\"type\":\"object\",\"properties\":{" SHEET "," RANGE ",\"formulas\":{\"type\":\"boolean\",\"description\":\"Show formulas and raw input in place of displayed values\"}}}", true},
    {"evaluate", "Calculate a formula without writing it, for example SUMIFS(C:C,A:A,\"Lima\"). Best way to answer questions about large sheets.", "{\"type\":\"object\",\"properties\":{" SHEET ",\"formula\":{\"type\":\"string\"}},\"required\":[\"formula\"]}", true},
    {"write", "Write a block of cells starting at one cell. Strings that begin with = are formulas in Excel syntax with comma separators. null keeps a cell, an empty string clears it. Reports formulas that give errors.", "{\"type\":\"object\",\"properties\":{" SHEET ",\"at\":{\"type\":\"string\",\"description\":\"Top left cell, for example A1\"},\"rows\":{\"type\":\"array\",\"items\":{\"type\":\"array\",\"items\":{\"type\":[\"string\",\"number\",\"boolean\",\"null\"]}}}},\"required\":[\"at\",\"rows\"]}", false},
    {"fill", "Put one formula or value in every cell of a range. Relative references move with each cell, as when dragging down.", "{\"type\":\"object\",\"properties\":{" SHEET "," RANGE ",\"value\":{\"type\":\"string\",\"description\":\"As it should be in the first cell\"}},\"required\":[\"range\",\"value\"]}", false},
    {"clear", "Empty the cells of a range and keep their format.", "{\"type\":\"object\",\"properties\":{" SHEET "," RANGE "},\"required\":[\"range\"]}", false},
    {"format", "Change how cells look. Only the given properties change.", "{\"type\":\"object\",\"properties\":{" SHEET "," RANGE R"(,"bold":{"type":"boolean"},"italic":{"type":"boolean"},"underline":{"type":"boolean"},"strike":{"type":"boolean"},"align":{"type":"string","enum":["auto","left","center","right"]},"number":{"type":"string","enum":["general","number","money","percent","date","datetime"]},"decimals":{"type":"integer"},"fill":{"type":"string","description":"#RRGGBB or none"},"color":{"type":"string","description":"Text color, #RRGGBB or none"},"width":{"type":"integer","description":"Column width in pixels"},"border":{"type":"string","enum":["all","outside","top","bottom","left","right","none"]},"border_color":{"type":"string","description":"#RRGGBB. Default: the text color"},"border_style":{"type":"string","enum":["thin","medium","thick","dashed","dotted","double"]},"merge":{"type":"boolean","description":"Join the range into one cell and keep its first value, or split it"}},"required":["range"]})", false},
    {"find", "Search text in every sheet, or replace it in values and formulas. Ignores upper and lower case.", "{\"type\":\"object\",\"properties\":{" SHEET ",\"text\":{\"type\":\"string\"},\"replace\":{\"type\":\"string\",\"description\":\"New text. Leave out to only search\"}},\"required\":[\"text\"]}", false},
    {"copy", "Copy or move a block with its formats. Copied formulas adjust their relative references. Formulas elsewhere do not follow a moved block.", "{\"type\":\"object\",\"properties\":{" SHEET "," RANGE R"(,"to":{"type":"string","description":"Top left cell of the target, for example F1 or Sheet2!A1"},"move":{"type":"boolean"}},"required":["range","to"]})", false},
    {"highlight", "Conditional format that stays up to date. Use test for a rule, low and high for a color scale, or neither to remove the rules of a range.", "{\"type\":\"object\",\"properties\":{" SHEET "," RANGE R"(,"test":{"type":"string","description":"Formula for the top left cell, for example $C2>100. It moves with each cell"},"fill":{"type":"string","description":"#RRGGBB"},"color":{"type":"string","description":"Text color, #RRGGBB"},"bold":{"type":"boolean"},"low":{"type":"string","description":"#RRGGBB of the smallest value"},"high":{"type":"string","description":"#RRGGBB of the largest value"}},"required":["range"]})", false},
    {"chart", "Add, change or delete a chart. It follows its cells. For add give a range with headers and labels. overview lists the charts and their numbers.", "{\"type\":\"object\",\"properties\":{" SHEET "," RANGE R"(,"action":{"type":"string","enum":["add","change","delete"]},"number":{"type":"integer","description":"Which chart to change or delete"},"kind":{"type":"string","enum":["column","bar","line","pie"]},"stacked":{"type":"boolean"},"title":{"type":"string"},"at":{"type":"string","description":"Cell for its top left corner, for example H2"}},"required":["action"]})", false},
    {"import", "Add the sheets of another .xlsx, .ods, .csv or .tsv file to this workbook, to compare or combine data.", R"({"type":"object","properties":{"path":{"type":"string"}},"required":["path"]})", false},
    {"undo", "Undo the last changes to cells. Use it only for your own changes.", R"({"type":"object","properties":{"count":{"type":"integer"}}})", false},
    {"show", "Select a range in the user's window and scroll to it, or show only the rows of the active sheet that match. Only for a workbook open in a window.", "{\"type\":\"object\",\"properties\":{" SHEET "," RANGE R"(,"column":{"type":"string","description":"Column letter to filter"},"filter":{"type":"string","description":"Text to match, or a condition like >100. Empty shows all rows"}}})", true},
    {"structure", "Insert or delete whole rows or columns. Formulas adjust.", "{\"type\":\"object\",\"properties\":{" SHEET R"(,"action":{"type":"string","enum":["insert","delete"]},"at":{"type":"string","description":"First row number or column letter"},"count":{"type":"integer"}},"required":["action","at"]})", false},
    {"sort", "Sort all rows of a sheet by one column.", "{\"type\":\"object\",\"properties\":{" SHEET R"(,"column":{"type":"string"},"descending":{"type":"boolean"},"header":{"type":"boolean","description":"Keep the first row in place. Default true"}},"required":["column"]})", false},
    {"sheet", "Add, rename or delete a sheet, or freeze its first rows.", R"({"type":"object","properties":{"action":{"type":"string","enum":["add","rename","delete","freeze"]},"name":{"type":"string"},"new_name":{"type":"string"},"rows":{"type":"integer","description":"Rows to freeze"}},"required":["action","name"]})", false},
    {"save", "Save the workbook. Without path it saves to its own file. Use .xlsx to keep formulas, formats and several sheets.", R"({"type":"object","properties":{"path":{"type":"string","description":".xlsx, .csv or .tsv"},"overwrite":{"type":"boolean","description":"Replace another existing file. Only if the user agreed"}}})", false},
    {"open", "Open a .xlsx, .ods, .csv or .tsv file, or start an empty workbook if path is missing. A file already open in a Rulo window is edited there, live.", R"({"type":"object","properties":{"path":{"type":"string"},"discard":{"type":"boolean","description":"Drop unsaved changes of the current workbook"}}})", false},
};
#undef SHEET
#undef RANGE

[[noreturn]] inline void refuse(const string &s) { throw std::runtime_error(s); }
inline string fullPath(string p) {
    const char *h = getenv("HOME");
    if (p.starts_with("~/") && h) p = h + p.substr(1);
    char real[PATH_MAX];
    return realpath(p.c_str(), real) ? real : p;
}
inline int usedCols(int sh) { u32 n = 0; for (auto &r : B.sheets[sh].rows) n = std::max<u32>(n, r.n); return n; }
inline int rowLimit(int sh) { return std::max<int>(1048576, B.sheets[sh].rows.size()); }
inline int sheetArg(const Json &a, const string &other = "") {
    string n = a["sheet"].text(other);
    int i = n.empty() ? B.cur : sheetIndex(n);
    if (i < 0) refuse("There is no sheet named " + n);
    return i;
}
inline Area areaArg(const Json &a, const char *key) {
    string s = a[key].text();
    const char *p = s.c_str();
    Span q;
    if (!scanSpan(p, q) || *p) refuse("Use a range like A1:C9 in " + string(key));
    int sh = sheetArg(a, q.sheet), rows = std::max<int>(1, B.sheets[sh].rows.size()), cols = std::max(1, usedCols(sh));
    Area z{sh, std::min(q.a.c, q.b.c), std::min(q.a.r, q.b.r), std::max(q.a.c, q.b.c), std::max(q.a.r, q.b.r)};
    if (z.r0 < 0) z.r0 = 0, z.r1 = rows - 1;
    if (z.c0 == 0 && z.c1 >= MaxCols - 1) z.c1 = cols - 1;
    if (z.r1 >= rowLimit(sh)) z.r1 = std::max(z.r0, rows - 1);
    if (z.r0 >= rowLimit(sh) || z.c1 >= MaxCols) refuse("That is outside the sheet");
    if (long(z.r1 - z.r0 + 1) * (z.c1 - z.c0 + 1) > 2000000) refuse("That range is too large. Use up to 2 million cells");
    return z;
}
inline string areaStr(const Area &a) { return refStr({a.c0, a.r0}) + ":" + refStr({a.c1, a.r1}); }
inline u32 colorArg(const string &s) {
    if (s == "none") return 0;
    if (s.size() != 7 || s[0] != '#' || s.find_first_not_of("0123456789abcdefABCDEF", 1) != string::npos) refuse("Write colors as #RRGGBB");
    return 0xff000000 | strtoul(s.c_str() + 1, nullptr, 16);
}
[[noreturn]] inline void shut(const Area &m) { refuse("That includes the merged cell " + areaStr(m) + ". Write only to " + refStr({m.c0, m.r0}) + ", or split it first with format and merge false"); }
inline void whole(const Area &z) { for (auto &m : B.sheets[z.sh].merged) if (meets(m, z) && !(holds(z, m.r0, m.c0) && (m.r0 == m.r1 || z.r1 == m.r0) && (m.c0 == m.c1 || z.c1 == m.c0))) shut(m); }
inline const char *const chartKinds[] = {"column", "bar", "line", "pie"};
inline void touch() { B.dirty = true; B.saved = SIZE_MAX; }
inline string finishWrite(vector<Step> st, const Area &a) {
    apply(std::move(st));
    auto &width = B.sheets[a.sh].width;
    string bad;
    int errors = 0;
    bool late = false;
    auto stop = std::chrono::steady_clock::now() + std::chrono::milliseconds(300);
    if ((int)width.size() <= a.c1) width.resize(a.c1 + 1);
    for (int r = a.r0; r <= a.r1 && !late; r++) for (int c = a.c0; c <= a.c1 && !late; c++) {
        const Cell *q = find(a.sh, r, c);
        if (!q || !q->len) continue;
        late = q->kind == Form && std::chrono::steady_clock::now() > stop;
        if (r - a.r0 < 300) width[c] = std::max(width[c], std::clamp(int(display(a.sh, r, c).size()) * 8 + 20, 64, 340));
        if (q->kind != Form) continue;
        Value v = cellValue(a.sh, r, c);
        if (v.t == Err && errors++ < 10) bad += " " + refStr({c, r}) + " " + v.s;
    }
    return "Changed " + areaStr(a) + (errors ? ". " + std::to_string(errors) + " formulas give errors:" + bad : "") + (late ? ". Only the first formulas were checked for errors" : "");
}
inline string overview() {
    string o = "{\"file\":" + (B.path.empty() ? "null" : jstr(fullPath(B.path))) + ",\"unsaved\":" + (B.dirty ? "true" : "false") + ",\"active\":" + jstr(B.sheets[B.cur].name) + (picked.empty() ? "" : ",\"selected\":" + jstr(picked)) + ",\"sheets\":[";
    for (int i = 0; i < (int)B.sheets.size(); i++) {
        int c = usedCols(i);
        o += (i ? ",{" : "{") + string("\"name\":") + jstr(B.sheets[i].name) + ",\"rows\":" + std::to_string(lastRow(i)) + ",\"last_column\":" + (c ? jstr(colName(c - 1)) : "null") + ",\"frozen_rows\":" + std::to_string(B.sheets[i].frozen);
        if (auto &m = B.sheets[i].merged; !m.empty()) { o += ",\"merged\":["; for (size_t k = 0; k < std::min<size_t>(m.size(), 50); k++) o += (k ? ",\"" : "\"") + areaStr(m[k]) + "\""; o += "]"; }
        if (auto &h = B.sheets[i].charts; !h.empty()) { o += ",\"charts\":["; for (size_t k = 0; k < h.size(); k++) o += string(k ? "," : "") + "{\"number\":" + std::to_string(k + 1) + ",\"kind\":\"" + chartKinds[h[k].kind] + "\",\"title\":" + jstr(h[k].title) + ",\"at\":\"" + refStr({h[k].c, h[k].r}) + "\"}"; o += "]"; }
        o += "}";
    }
    return o + "]}";
}
inline string import(const string &path) {
    string u = upper(path), out;
    if (!u.ends_with(".XLSX") && !isOds(u) && !u.ends_with(".CSV") && !u.ends_with(".TSV")) refuse("Use a path that ends in .xlsx, .ods, .csv or .tsv");
    Book old = std::move(B);
    bool forms = hasForm, ok = load(path);
    if (ok) {
        csv.finish();
        string stem = path.substr(path.rfind('/') + 1);
        stem.resize(std::min<size_t>(stem.rfind('.'), 24));
        for (int i = 0; i < (int)B.sheets.size(); i++) {
            string base = isXlsx(path) || isOds(path) ? B.sheets[i].name : stem, n = base;
            auto taken = [&] { for (auto &s : old.sheets) if (upper(s.name) == upper(n)) return true; int at = sheetIndex(n); return at >= 0 && at != i; };
            if (badName(n, -1) && sheetIndex(n) != i) n = base = "Import";
            for (int k = 2; taken(); k++) n = base.substr(0, 27) + " " + std::to_string(k);
            if (n != B.sheets[i].name) renameSheet(i, n);
            out += (i ? ", " : "") + n;
        }
        bool comma = B.comma;
        for (auto &s : B.sheets) for (auto &row : s.rows) for (u32 c = 0; c < row.n; c++) {
            Cell &q = row.c[c];
            double d;
            u8 f;
            if (comma != old.comma && q.kind == Raw && toNum(q.text(), d, f) && !f) {
                Cell was = q;
                B.comma = old.comma;
                q = typed(localize(general(d)));
                q.dress(was);
                B.comma = comma;
            }
        }
        std::swap(B.looks, old.looks);
        for (auto &s : B.sheets) {
            for (auto &row : s.rows) for (u32 c = 0; c < row.n; c++) if (row.c[c].look) row.c[c].look = lookId(old.looks[row.c[c].look]);
            for (auto &q : s.rules) { q.gen = 0; q.at = 0; for (auto &o : q.on) o.sh += old.sheets.size(); }
            for (auto &m : s.merged) m.sh += old.sheets.size();
            for (auto &h : s.charts) for (auto &e : h.series) for (Area *o : {&e.title, &e.cat, &e.val}) if (o->sh >= 0) o->sh += old.sheets.size();
            s.mod.clear();
        }
        std::swap(B.looks, old.looks);
        for (auto &s : B.sheets) old.sheets.push_back(std::move(s));
        old.clock = std::max(old.clock, B.clock) + 1;
        old.gen = std::max(old.gen, B.gen);
    }
    B = std::move(old);
    hasForm = hasForm || forms;
    csv.buf = nullptr;
    indexes.clear();
    if (!ok) refuse("Cannot open " + path);
    reparse();
    touch();
    return "Added " + out;
}
inline string useTool(const string &name, const Json &a) {
    csv.finish();
    if (name == "overview") return overview();
    if (name == "read") {
        int sh = sheetArg(a), rows = lastRow(sh);
        Area z = a.has("range") ? areaArg(a, "range") : Area{sh, 0, 0, std::max(0, usedCols(sh) - 1), std::max(0, rows - 1)};
        z.r1 = std::min<int>(z.r1, (int)B.sheets[z.sh].rows.size() - 1);
        z.c1 = std::min(z.c1, std::max(z.c0, usedCols(z.sh) - 1));
        if (z.r1 < z.r0) return "These cells are empty";
        string o = "row";
        for (int c = z.c0; c <= z.c1; c++) o += "\t" + colName(c);
        for (int r = z.r0; r <= z.r1; r++) {
            if (o.size() > 40000) return o + "\nCut here. Continue from row " + std::to_string(r + 1) + " of " + std::to_string(z.r1 + 1);
            o += "\n" + std::to_string(r + 1);
            for (int c = z.c0; c <= z.c1; c++) {
                const Cell *q = find(z.sh, r, c);
                string s = !q || !q->len ? "" : a["formulas"].n ? source(*q) : display(z.sh, r, c);
                if (s.size() > 2000) s = s.substr(0, 2000) + "...";
                o += '\t';
                quote(o, s, '\t');
            }
        }
        return o;
    }
    if (name == "evaluate") {
        int was = B.cur, sh = sheetArg(a);
        string f = a["formula"].text();
        if (f.starts_with("=")) f.erase(0, 1);
        B.cur = sh;
        Value v = evaluate(f);
        B.cur = was;
        return show(v);
    }
    if (name == "write") {
        Area z = areaArg(a, "at");
        const Json &rows = a["rows"];
        if (rows.t != Json::Arr || rows.k.empty()) refuse("rows must be a list of rows");
        size_t w = 1;
        for (auto &[_, row] : rows.k) { if (row.t != Json::Arr) refuse("Each row must be a list"); w = std::max(w, row.k.size()); }
        if (z.r0 + rows.k.size() > (size_t)rowLimit(z.sh) || z.c0 + w > (size_t)MaxCols) refuse("That does not fit in the sheet");
        for (auto &m : B.sheets[z.sh].merged) for (int r = std::max(m.r0, z.r0); r <= std::min(m.r1, z.r0 + (int)rows.k.size() - 1); r++) for (int c = std::max(m.c0, z.c0); c <= std::min(m.c1, z.c0 + (int)w - 1); c++)
            if (auto &line = rows.k[r - z.r0].second.k; (r != m.r0 || c != m.c0) && c - z.c0 < (int)line.size() && line[c - z.c0].second.t != Json::Null && !(line[c - z.c0].second.t == Json::Str && line[c - z.c0].second.s.empty())) shut(m);
        vector<Step> st;
        for (size_t i = 0; i < rows.k.size(); i++) for (size_t j = 0; j < rows.k[i].second.k.size(); j++) {
            const Json &v = rows.k[i].second.k[j].second;
            if (v.t == Json::Null) continue;
            if (v.t > Json::Str) refuse("Cells must be text, numbers or booleans");
            Cell next = typed(v.t == Json::Str ? v.s : v.t == Json::Num ? localize(general(v.n)) : v.n ? "TRUE" : "FALSE");
            next.dress(get(z.sh, z.r0 + i, z.c0 + j));
            put(st, z.sh, z.r0 + i, z.c0 + j, next);
        }
        return finishWrite(std::move(st), {z.sh, z.c0, z.r0, z.c0 + int(w) - 1, z.r0 + int(rows.k.size()) - 1});
    }
    if (name == "fill" || name == "clear") {
        Area z = areaArg(a, "range");
        string s = name == "fill" ? a["value"].text(string(a["value"].raw)) : "";
        if (!s.empty()) whole(z);
        Cell first = typed(s);
        if (first.kind == Form) mapRefs(first.f->src, [&](Span &q) {
            bool row = q.a.r < 0 || (std::min(q.a.r, q.b.r) <= z.r0 && z.r0 <= std::max(q.a.r, q.b.r));
            if (row && std::min(q.a.c, q.b.c) <= z.c0 && z.c0 <= std::max(q.a.c, q.b.c) && (q.sheet.empty() ? z.sh : sheetIndex(q.sheet)) == z.sh) refuse("That formula includes its own cell, " + refStr({z.c0, z.r0}));
            return true;
        });
        vector<Step> st;
        for (int r = z.r0; r <= z.r1; r++) for (int c = z.c0; c <= z.c1; c++) {
            const Cell *q = find(z.sh, r, c);
            if (s.empty() && (!q || !q->len)) continue;
            Cell next = first.kind == Form ? formula(moveRefs(first.f->src, r - z.r0, c - z.c0)) : first;
            if (q) next.dress(*q);
            put(st, z.sh, r, c, next);
        }
        return finishWrite(std::move(st), z);
    }
    if (name == "format") {
        Area z = areaArg(a, "range");
        static const std::pair<const char *, int> bits[] = {{"bold", Bold}, {"italic", Italic}, {"underline", Underline}, {"strike", Strike}};
        static const char *kinds[] = {"general", "number", "money", "percent", "date", "datetime"};
        string align = a["align"].text(), number = a["number"].text();
        u32 fill = a.has("fill") ? colorArg(a["fill"].text()) : 0, ink = a.has("color") ? colorArg(a["color"].text()) : 0;
        std::map<u16, u16> ids;
        vector<Step> st;
        for (int r = z.r0; r <= z.r1; r++) for (int c = z.c0; c <= z.c1; c++) {
            Cell q = get(z.sh, r, c), o = q;
            for (auto [key, bit] : bits) if (a.has(key)) q.style = a[key].n ? q.style | bit : q.style & ~bit;
            if (!align.empty()) q.style = (q.style & ~(Left | Center | Right)) | (align == "left" ? Left : align == "center" ? Center : align == "right" ? Right : 0);
            for (int i = 0; i < 6; i++) if (number == kinds[i]) q.fmt = i;
            if (a.has("decimals")) { if (!q.fmt) q.fmt = Number; q.dec = std::clamp(a["decimals"].integer(2), 0, 10); }
            auto [it, fresh] = ids.insert({q.look, 0});
            if (fresh) { Look l = B.looks[q.look]; if (a.has("fill")) l.fill = fill; if (a.has("color")) l.ink = ink; it->second = lookId(l); }
            q.look = it->second;
            if (memcmp((void *)&q, (void *)&o, sizeof q)) put(st, z.sh, r, c, q);
        }
        if (a.has("border")) {
            string color = a["border_color"].text(), kind = a["border_style"].text("thin");
            u32 id = std::find(std::begin(rims), std::end(rims), kind) - std::begin(rims), tint = color.empty() || color == "none" ? 0x80000000 : colorArg(color) & 0xffffff;
            if (string("|all|outside|top|bottom|left|right|none|").find("|" + a["border"].text() + "|") == string::npos) refuse("Unknown border " + a["border"].text());
            if (!id || id >= std::size(rims)) refuse("Unknown border style " + kind);
            frame(st, z, a["border"].text(), a["border"].text() == "none" ? 0 : id << 24 | tint);
        }
        if (a.has("merge") && (z.r0 != z.r1 || z.c0 != z.c1 || !a["merge"].n)) merge(st, z, a["merge"].n);
        if (!st.empty()) apply(std::move(st));
        if (a.has("width")) {
            auto &w = B.sheets[z.sh].width;
            if ((int)w.size() <= z.c1) w.resize(z.c1 + 1);
            for (int c = z.c0; c <= z.c1; c++) w[c] = std::clamp(a["width"].integer(100), 20, 2000);
            touch();
        }
        return "Formatted " + areaStr(z);
    }
    if (name == "find") {
        string want = upper(a["text"].text()), o;
        if (want.empty()) refuse("Give the text to find");
        int only = a.has("sheet") ? sheetArg(a) : -1, hits = 0;
        bool swap = a.has("replace");
        vector<Step> st;
        for (int sh = 0; sh < (int)B.sheets.size(); sh++) for (int r = 0; (only < 0 || sh == only) && r < (int)B.sheets[sh].rows.size(); r++) for (u32 c = 0; c < B.sheets[sh].rows[r].n; c++) {
            Cell q = get(sh, r, c);
            if (!q.len && q.kind != Form) continue;
            string s = source(q), u = upper(s);
            size_t i = u.find(want);
            if (i == string::npos && (swap || upper(display(sh, r, c)).find(want) == string::npos)) continue;
            if (hits++ < 200) o += "\n" + B.sheets[sh].name + "!" + refStr({int(c), r}) + "\t" + (swap ? s : display(sh, r, c)).substr(0, 200);
            if (!swap) continue;
            string to = a["replace"].text();
            for (; i != string::npos; i = u.find(want, i + to.size())) s.replace(i, want.size(), to), u = upper(s);
            Cell next = typed((q.kind == Text ? "'" : "") + s);
            next.dress(q);
            put(st, sh, r, c, next);
        }
        apply(std::move(st));
        return (swap ? "Replaced in " : "Found in ") + std::to_string(hits) + " cells" + (hits > 200 ? ". First 200:" : hits ? ":" : "") + o;
    }
    if (name == "copy") {
        Area z = areaArg(a, "range"), t = areaArg(a, "to");
        int h = z.r1 - z.r0, w = z.c1 - z.c0;
        bool move = a["move"].n;
        t.r1 = t.r0 + h, t.c1 = t.c0 + w;
        if (t.r1 >= rowLimit(t.sh) || t.c1 >= MaxCols) refuse("That does not fit in the sheet");
        whole(t);
        vector<Cell> cells;
        for (int r = z.r0; r <= z.r1; r++) for (int c = z.c0; c <= z.c1; c++) cells.push_back(get(z.sh, r, c));
        vector<Step> st;
        if (move) for (int r = z.r0; r <= z.r1; r++) for (int c = z.c0; c <= z.c1; c++) if (find(z.sh, r, c)) put(st, z.sh, r, c, {});
        for (int r = 0, i = 0; r <= h; r++) for (int c = 0; c <= w; c++, i++) {
            Cell q = cells[i];
            if (q.kind == Form) {
                q = formula(!move ? moveRefs(q.f->src, t.r0 - z.r0, t.c0 - z.c0) : mapRefs(q.f->src, [&](Span &s) {
                    if (!s.sheet.empty()) return true;
                    if (s.a.r >= z.r0 && s.a.c >= z.c0 && s.b.r <= z.r1 && s.b.c <= z.c1) for (Ref *e : {&s.a, &s.b}) e->r += t.r0 - z.r0, e->c += t.c0 - z.c0;
                    else if (t.sh != z.sh) s.sheet = B.sheets[z.sh].name;
                    return true;
                }));
                q.dress(cells[i]);
            }
            if (q.len || q.kind || q.look || q.style || find(t.sh, t.r0 + r, t.c0 + c)) put(st, t.sh, t.r0 + r, t.c0 + c, q);
        }
        return finishWrite(std::move(st), t);
    }
    if (name == "highlight") {
        Area z = areaArg(a, "range");
        Step k = kit(z.sh);
        auto &rules = k.kit->rules;
        Rule q{{z}, a["test"].text()};
        if (q.test.starts_with("=")) q.test.erase(0, 1);
        if (a.has("low") || a.has("high")) q.test.clear(), q.scale = {{"min", 0, colorArg(a["low"].text("#FFFFFF"))}, {"max", 0, colorArg(a["high"].text("#FFFFFF"))}};
        else if (!q.test.empty()) {
            if (Parser p{q.test.c_str(), {z.sh, z.r0, z.c0}}; p.parse().op == 'e') refuse("That test is not a valid formula");
            if (a.has("fill")) q.look.fill = colorArg(a["fill"].text());
            if (a.has("color")) q.look.ink = colorArg(a["color"].text());
            if (a["bold"].n) q.style = Bold;
            if (!q.look.fill && !q.look.ink && !q.style) refuse("Give fill, color or bold");
        }
        bool add = !q.test.empty() || !q.scale.empty();
        for (auto &old : rules) q.priority = std::max(q.priority, old.priority + 1);
        if (add) rules.push_back(q);
        else std::erase_if(rules, [&](const Rule &old) { for (auto &o : old.on) if (o.r0 <= z.r1 && o.r1 >= z.r0 && o.c0 <= z.c1 && o.c1 >= z.c0) return true; return false; });
        vector<Step> st;
        step(st, std::move(k));
        apply(std::move(st));
        return (add ? "Highlighted " : "Removed the rules of ") + areaStr(z);
    }
    if (name == "chart") {
        string act = a["action"].s, kind = a["kind"].text();
        Area z = a.has("range") ? areaArg(a, "range") : Area{-1};
        int sh = sheetArg(a), type = std::find(std::begin(chartKinds), std::end(chartKinds), kind) - std::begin(chartKinds);
        if (type == 4) { if (!kind.empty()) refuse("Unknown kind " + kind); type = -1; }
        Step k = kit(sh);
        auto &list = k.kit->charts;
        size_t i = a["number"].integer(0) - 1;
        if (act == "add") {
            if (z.sh < 0) refuse("Give the range with the data");
            Chart h = chartOf(z, type);
            h.r = z.sh == sh ? z.r0 : 0, h.c = z.sh == sh ? std::min(z.c1 + 1, MaxCols - 1) : 0, h.dx = z.sh == sh ? 20 : 0;
            i = list.size();
            list.push_back(h);
        } else if (i >= list.size()) refuse("There is no chart with that number in this sheet. Call overview");
        else if (act == "delete") list.erase(list.begin() + i);
        else if (act != "change") refuse("Use the action add, change or delete");
        if (act != "delete") {
            Chart &h = list[i];
            if (act == "change" && z.sh >= 0) h.series = chartOf(z, type).series;
            if (type >= 0) h.kind = type;
            if (a.has("stacked")) h.stacked = a["stacked"].n;
            if (a.has("title")) h.title = a["title"].text();
            if (a.has("at")) { Area p = areaArg(a, "at"); h.r = p.r0, h.c = p.c0, h.dx = h.dy = 0; }
        }
        vector<Step> st;
        step(st, std::move(k));
        apply(std::move(st));
        return act == "delete" ? "Deleted" : "Chart " + std::to_string(i + 1) + " of " + B.sheets[sh].name + " is ready";
    }
    if (name == "import") return import(fullPath(a["path"].text()));
    if (name == "undo") {
        int n = 0;
        while (n < std::clamp(a["count"].integer(1), 1, 100) && travel(true)) n++;
        return "Undid " + std::to_string(n) + " changes";
    }
    if (name == "show") refuse("This workbook is not open in a window");
    if (name == "structure") {
        int sh = sheetArg(a), n = std::clamp(a["count"].integer(1), 1, 100000), at = 0;
        string s = upper(a["at"].text(string(a["at"].raw)));
        bool isRow = !s.empty() && digit(s[0]), del = a["action"].s == "delete";
        if (isRow) at = atoi(s.c_str());
        else for (char c : s) at = c >= 'A' && c <= 'Z' && at < MaxCols ? at * 26 + c - 'A' + 1 : MaxCols + 1;
        if (at < 1 || at > (isRow ? MaxRows : MaxCols) || (!isRow && n > 1000) || (!del && a["action"].s != "insert")) refuse("Give action insert or delete, and a row number or column letter in at");
        if (!del && (isRow ? (int)B.sheets[sh].rows.size() : usedCols(sh)) + n > (isRow ? rowLimit(sh) : MaxCols)) refuse("That does not fit in the sheet");
        shift(sh, isRow, at - 1, del ? -n : n);
        return (del ? "Deleted " : "Inserted ") + std::to_string(n) + (isRow ? " rows" : " columns");
    }
    if (name == "sort") {
        int sh = sheetArg(a), from = std::max<int>(B.sheets[sh].frozen, !a.has("header") || a["header"].n);
        string s = a["column"].text() + "1";
        const char *p = s.c_str();
        Ref q;
        if (!scanRef(p, q) || *p) refuse("Give a column letter");
        if (!sortRows(sh, from, q.c, a["descending"].n)) refuse("Some merged cells span several rows. Split them first with format and merge false");
        return "Sorted";
    }
    if (name == "sheet") {
        string act = a["action"].s, n = a["name"].text(), to = a["new_name"].text();
        if (act == "add") { if (auto *e = badName(n, -1)) refuse(e); addSheet(n); return "Added " + n; }
        int i = sheetIndex(n);
        if (i < 0) refuse("There is no sheet named " + n);
        if (act == "rename") { if (auto *e = badName(to, i)) refuse(e); renameSheet(i, to); return "Renamed to " + to; }
        if (act == "freeze") { B.sheets[i].frozen = std::clamp(a["rows"].integer(1), 0, 20); touch(); return "Done"; }
        if (act != "delete") refuse("Unknown action " + act);
        if (!picked.empty()) refuse("Deleting a sheet can't be undone. Ask the user to right click its tab and delete it");
        if (B.sheets.size() < 2) refuse("A workbook needs at least one sheet");
        dropSheet(i);
        return "Deleted " + n;
    }
    if (name == "save") {
        string path = a.has("path") ? fullPath(a["path"].text()) : fullPath(B.path), u = upper(path);
        if (path.empty()) refuse("This workbook has no file yet. Give a path");
        if (B.sheets.size() > 1 && !u.ends_with(".XLSX") && !a["overwrite"].n) refuse("That format keeps only the active sheet. Save to a new .xlsx file, or set overwrite if the user wants just this sheet");
        bool xl = u.ends_with(".XLSX"), own = path == fullPath(B.path), over = a["overwrite"].n;
        if (!xl && !u.ends_with(".CSV") && !u.ends_with(".TSV")) refuse("Use a path that ends in .xlsx, .csv or .tsv");
        if (!own && !over && !access(path.c_str(), F_OK)) refuse("That file exists. Set overwrite only if the user agrees");
        if (own && xl && B.lossy && !over) refuse("Saving over this file loses fonts, images and other Excel features that Rulo does not keep. Save a copy, or set overwrite if the user agrees");
        if (own && seen && stamp(path) != seen && !over) refuse("Another program changed this file. Set overwrite only if the user agrees");
        if (!save(path)) refuse("Could not save " + path);
        bool all = xl || (B.sheets.size() == 1 && bare());
        if (xl || B.sheets.size() == 1) { B.path = path; B.dirty = false; B.saved = B.undo.size(); seen = stamp(path); }
        if (xl) B.lossy = false;
        return "Saved " + path + (all ? "" : ". This format keeps only values of the active sheet, without colors, charts or merged cells");
    }
    refuse("Unknown tool " + name);
}
inline string tryTool(const string &name, const Json &a, bool &ok) {
    try { ok = true; return useTool(name, a); } catch (const std::exception &e) { ok = false; return e.what(); }
}
