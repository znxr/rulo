#pragma once
#include "functions.hpp"
#include <map>
#if defined __SSE2__
#include <emmintrin.h>
#elif defined __ARM_NEON
#include <arm_neon.h>
#endif

struct Scan {
    const char *buf;
    char delim;
    size_t block = SIZE_MAX;
    u64 bits = 0;
    u64 load(size_t b) const {
        u64 m = 0;
#if defined __SSE2__
        for (int k = 0; k < 4; k++) {
            __m128i v = _mm_loadu_si128((const __m128i *)(buf + b * 64 + k * 16));
            m |= u64(u32(_mm_movemask_epi8(_mm_or_si128(_mm_cmpeq_epi8(v, _mm_set1_epi8(delim)), _mm_cmpeq_epi8(v, _mm_set1_epi8('\n')))))) << k * 16;
        }
#elif defined __ARM_NEON
        auto p = (const u8 *)buf + b * 64;
        const uint8x16_t bit = vreinterpretq_u8_u64(vdupq_n_u64(0x8040201008040201)), d = vdupq_n_u8(delim), n = vdupq_n_u8('\n');
        auto hit = [&](int k) { uint8x16_t v = vld1q_u8(p + k); return vandq_u8(vorrq_u8(vceqq_u8(v, d), vceqq_u8(v, n)), bit); };
        uint8x16_t v = vpaddq_u8(vpaddq_u8(hit(0), hit(16)), vpaddq_u8(hit(32), hit(48)));
        m = vgetq_lane_u64(vreinterpretq_u64_u8(vpaddq_u8(v, v)), 0);
#else
        for (int k = 0; k < 64; k++) m |= u64(buf[b * 64 + k] == delim || buf[b * 64 + k] == '\n') << k;
#endif
        return m;
    }
    size_t next(size_t i, size_t end) {
        while (i < end) {
            if (i >> 6 != block) bits = load(block = i >> 6);
            if (u64 m = bits >> (i & 63)) return std::min(end, i + __builtin_ctzll(m));
            i = (block + 1) << 6;
        }
        return end;
    }
};
struct Csv {
    int fd = -1;
    char *buf = nullptr;
    size_t have = 0, at = 0, cap = 0;
    bool eof = true, regular = false;

    size_t parse(size_t from, size_t end, bool last, vector<Row> &out, char delim) {
        size_t i = from, start = from;
        vector<Cell> row;
        out.reserve((end - from) / 64);
        Scan scan{buf, delim};
        while (i < end) {
            Cell c;
            size_t next;
            if (buf[i] == '"') {
                size_t r = i + 1, w = r;
                bool closed = false;
                while (r < end) {
                    if (buf[r] != '"') { auto q = (char *)memchr(buf + r, '"', end - r); r = q ? q - buf : end; continue; }
                    if (r + 1 >= end && !last) return start;
                    if (r + 1 < end && buf[r + 1] == '"') { r += 2; continue; }
                    closed = true;
                    break;
                }
                if (!closed && !last) return start;
                size_t stop = r;
                if (closed) r++;
                r = scan.next(r, end);
                if (r >= end && !last) return start;
                size_t tail = closed ? stop + 1 : stop, tailEnd = r > tail && buf[r - 1] == '\r' ? r - 1 : r;
                c.s = buf + w;
                c.len = stop - w;
                if (tail < tailEnd || memchr(buf + w, '"', stop - w)) {
                    char *o = arena(tailEnd - w);
                    c.s = o;
                    for (size_t q = w; q < stop; q++) { *o++ = buf[q]; if (buf[q] == '"') q++; }
                    for (size_t q = tail; q < tailEnd; q++) *o++ = buf[q];
                    c.len = o - c.s;
                }
                next = r;
            } else {
                next = scan.next(i, end);
                if (next >= end && !last) return start;
                c.s = buf + i;
                c.len = next - i;
                if (c.len && buf[next - 1] == '\r' && (next >= end || buf[next] == '\n')) c.len--;
            }
            if (c.len > 1 && c.s[0] == '=') c = formula(string(c.s, c.len));
            if (row.size() < (size_t)MaxCols) row.push_back(c);
            bool comma = next < end && buf[next] == delim;
            if (comma && next + 1 >= end && last) { row.push_back({}); comma = false; }
            i = next + 1;
            if (comma) continue;
            if (row.size() == 1 && !row[0].len && row[0].kind == Raw) row.clear();
            Row r;
            r.n = r.cap = row.size();
            if (r.n) { r.c = (Cell *)arena(r.n * sizeof(Cell)); memcpy((void *)r.c, row.data(), r.n * sizeof(Cell)); }
            out.push_back(r);
            row.clear();
            start = i;
        }
        return std::min(i, end);
    }
    bool open(const string &path) {
        fd = path == "-" ? 0 : ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
        struct stat st;
        if (fd < 0 || fstat(fd, &st) || S_ISDIR(st.st_mode)) { if (fd > 0) close(fd); return false; }
        eof = false;
        have = at = 0;
        regular = S_ISREG(st.st_mode) && st.st_size > 0 && !lseek(fd, 0, SEEK_CUR);
        cap = regular ? st.st_size : size_t(1) << (sizeof(size_t) > 4 ? 36 : 20);
        buf = (char *)mmap(nullptr, cap + 64, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        if (buf == MAP_FAILED) { eof = true; return false; }
        if (regular) commit(buf, cap + 64);
        fill(1 << 18);
        string_view head(buf, std::min(have, size_t(1) << 16));
        if (head.starts_with("\xEF\xBB\xBF")) { B.bom = true; at = 3; }
        size_t eol = head.find('\n');
        B.crlf = eol != string_view::npos && eol && head[eol - 1] == '\r';
        int best = 0;
        B.delim = path.ends_with(".tsv") || path.ends_with(".tab") ? '\t' : ',';
        for (char d : {',', ';', '\t', '|'}) {
            int n = 0;
            bool q = false;
            for (char c : head) { if (c == '"') q = !q; else if (!q && c == '\n') break; else n += !q && c == d; }
            if (n > best) { best = n; B.delim = d; }
        }
        int score = 0;
        for (size_t i = 1; i + 1 < head.size(); i++)
            if (digit(head[i - 1]) && digit(head[i + 1])) score += (head[i] == ',') - (head[i] == '.');
        B.comma = B.delim != ',' && score > 0;
        return true;
    }
    void fill(size_t want) {
        if (!regular) commit(buf + have, std::min(want, cap - have) + 64);
        while (want && !eof) {
            ssize_t n = read(fd, buf + have, std::min(want, cap - have));
            if (n > 0 && have + n == cap) { eof = true; have += n; if (fd > 0) close(fd); return; }
            if (n <= 0) { eof = true; if (fd > 0) close(fd); return; }
            have += n;
            want -= n;
        }
    }
    bool more(size_t chunk = 1 << 26) {
        if (!buf) return false;
        auto &rows = B.sheets[0].rows;
        size_t used = at, end = regular ? std::min(cap, std::max(have, at + chunk)) : have;
        int n = end - at < (1 << 20) ? 1 : cores();
        size_t part = (end - at) / n, start[9], stop[9], quotes[9]{};
        vector<Row> out[8];
        std::atomic<bool> cut = false;
        bool more = regular && end > have;
        parallel(n, [&](int i) {
            size_t a = used + i * part, z = i == n - 1 ? end : a + part;
            for (size_t p = std::max(a, have); more && p < z;) { ssize_t k = pread(fd, buf + p, z - p, p); if (k <= 0) { cut = true; break; } p += k; }
            quotes[i] = n > 1 ? std::count(buf + a, buf + z, '"') : 0;
        });
        if (more) { have = end; if (end == cap || cut) { eof = true; if (fd > 0) close(fd); } }
        start[0] = used;
        start[n] = end;
        for (int i = 1, q = 0; i < n; i++) {
            q ^= quotes[i - 1] & 1;
            size_t p = used + i * part;
            for (bool in = q; p < end && (in || buf[p] != '\n'); p++) in ^= buf[p] == '"';
            start[i] = std::max(start[i - 1], std::min(end, p + 1));
        }
        parallel(n, [&](int i) { stop[i] = parse(start[i], start[i + 1], eof && start[i + 1] == end, out[i], B.delim); });
        size_t total = rows.size();
        for (auto &o : out) total += o.size();
        if (total > rows.capacity()) rows.reserve(std::max(total, regular ? size_t(double(total) * cap / std::max<size_t>(end, 1) * 1.02) : total * 2));
        for (int i = 0; i < n; i++) {
            rows.insert(rows.end(), out[i].begin(), out[i].end());
            at = stop[i];
            if (stop[i] != start[i + 1]) break;
        }
        if (eof && at >= have) { buf = nullptr; return false; }
        if (!regular) fill(std::max(chunk, have - at));
        else if (at == used) return this->more(std::max(chunk, end - at) * 2);
        return true;
    }
    void finish() { if (buf) { while (more(size_t(1) << 28)) {} touchAll(); } }
    static void touchAll() { B.base = ++B.clock; }
};
inline Csv csv;

inline string slurp(const string &path) {
    string s;
    int fd = path == "-" ? 0 : ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) return s;
    struct stat st;
    if (!fstat(fd, &st) && S_ISREG(st.st_mode)) s.reserve(st.st_size);
    char b[65536];
    for (ssize_t n; (n = read(fd, b, sizeof b)) > 0;) s.append(b, n);
    if (fd) close(fd);
    return s;
}
inline bool writeAll(int fd, const vector<string> &data) {
    for (auto &d : data) for (size_t i = 0; i < d.size();) { ssize_t n = write(fd, d.data() + i, d.size() - i); if (n <= 0) return false; i += n; }
    return true;
}
inline bool writeParts(int fd, const vector<string> &data) {
    vector<off_t> at{0};
    for (auto &d : data) at.push_back(at.back() + d.size());
    if (at.back() < 1 << 24) return writeAll(fd, data);
    std::atomic<bool> ok = !ftruncate(fd, at.back());
    parallel(data.size(), [&](int i) { for (size_t k = 0; ok && k < data[i].size();) { ssize_t n = pwrite(fd, data[i].data() + k, data[i].size() - k, at[i] + k); if (n <= 0) ok = false; else k += n; } });
    return ok;
}
inline bool writeFile(const string &path, const vector<string> &data) {
    if (path == "-") return writeAll(1, data);
    char real[PATH_MAX];
    string to = realpath(path.c_str(), real) ? real : path, tmp = to + ".XXXXXX";
    struct stat st;
    bool old = !stat(to.c_str(), &st);
    if (old && !S_ISREG(st.st_mode)) return false;
    if (old && access(to.c_str(), W_OK)) return false;
    int fd = mkstemp(tmp.data());
    if (fd < 0) return false;
    mode_t mask = umask(0);
    umask(mask);
    fchmod(fd, old ? st.st_mode & 07777 : 0666 & ~mask);
    bool ok = writeParts(fd, data) && !fsync(fd);
    ok = !close(fd) && ok;
    if (ok && !rename(tmp.c_str(), to.c_str())) return true;
    unlink(tmp.c_str());
    return false;
}
inline void quote(string &o, string_view s, char delim) {
    bool plain = true;
    for (char c : s) plain &= c != delim && c != '"' && c != '\n' && c != '\r';
    if (plain) { o += s; return; }
    o += '"';
    for (char c : s) { o += c; if (c == '"') o += c; }
    o += '"';
}
inline int lastRow(int sh) {
    auto &rows = B.sheets[sh].rows;
    int n = rows.size();
    auto blank = [](const Row &r) { for (u32 i = 0; i < r.n; i++) if (r.c[i].len) return false; return true; };
    while (n && blank(rows[n - 1])) n--;
    return n;
}
inline vector<string> csvText(int sh, char delim, bool values) {
    int total = lastRow(sh), n = values || total < 20000 ? 1 : cores();
    vector<string> out(n);
    parallel(n, [&](int part) {
        string o = !part && B.bom && !values ? "\xEF\xBB\xBF" : "";
        for (int r = i64(total) * part / n, end = i64(total) * (part + 1) / n; r < end; r++) {
            Row row = B.sheets[sh].rows[r];
            while (row.n && !row.c[row.n - 1].len && !row.c[row.n - 1].plain()) row.n--;
            for (u32 c = 0; c < row.n; c++) {
                if (c) o += delim;
                if (values) quote(o, display(sh, r, c), delim);
                else if (row.c[c].kind == Raw && row.c[c].fmt) quote(o, source(row.c[c]), delim);
                else quote(o, row.c[c].text(), delim);
            }
            o += B.crlf && !values ? "\r\n" : "\n";
        }
        out[part] = std::move(o);
    });
    return out;
}

struct Bits {
    const u8 *p, *e;
    u64 b = 0;
    int n = 0;
    bool bad = false;
    void need(int k) { while (n < k) { b |= u64(p < e ? *p : 0) << n; bad |= p++ >= e + 8; n += 8; } }
    void drop(int k) { b >>= k; n -= k; }
    int get(int k) { need(k); int v = b & ((1u << k) - 1); drop(k); return v; }
};
struct Huff {
    u16 count[16]{}, sym[320]{}, fast[1024];
    void build(const u8 *len, int n) {
        u16 at[16]{}, code[16]{};
        memset(count, 0, sizeof count);
        memset(fast, 0, sizeof fast);
        for (int i = 0; i < n; i++) count[len[i]]++;
        count[0] = 0;
        for (int i = 1; i < 16; i++) { at[i] = at[i - 1] + count[i - 1]; code[i] = (code[i - 1] + count[i - 1]) << 1; }
        for (int i = 0; i < n; i++) if (int l = len[i]) {
            sym[at[l]++] = i;
            int c = code[l]++, r = 0;
            for (int k = 0; k < l; k++) r |= (c >> k & 1) << (l - 1 - k);
            if (l <= 10) for (; r < 1024; r += 1 << l) fast[r] = i << 4 | l;
        }
    }
    int read(Bits &b) {
        b.need(15);
        if (b.bad) return -1;
        if (int f = fast[b.b & 1023]) { b.drop(f & 15); return f >> 4; }
        int code = 0, first = 0, index = 0;
        for (int l = 1; l < 16; l++) {
            code |= b.get(1);
            if (code - count[l] < first) return sym[index + code - first];
            index += count[l];
            first = (first + count[l]) << 1;
            code <<= 1;
        }
        return -1;
    }
};
constexpr u16 lenBase[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr u8 lenBits[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr u16 distBase[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
constexpr u8 distBits[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

inline bool inflate(string_view in, string &out, size_t limit) {
    Bits b{(const u8 *)in.data(), (const u8 *)in.data() + in.size()};
    for (bool last = false; !last;) {
        last = b.get(1);
        int type = b.get(2);
        if (b.bad || type == 3) return false;
        if (!type) {
            b.p -= b.n / 8;
            b.b = b.n = 0;
            if (b.p > b.e || b.e - b.p < 4) return false;
            size_t n = b.p[0] | b.p[1] << 8;
            b.p += 4;
            if (size_t(b.e - b.p) < n) return false;
            out.append((const char *)b.p, n);
            b.p += n;
            continue;
        }
        u8 len[320]{};
        Huff l, d;
        int nl = 288, nd = 30;
        if (type == 1) {
            for (int i = 0; i < 288; i++) len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            for (int i = 0; i < 30; i++) len[288 + i] = 5;
        } else {
            nl = b.get(5) + 257;
            nd = b.get(5) + 1;
            int nc = b.get(4) + 4;
            u8 cl[19]{};
            static const u8 order[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            for (int i = 0; i < nc; i++) cl[order[i]] = b.get(3);
            l.build(cl, 19);
            for (int i = 0; i < nl + nd;) {
                int s = l.read(b);
                if (s < 0) return false;
                if (s < 16) { len[i++] = s; continue; }
                if (s == 16 && !i) return false;
                int v = s == 16 ? len[i - 1] : 0, n = s == 16 ? 3 + b.get(2) : s == 17 ? 3 + b.get(3) : 11 + b.get(7);
                if (i + n > nl + nd) return false;
                while (n--) len[i++] = v;
            }
        }
        l.build(len, nl);
        d.build(len + nl, nd);
        while (true) {
            int s = l.read(b);
            if (s < 0 || out.size() > limit) return false;
            if (s < 256) { out += char(s); continue; }
            if (s == 256) break;
            if ((s -= 257) > 28) return false;
            int n = lenBase[s] + b.get(lenBits[s]), k = d.read(b);
            if (k < 0 || k > 29) return false;
            size_t dist = distBase[k] + b.get(distBits[k]);
            if (dist > out.size()) return false;
            for (size_t from = out.size() - dist; n--;) out += out[from++];
        }
    }
    return true;
}
inline string deflate(string_view in, bool last) {
    string out;
    u64 bits = 0;
    int n = 0;
    auto put = [&](u32 v, int k) { bits |= u64(v) << n; n += k; while (n >= 8) { out += char(bits); bits >>= 8; n -= 8; } };
    auto code = [&](u32 v, int k) { u32 r = 0; for (int i = 0; i < k; i++) r |= (v >> i & 1) << (k - 1 - i); put(r, k); };
    auto symbol = [&](int s) { if (s < 144) code(48 + s, 8); else if (s < 256) code(256 + s, 9); else if (s < 280) code(s - 256, 7); else code(s - 88, 8); };
    vector<int> head(1 << 15, -(1 << 20));
    put(2 | last, 3);
    const u8 *p = (const u8 *)in.data();
    for (size_t i = 0; i < in.size();) {
        size_t len = 0, dist = 0;
        if (i + 4 <= in.size()) {
            u32 v;
            memcpy(&v, p + i, 4);
            int &h = head[v * 2654435761u >> 17];
            dist = i - h;
            if (dist <= 32768 && h >= 0) while (len < 258 && i + len < in.size() && p[h + len] == p[i + len]) len++;
            h = i;
        }
        if (len < 4) { symbol(p[i++]); continue; }
        int a = 28, d = 29;
        while (lenBase[a] > len) a--;
        while (distBase[d] > dist) d--;
        symbol(257 + a);
        put(len - lenBase[a], lenBits[a]);
        code(d, 5);
        put(dist - distBase[d], distBits[d]);
        i += len;
    }
    symbol(256);
    if (last) { put(0, 7); return out; }
    put(0, 3);
    put(0, (8 - n) % 8);
    return out + string("\0\0\xff\xff", 4);
}
inline u32 crc(string_view s) {
    static u32 t[8][256];
    if (!t[0][1]) {
        for (u32 i = 0; i < 256; i++) { u32 c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ c >> 1 : c >> 1; t[0][i] = c; }
        for (int k = 1; k < 8; k++) for (int i = 0; i < 256; i++) t[k][i] = t[k - 1][i] >> 8 ^ t[0][t[k - 1][i] & 255];
    }
    u32 c = ~0u;
    size_t i = 0;
    for (; i + 8 <= s.size(); i += 8) {
        u32 a, b;
        memcpy(&a, s.data() + i, 4);
        memcpy(&b, s.data() + i + 4, 4);
        a ^= c;
        c = t[7][a & 255] ^ t[6][a >> 8 & 255] ^ t[5][a >> 16 & 255] ^ t[4][a >> 24] ^ t[3][b & 255] ^ t[2][b >> 8 & 255] ^ t[1][b >> 16 & 255] ^ t[0][b >> 24];
    }
    for (; i < s.size(); i++) c = t[0][(c ^ s[i]) & 255] ^ c >> 8;
    return ~c;
}
template <class T> void le(string &o, std::initializer_list<T> v) { for (T x : v) o.append((char *)&x, sizeof x); }
inline string zip(const vector<std::pair<string, string>> &files) {
    string out, dir;
    for (auto &[name, data] : files) {
        int parts = std::clamp<size_t>(data.size() >> 18, 1, 64);
        vector<string> blocks(parts);
        std::atomic<int> next = -1;
        u32 sum = 0;
        parallel(std::min(cores(), parts + 1), [&](int) {
            for (int i; (i = next++) < parts;) {
                if (i < 0) { sum = crc(data); continue; }
                size_t a = data.size() * i / parts, b = data.size() * (i + 1) / parts;
                blocks[i] = deflate(string_view(data).substr(a, b - a), i == parts - 1);
            }
        });
        string z;
        for (auto &b : blocks) z += b;
        u32 at = out.size();
        string meta;
        le<u16>(meta, {20, 0, 8, 0, 0x21});
        le<u32>(meta, {sum, u32(z.size()), u32(data.size())});
        le<u16>(meta, {u16(name.size()), 0});
        out += "PK\3\4" + meta + name + z;
        dir += "PK\1\2";
        le<u16>(dir, {20});
        dir += meta;
        le<u16>(dir, {0, 0, 0});
        le<u32>(dir, {0, at});
        dir += name;
    }
    u32 at = out.size();
    out += dir + "PK\5\6";
    le<u16>(out, {0, 0, u16(files.size()), u16(files.size())});
    le<u32>(out, {u32(dir.size()), at});
    le<u16>(out, {0});
    return out;
}
struct Zip {
    string data;
    std::map<string, size_t> dir;
    u32 u(size_t i, int n) const { u32 v = 0; for (int k = 0; k < n && i + k < data.size(); k++) v |= u32(u8(data[i + k])) << 8 * k; return v; }
    bool open(const string &path) {
        data = slurp(path);
        size_t e = data.rfind("PK\5\6");
        if (e == string::npos) return false;
        size_t p = u(e + 16, 4);
        for (int n = u(e + 10, 2); n-- && p + 46 <= data.size(); p += 46 + u(p + 28, 2) + u(p + 30, 2) + u(p + 32, 2))
            dir[data.substr(p + 46, u(p + 28, 2))] = p;
        return !dir.empty();
    }
    string read(const string &name) const {
        auto it = dir.find(name);
        string out;
        if (it == dir.end()) return out;
        size_t p = it->second, at = u(p + 42, 4), size = u(p + 20, 4);
        at += 30 + u(at + 26, 2) + u(at + 28, 2);
        if (at > data.size() || size > data.size() - at) return out;
        string_view raw = string_view(data).substr(at, size);
        if (!u(p + 10, 2)) return string(raw);
        out.reserve(std::min<size_t>(u(p + 24, 4), raw.size() * 40));
        if (!inflate(raw, out, u(p + 24, 4) + size_t(1))) out.clear();
        return out;
    }
};

struct Xml {
    string_view s;
    size_t i = 0;
    string_view name, attrs, text;
    bool close = false, self = false;
    bool next() {
        while (true) {
            size_t a = s.find('<', i);
            if (a == string_view::npos) return false;
            text = s.substr(i, a - i);
            if (s.substr(a, 4) == "<!--") { size_t e = s.find("-->", a); if (e == string_view::npos) return false; i = e + 3; continue; }
            size_t e = s.find('>', a);
            if (e == string_view::npos) return false;
            i = e + 1;
            if (s[a + 1] == '?' || s[a + 1] == '!') continue;
            close = s[a + 1] == '/';
            self = s[e - 1] == '/';
            string_view t = s.substr(a + 1 + close, e - a - 1 - close - self);
            size_t sp = t.find_first_of(" \t\r\n");
            name = t.substr(0, sp);
            attrs = sp == string_view::npos ? "" : t.substr(sp);
            if (size_t c = name.find(':'); c != string_view::npos) name.remove_prefix(c + 1);
            return true;
        }
    }
    string_view attr(string_view key) const {
        for (size_t p = 0; (p = attrs.find(key, p)) != string_view::npos; p += key.size()) {
            size_t q = p + key.size();
            if (!p || !strchr(" \t\r\n", attrs[p - 1]) || q + 1 >= attrs.size() || attrs[q] != '=') continue;
            size_t e = attrs.find(attrs[q + 1], q + 2);
            return attrs.substr(q + 2, e - q - 2);
        }
        return {};
    }
    int number(string_view key, int d = 0) const { auto v = attr(key); std::from_chars(v.data(), v.data() + v.size(), d); return d; }
};
inline string unescape(string_view s) {
    string o;
    for (size_t i = 0; i < s.size(); i++) {
        size_t e;
        if (s[i] != '&' || (e = s.find(';', i)) == string_view::npos) { o += s[i]; continue; }
        string_view n = s.substr(i + 1, e - i - 1);
        if (n == "amp") o += '&';
        else if (n == "lt") o += '<';
        else if (n == "gt") o += '>';
        else if (n == "quot") o += '"';
        else if (n == "apos") o += '\'';
        else if (n.starts_with("#")) { bool hex = n.size() > 1 && n[1] == 'x'; o += utf8(strtoul(string(n.substr(1 + hex)).c_str(), nullptr, hex ? 16 : 10)); }
        i = e;
    }
    return o;
}
inline string escape(string_view s) {
    string o;
    for (char c : s) {
        if (c == '&') o += "&amp;";
        else if (c == '<') o += "&lt;";
        else if (c == '>') o += "&gt;";
        else if (c == '"') o += "&quot;";
        else if ((u8)c >= 32 || c == '\n' || c == '\t') o += c;
    }
    return o;
}

inline Cell styleOf(int id, string code) {
    Cell c;
    if (id == 14 || (id >= 15 && id <= 17)) c.fmt = Date;
    else if (id == 22 || (id >= 18 && id <= 21) || (id >= 45 && id <= 47)) c.fmt = DateTime;
    else if (id == 9 || id == 10) { c.fmt = Percent; c.dec = id == 9 ? 0 : 2; }
    else if (id >= 1 && id <= 4) { c.fmt = Number; c.dec = id % 2 ? 0 : 2; }
    if (code.empty()) return c;
    string t;
    bool dollar = code.find("$") != string::npos && code.find("[$") == string::npos;
    dollar |= code.find("[$$") != string::npos;
    for (size_t i = 0; i < code.size() && code[i] != ';'; i++) {
        if (code[i] == '"') { while (++i < code.size() && code[i] != '"') {} }
        else if (code[i] == '[') { while (++i < code.size() && code[i] != ']') {} }
        else if (code[i] == '\\') i++;
        else t += up(code[i]);
    }
    if (t == "GENERAL" || t == "@") return c;
    size_t dot = t.find('.');
    int dec = 0;
    if (dot != string::npos) while (dec < 10 && dot + 1 + dec < t.size() && strchr("0#", t[dot + 1 + dec])) dec++;
    c.dec = dec;
    if (t.find('%') != string::npos) c.fmt = Percent;
    else if (t.find('H') != string::npos || t.find('S') != string::npos) c.fmt = DateTime;
    else if (t.find('Y') != string::npos || t.find('D') != string::npos) c.fmt = Date;
    else if (dollar) c.fmt = Money;
    else if (t.find('0') != string::npos) c.fmt = Number;
    return c;
}
inline u32 xmlColor(const Xml &x, const vector<u32> &theme) {
    static const u32 indexed[] = {
        0x000000, 0xFFFFFF, 0xFF0000, 0x00FF00, 0x0000FF, 0xFFFF00, 0xFF00FF, 0x00FFFF, 0x800000, 0x008000, 0x000080, 0x808000, 0x800080, 0x008080, 0xC0C0C0, 0x808080,
        0x9999FF, 0x993366, 0xFFFFCC, 0xCCFFFF, 0x660066, 0xFF8080, 0x0066CC, 0xCCCCFF, 0x000080, 0xFF00FF, 0xFFFF00, 0x00FFFF, 0x800080, 0x800000, 0x008080, 0x0000FF,
        0x00CCFF, 0xCCFFFF, 0xCCFFCC, 0xFFFF99, 0x99CCFF, 0xFF99CC, 0xCC99FF, 0xFFCC99, 0x3366FF, 0x33CCCC, 0x99CC00, 0xFFCC00, 0xFF9900, 0xFF6600, 0x666699, 0x969696,
        0x003366, 0x339966, 0x003300, 0x333300, 0x993300, 0x993366, 0x333399, 0x333333};
    auto rgb = x.attr("rgb");
    u32 v;
    if (rgb.size() >= 6) v = strtoul(string(rgb.substr(rgb.size() - 6)).c_str(), nullptr, 16);
    else if (!x.attr("theme").empty()) { size_t i = x.number("theme"); if (i < 4) i ^= 1; if (i >= theme.size()) return 0; v = theme[i]; }
    else if (!x.attr("indexed").empty()) { size_t i = x.number("indexed"); if (i >= 8) i -= 8; if (i >= std::size(indexed)) return 0; v = indexed[i]; }
    else return 0;
    float tint = strtof(string(x.attr("tint")).c_str(), nullptr);
    if (tint) v = mix(v, tint < 0 ? 0 : 0xffffff, std::min(1.f, fabsf(tint)));
    return v | 0xff000000;
}
inline const char *const rims[] = {"", "thin", "medium", "dashed", "dotted", "thick", "double", "hair", "mediumDashed", "dashDot", "mediumDashDot", "dashDotDot", "mediumDashDotDot", "slantDashDot"};
inline std::map<string, string, std::less<>> links(const Zip &z, const string &part) {
    std::map<string, string, std::less<>> m;
    size_t i = part.rfind('/') + 1;
    string data = z.read(part.substr(0, i) + "_rels/" + part.substr(i) + ".rels");
    for (Xml x{data}; x.next();) if (x.name == "Relationship") { auto t = x.attr("Target"); m[string(x.attr("Id"))] = t.substr(t.rfind('/') + 1); }
    return m;
}
inline Area areaOf(const string &s) {
    const char *p = s.c_str();
    Span q;
    if (!scanSpan(p, q) || *p) return {-1};
    return {sheetIndex(q.sheet), std::min(q.a.c, q.b.c), std::max(0, std::min(q.a.r, q.b.r)), std::max(q.a.c, q.b.c), q.a.r < 0 ? MaxRows : std::max(q.a.r, q.b.r)};
}
inline int colPx(int sh, int c) { auto &w = B.sheets[sh].width; return c < (int)w.size() && w[c] ? abs(w[c]) : 100; }
inline bool loadChart(const string &data, Chart &h, const vector<u32> &theme) {
    bool exact = true, plot = false, title = false, point = false;
    int kind = -1;
    string in, first;
    for (Xml x{data}; x.next();) {
        auto n = x.name;
        if (n == "plotArea") plot = !x.close;
        else if (n == "title" && !plot) title = !x.close;
        else if (n == "t" && x.close && title) h.title += unescape(x.text);
        else if (n == "dPt" || n == "dLbls" || n == "trendline" || n == "errBars") { point = !x.close && !x.self; if (n != "dLbls") exact = false; }
        else if (plot && !x.close && n.ends_with("Chart")) {
            int k = n.starts_with("bar") ? Chart::Column : n.starts_with("line") || n.starts_with("area") ? Chart::Line : n.starts_with("pie") || n.starts_with("doughnut") ? Chart::Pie : -1;
            exact &= kind < 0 && (n == "barChart" || n == "lineChart" || n == "pieChart");
            if (kind < 0) h.kind = kind = k;
            if (k < 0) return false;
        } else if (x.close) {
            if (n == in) in = "";
            if (n == "f" && !h.series.empty()) {
                Series &s = h.series.back();
                Area a = areaOf(unescape(x.text));
                exact &= a.sh >= 0;
                if (in == "tx") s.title = a;
                if (in == "cat") s.cat = a;
                if (in == "val") s.val = a;
            } else if (n == "v" && in == "tx" && !h.series.empty() && h.series.back().title.sh < 0) h.series.back().name = unescape(x.text);
        } else if (n == "barDir" && x.attr("val") == "bar") h.kind = Chart::Bar;
        else if (n == "grouping") { h.stacked = x.attr("val").ends_with("tacked"); exact &= x.attr("val") != "percentStacked" && (h.kind != Chart::Line || !h.stacked); }
        else if (n == "ser" && plot) h.series.push_back({});
        else if ((n == "tx" || n == "cat" || n == "val") && plot && !point) in = n;
        else if (n == "srgbClr" && plot && !point && in.empty() && !h.series.empty() && !h.series.back().color) h.series.back().color = 0xff000000 | strtoul(string(x.attr("val")).c_str(), nullptr, 16);
    }
    std::erase_if(h.series, [](Series &s) { return s.val.sh < 0; });
    if (h.kind == Chart::Pie || h.kind == Chart::Line) h.stacked = false;
    return exact && !h.series.empty();
}
inline bool loadXlsx(const string &path) {
    Zip z;
    if (!z.open(path)) return false;
    vector<string> shared;
    string data = z.read("xl/sharedStrings.xml");
    string cur;
    bool phonetic = false;
    for (Xml x{data}; x.next();) {
        if (x.name == "si") { if (x.close || x.self) shared.push_back(std::move(cur)); cur.clear(); }
        else if (x.name == "rPh") phonetic = !x.close;
        else if (x.name == "t" && x.close && !phonetic) cur += unescape(x.text);
    }
    std::map<int, string> codes;
    struct Face { u8 style = 0; u32 ink = 0; };
    vector<Face> faces;
    vector<u32> fills, theme;
    vector<std::array<u32, 4>> frames;
    std::set<string> known;
    int side = -1;
    vector<Dress> dxfs;
    vector<Cell> styles;
    data = z.read("xl/theme/theme1.xml");
    for (Xml x{data}; x.next() && theme.size() < 12;)
        if (!x.close && (x.name == "srgbClr" || x.name == "sysClr")) theme.push_back(strtoul(string(x.attr(x.name == "sysClr" ? "lastClr" : "val")).c_str(), nullptr, 16));
    string_view in;
    data = z.read("xl/styles.xml");
    for (Xml x{data}; x.next();) {
        if (x.name == "numFmt") codes[x.number("numFmtId")] = unescape(x.attr("formatCode"));
        else if (x.name == "fonts" || x.name == "fills" || x.name == "borders" || x.name == "cellXfs" || x.name == "dxfs") in = x.close ? string_view() : x.name;
        else if (x.close) continue;
        else if (in == "dxfs") {
            if (x.name == "dxf") dxfs.push_back({});
            if (x.name == "border") side = 0;
            if (x.name == "dxf" || x.name == "font" || x.name == "fill") side = -1;
            if (side == 0 && !x.attr("style").empty()) B.lossy = true;
            if (dxfs.empty() || side == 0) continue;
            Dress &d = dxfs.back();
            auto val = x.attr("val");
            u8 bit = x.name == "b" ? Bold : x.name == "i" ? Italic : x.name == "u" ? Underline : x.name == "strike" ? Strike : 0;
            if (val != "0" && val != "none" && val != "false") d.style |= bit;
            if (x.name == "color" && !d.look.ink) d.look.ink = xmlColor(x, theme);
            if (x.name == "bgColor" || (x.name == "fgColor" && !d.look.fill)) if (u32 v = xmlColor(x, theme)) d.look.fill = v;
        } else if (in == "fonts") {
            if (x.name == "font") faces.push_back({});
            if (faces.empty()) continue;
            Face &f = faces.back();
            auto val = x.attr("val");
            u8 bit = x.name == "b" ? Bold : x.name == "i" ? Italic : x.name == "u" ? Underline : x.name == "strike" ? Strike : 0;
            if (val != "0" && val != "none" && val != "false") f.style |= bit;
            if (x.name == "color") { f.ink = xmlColor(x, theme); if (f.ink == 0xff000000) f.ink = 0; }
        } else if (in == "fills") {
            if (x.name == "fill") fills.push_back(0);
            if (fills.empty()) continue;
            if (x.name == "patternFill" && x.attr("patternType") != "none" && !x.self) fills.back() = 1;
            if ((x.name == "fgColor" && fills.back() == 1) || (x.name == "color" && !fills.back())) fills.back() = xmlColor(x, theme);
        } else if (in == "borders") {
            if (x.name == "border") frames.push_back({}), side = -1;
            else if (x.name != "color") {
                side = x.name == "top" ? 0 : x.name == "bottom" ? 1 : x.name == "left" || x.name == "start" ? 2 : x.name == "right" || x.name == "end" ? 3 : -1;
                u32 kind = std::find(std::begin(rims), std::end(rims), x.attr("style")) - std::begin(rims);
                if (side >= 0 && !frames.empty()) frames.back()[side] = kind && kind < std::size(rims) ? kind << 24 | 0x80000000 : 0;
                else if (kind && kind < std::size(rims)) B.lossy = true;
            } else if (side >= 0 && !frames.empty() && frames.back()[side]) if (u32 v = xmlColor(x, theme) & 0xffffff) frames.back()[side] = (frames.back()[side] & 0x7f000000) | v;
        } else if (in == "cellXfs" && x.name == "xf") {
            int id = x.number("numFmtId");
            Cell c = styleOf(id, codes.count(id) ? codes[id] : "");
            size_t f = x.number("fontId"), g = x.number("fillId");
            Face face = f < faces.size() ? faces[f] : Face{};
            u32 fill = g < fills.size() && fills[g] > 1 ? fills[g] : 0;
            c.style = face.style;
            size_t b = x.number("borderId");
            c.look = lookId({face.ink, fill, b < frames.size() ? frames[b] : std::array<u32, 4>{}});
            styles.push_back(c);
        } else if (x.name == "alignment" && in == "cellXfs" && !styles.empty()) {
            auto h = x.attr("horizontal");
            styles.back().style |= h == "left" ? Left : h == "center" ? Center : h == "right" ? Right : 0;
        }
    }
    std::map<string, string, std::less<>> rels;
    data = z.read("xl/_rels/workbook.xml.rels");
    for (Xml x{data}; x.next();) if (x.name == "Relationship") {
        string t(x.attr("Target"));
        rels[string(x.attr("Id"))] = t.starts_with("/") ? t.substr(1) : "xl/" + t;
    }
    vector<string> files;
    bool old = false;
    B.sheets.clear();
    data = z.read("xl/workbook.xml");
    for (Xml x{data}; x.next();) {
        if (x.name == "workbookPr") old = x.attr("date1904") == "1" || x.attr("date1904") == "true";
        if (x.name == "sheet" && !x.close) {
            auto r = rels.find(x.attr("r:id"));
            if (r == rels.end() || r->second.find("worksheets/") == string::npos) continue;
            B.sheets.push_back({unescape(x.attr("name")), {}, {}, {}});
            files.push_back(r->second);
        }
    }
    if (B.sheets.empty()) return false;
    for (size_t k = 0; k < files.size(); k++) {
        Sheet &sh = B.sheets[k];
        std::map<int, std::pair<string, std::pair<int, int>>> master;
        data = z.read(files[k]);
        int r = -1, c = -1;
        string type, value, form, si;
        Cell st;
        bool hasForm = false;
        vector<Area> on;
        Rule rule;
        string kind, compare, args[2];
        int arg = 0;
        for (Xml x{data}; x.next();) {
            if (x.name.size() > 3) {
            if (x.name == "mergeCell" && !x.close) {
                if (Area a = areaOf(string(x.attr("ref"))); a.r1 < MaxRows && (a.r0 != a.r1 || a.c0 != a.c1)) a.sh = k, sh.merged.push_back(a);
            } else if (x.name == "drawing" && !x.close) {
                auto rel = links(z, files[k]);
                string part = "xl/drawings/" + rel[string(x.attr("r:id"))], shapes = z.read(part);
                auto parts = links(z, part);
                size_t dir = files[k].rfind('/') + 1;
                if (rel.size() == 1) known.insert(files[k].substr(0, dir) + "_rels/" + files[k].substr(dir) + ".rels");
                known.insert({part, "xl/drawings/_rels/" + part.substr(12) + ".rels"});
                int at[2][4]{}, end = 0;
                i64 ext[2]{};
                for (Xml d{shapes}; d.next();) {
                    if (d.name == "from" || d.name == "to") end = d.name == "to";
                    else if (d.name.ends_with("Anchor") && !d.close) memset(at, 0, sizeof at), ext[0] = ext[1] = 0;
                    else if (d.name == "ext" && !d.close && !ext[0] && !at[1][0] && !at[1][2]) ext[0] = strtol(string(d.attr("cx")).c_str(), nullptr, 10) / 9525, ext[1] = strtol(string(d.attr("cy")).c_str(), nullptr, 10) / 9525;
                    else if (d.name == "sp" || d.name == "pic" || d.name == "cxnSp") B.lossy = true;
                    else if (d.close && (d.name == "col" || d.name == "colOff" || d.name == "row" || d.name == "rowOff")) at[end][(d.name[0] == 'r') * 2 + d.name.ends_with("Off")] = lround(strtod(string(d.text).c_str(), nullptr) / (d.name == "colOff" ? 9525 : d.name == "rowOff" ? 9525 * 20 / 27. : 1));
                    else if (d.name == "chart" && !d.close) {
                        Chart h;
                        string own = "xl/charts/" + parts[string(d.attr("r:id"))];
                        if (loadChart(z.read(own), h, theme)) known.insert(own);
                        else B.lossy = true;
                        if (h.series.empty()) continue;
                        h.c = std::clamp(at[0][0], 0, MaxCols - 1), h.dx = at[0][1], h.r = std::clamp(at[0][2], 0, MaxRows - 1), h.dy = at[0][3];
                        i64 w = ext[0], t = ext[1];
                        if (at[1][0] || at[1][2]) {
                            w = at[1][1] - h.dx, t = i64(at[1][2] - h.r) * 27 + at[1][3] - h.dy;
                            for (int c = h.c; c < std::min(at[1][0], MaxCols); c++) w += colPx(k, c);
                        }
                        h.w = std::clamp(w, i64(160), i64(4000)), h.h = std::clamp(t, i64(120), i64(4000));
                        sh.charts.push_back(h);
                    }
                }
            }
            if (x.name == "pane" && x.attr("state") == "frozen") sh.frozen = std::clamp(x.number("ySplit"), 0, 20);
            if (x.name == "conditionalFormatting" && !x.close) {
                on.clear();
                string list = string(x.attr("sqref")) + " ";
                for (size_t i = 0, e; (e = list.find(' ', i)) != string::npos; i = e + 1) {
                    string one = list.substr(i, e - i);
                    const char *p = one.c_str();
                    Span q;
                    if (scanSpan(p, q)) on.push_back({(int)k, q.a.c, std::max(0, q.a.r), q.b.c, q.a.r < 0 ? MaxRows : q.b.r});
                }
            } else if (x.name == "cfRule" && !x.close) {
                rule = {};
                kind = x.attr("type"), compare = x.attr("operator");
                rule.on = on;
                rule.priority = x.number("priority");
                rule.stop = x.attr("stopIfTrue") == "1" || x.attr("stopIfTrue") == "true";
                if (size_t i = x.number("dxfId", -1); i < dxfs.size()) rule.look = dxfs[i].look, rule.style = dxfs[i].style;
                arg = 0;
                args[0].clear(), args[1].clear();
            } else if (x.name == "formula" && x.close && arg < 2) args[arg++] = unescape(x.text);
            else if (x.name == "cfvo" && !x.close) rule.scale.push_back({string(x.attr("type")), strtod(string(x.attr("val")).c_str(), nullptr), 0});
            else if (x.name == "color" && !x.close) { for (auto &q : rule.scale) if (!q.color) { q.color = xmlColor(x, theme) | 0xff000000; break; } }
            if (x.name == "cfRule" && (x.close || x.self) && !on.empty()) {
                string at = refStr({on[0].c0, on[0].r0});
                if (kind != "colorScale") rule.scale.clear();
                if (kind == "cellIs") {
                    static const std::pair<const char *, const char *> ops[] = {{"equal", "="}, {"notEqual", "<>"}, {"lessThan", "<"}, {"lessThanOrEqual", "<="}, {"greaterThan", ">"}, {"greaterThanOrEqual", ">="}};
                    for (auto [name, op] : ops) if (compare == name) rule.test = at + op + "(" + args[0] + ")";
                    string both = "AND(" + at + ">=(" + args[0] + ")," + at + "<=(" + args[1] + "))";
                    if (compare == "between") rule.test = both;
                    if (compare == "notBetween") rule.test = "NOT(" + both + ")";
                } else if (kind == "duplicateValues" || kind == "uniqueValues") {
                    string all = refStr({on[0].c0, on[0].r0, true, true}) + ":" + refStr({on[0].c1, on[0].r1, true, true});
                    rule.test = "AND(" + at + "<>\"\",COUNTIF(" + all + "," + at + ")" + (kind[0] == 'd' ? ">1)" : "=1)");
                } else rule.test = args[0];
                if (rule.scale.size() > 1 || (rule.scale.empty() && !rule.test.empty())) sh.rules.push_back(rule);
            }
            }
            if (x.name == "col" && !x.close) {
                int a = x.number("min") - 1, b = std::min(x.number("max") - 1, 1023), w = x.number("width") * 7 + 5;
                if (a < 0) continue;
                if (b >= (int)sh.width.size()) sh.width.resize(b + 1);
                for (; a <= b; a++) sh.width[a] = std::clamp(w, 20, 900);
            } else if (x.name == "row" && !x.close) { r = x.number("r", r + 2) - 1; c = -1; }
            else if (x.name == "c" && !x.close) {
                string at(x.attr("r"));
                const char *p = at.c_str();
                Ref ref;
                if (scanRef(p, ref) && ref.r >= 0) { r = ref.r; c = ref.c; } else c++;
                type = x.attr("t");
                size_t s = x.number("s");
                st = s < styles.size() ? styles[s] : Cell{};
                value.clear();
                form.clear();
                hasForm = false;
            } else if (x.name == "f") {
                if (!x.close) { hasForm = true; si = x.attr("t") == "shared" ? x.attr("si") : string_view(); }
                if (x.close) form = unescape(x.text);
            } else if (x.name == "v" && x.close) value = unescape(x.text);
            else if (x.name == "t" && x.close && type == "inlineStr") value += unescape(x.text);
            if (x.name != "c" || !(x.close || x.self) || r < 0 || r >= MaxRows || c < 0 || c >= MaxCols) continue;
            if (type == "s") { size_t i = strtoul(value.c_str(), nullptr, 10); value = i < shared.size() ? shared[i] : ""; }
            if (type == "b") value = value == "1" ? "TRUE" : "FALSE";
            Cell o;
            if (hasForm) {
                if (!si.empty()) {
                    int id = atoi(si.c_str());
                    if (!form.empty()) master[id] = {form, {r, c}};
                    else if (auto m = master.find(id); m != master.end()) form = moveRefs(m->second.first, r - m->second.second.first, c - m->second.second.second);
                }
                string src;
                for (size_t i = 0; i < form.size(); i++) if (form.compare(i, 6, "_xlfn.") == 0) i += 5; else src += form[i];
                o = formula("=" + src);
                Value &v = o.f->cached;
                if (type == "str") v = str(value);
                else if (type == "b") v = boolean(value == "TRUE");
                else if (type == "e") v = {Err, 0, 0, value};
                else if (!value.empty()) v = num(strtod(value.c_str(), nullptr));
            } else {
                if (value.empty() && st.plain()) continue;
                bool number = !value.empty() && (type.empty() || type == "n") && (old || value.size() > 15 || value.find_first_not_of("0123456789.") != string::npos || !digit(value[0]) || (value[0] == '0' && digit(value[1])) || (value.find('.') != string::npos && (value.back() == '0' || value.back() == '.')));
                if (number && !value.empty()) value = general(strtod(value.c_str(), nullptr) + (old && st.fmt >= Date ? 1462 : 0), 17);
                if (number && !value.empty()) { double d = strtod(value.c_str(), nullptr); string s = general(d); if (strtod(s.c_str(), nullptr) == d || s.size() < 18) value = s; }
                double d;
                u8 f;
                o = literal(value, (type == "s" || type == "inlineStr") && toNum(value, d, f) ? Text : Raw);
            }
            o.dress(st);
            if (r >= (int)sh.rows.size()) sh.rows.resize(r + 1);
            sh.rows[r].at(c) = o;
        }
    }
    for (auto &h : B.sheets) std::stable_sort(h.rules.begin(), h.rules.end(), [](const Rule &a, const Rule &b) { return a.priority < b.priority; });
    for (auto &[name, at] : z.dir)
        if (!known.count(name) && !name.starts_with("xl/worksheets/sheet") && name != "xl/sharedStrings.xml" && name != "xl/workbook.xml" && name != "xl/styles.xml" && name != "xl/_rels/workbook.xml.rels" && name != "_rels/.rels" && name != "[Content_Types].xml") B.lossy = true;
    return true;
}
inline string chartXml(const Chart &h) {
    static const string ns = "http://schemas.openxmlformats.org/";
    auto val = [](const char *tag, const string &v) { return "<c:" + string(tag) + " val=\"" + v + "\"/>"; };
    auto where = [](const Area &a) {
        string s = quoteSheet(B.sheets[a.sh].name) + "!" + refStr({a.c0, a.r0, true, true});
        if (a.c0 != a.c1 || a.r0 != a.r1) s += ":" + refStr({a.c1, std::min(a.r1, 1048575), true, true});
        return "Ref><c:f>" + escape(s) + "</c:f></c:";
    };
    string o, tag = h.kind == Chart::Line ? "line" : h.kind == Chart::Pie ? "pie" : "bar", id;
    for (auto &s : h.series) {
        if (s.val.sh < 0) continue;
        id = std::to_string(std::count(o.begin(), o.end(), '\n'));
        char color[8];
        snprintf(color, sizeof color, "%06X", s.color & 0xffffff);
        string paint = string("<a:solidFill><a:srgbClr val=\"") + color + "\"/></a:solidFill>";
        o += "\n<c:ser>" + val("idx", id) + val("order", id);
        if (s.title.sh >= 0) o += "<c:tx><c:str" + where(s.title) + "strRef></c:tx>";
        else if (!s.name.empty()) o += "<c:tx><c:v>" + escape(s.name) + "</c:v></c:tx>";
        if (s.color) o += "<c:spPr>" + (tag == "line" ? "<a:ln w=\"28575\">" + paint + "</a:ln>" : paint) + "</c:spPr>";
        if (tag == "bar") o += val("invertIfNegative", "0");
        if (tag == "line") o += "<c:marker><c:symbol val=\"none\"/></c:marker>";
        if (s.cat.sh >= 0) o += "<c:cat><c:str" + where(s.cat) + "strRef></c:cat>";
        o += "<c:val><c:num" + where(s.val) + "numRef></c:val>" + (tag == "line" ? val("smooth", "0") : "") + "</c:ser>";
    }
    string axes = val("axId", "1") + val("axId", "2"), plot = "<c:" + tag + "Chart>";
    if (tag == "bar") plot += val("barDir", h.kind == Chart::Bar ? "bar" : "col");
    if (tag != "pie") plot += val("grouping", tag == "line" ? "standard" : h.stacked ? "stacked" : "clustered");
    plot += val("varyColors", tag == "pie" ? "1" : "0") + o;
    if (tag == "bar") plot += val("gapWidth", "60") + (h.stacked ? val("overlap", "100") : "");
    plot += (tag == "pie" ? "" : axes) + "</c:" + tag + "Chart>";
    auto axis = [&](const char *kind, const char *own, const char *other, bool side, const string &rest) {
        return string("<c:") + kind + ">" + val("axId", own) + "<c:scaling>" + val("orientation", h.kind == Chart::Bar && *own == '1' ? "maxMin" : "minMax") + "</c:scaling>" + val("delete", "0") + val("axPos", side ? "l" : "b") + rest + val("crossAx", other) + "</c:" + kind + ">";
    };
    if (tag != "pie") plot += axis("catAx", "1", "2", h.kind == Chart::Bar, "") + axis("valAx", "2", "1", h.kind != Chart::Bar, "<c:majorGridlines/>");
    string title = h.title.empty() ? "" : "<c:title><c:tx><c:rich><a:bodyPr/><a:p><a:r><a:rPr lang=\"en-US\"/><a:t>" + escape(h.title) + "</a:t></a:r></a:p></c:rich></c:tx>" + val("overlay", "0") + "</c:title>";
    return "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<c:chartSpace xmlns:c=\"" + ns + "drawingml/2006/chart\" xmlns:a=\"" + ns + "drawingml/2006/main\">" + val("roundedCorners", "0") + "<c:chart>" + title + val("autoTitleDeleted", title.empty() && h.series.size() > 1 ? "1" : "0") + "<c:plotArea><c:layout/>" + plot + "</c:plotArea>" + (h.series.size() > 1 || tag == "pie" ? "<c:legend>" + val("legendPos", tag == "pie" ? "r" : "t") + val("overlay", "0") + "</c:legend>" : "") + val("plotVisOnly", "1") + "</c:chart></c:chartSpace>";
}
inline bool saveXlsx(const string &path) {
    static const char *head = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";
    const string ns = "http://schemas.openxmlformats.org/", main = ns + "spreadsheetml/2006/main", rel = ns + "officeDocument/2006/relationships", ct = "application/vnd.openxmlformats-officedocument.spreadsheetml.";
    std::map<u64, int> ids{{2 << 8, 0}};
    vector<u64> styles{2 << 8};
    vector<std::pair<string, string>> files;
    string types, list, rels, dxfs;
    int dxf = 0, charts = 0;
    auto color = [](const char *tag, u32 v) { char b[64]; snprintf(b, sizeof b, "<%s rgb=\"%08X\"/>", tag, v); return string(b); };
    for (int s = 0; s < (int)B.sheets.size(); s++) {
        string o = head + ("<worksheet xmlns=\"" + main + "\" xmlns:r=\"" + rel + "\">"), cols;
        for (size_t c = 0; c < B.sheets[s].width.size(); c++) if (int w = B.sheets[s].width[c]) {
            string i = std::to_string(c + 1);
            cols += "<col min=\"" + i + "\" max=\"" + i + "\" width=\"" + general((w - 5) / 7.0, 6) + "\" customWidth=\"1\"/>";
        }
        if (string f = std::to_string(B.sheets[s].frozen); f != "0") o += "<sheetViews><sheetView workbookViewId=\"0\"><pane ySplit=\"" + f + "\" topLeftCell=\"A" + std::to_string(B.sheets[s].frozen + 1) + "\" activePane=\"bottomLeft\" state=\"frozen\"/></sheetView></sheetViews>";
        if (!cols.empty()) o += "<cols>" + cols + "</cols>";
        o += "<sheetData>";
        int rows = B.sheets[s].rows.size();
        if (rows > 1048576) return false;
        for (int r = 0; r < rows; r++) {
            string n = std::to_string(r + 1);
            Row row = B.sheets[s].rows[r];
            if (!row.n) continue;
            o += "<row r=\"" + n + "\">";
            for (u32 c = 0; c < row.n; c++) {
                Cell p = row.c[c];
                if (!p.len && p.plain()) continue;
                Value v = cellValue(s, r, c);
                u8 fmt = p.fmt ? p.fmt : v.t == Num ? v.fmt : 0;
                u64 key = u64(p.look) << 32 | fmt << 16 | (fmt >= Number && fmt <= Percent ? p.dec : 2) << 8 | p.style;
                auto [it, fresh] = ids.insert({key, (int)styles.size()});
                if (fresh) styles.push_back(key);
                o += "<c r=\"" + colName(c) + n + "\"";
                if (it->second) o += " s=\"" + std::to_string(it->second) + "\"";
                string f, text = escape(show(v));
                if (p.kind == Form) {
                    string src;
                    const string &q = p.f->src;
                    for (size_t i = 1, e; i < q.size(); i = e) {
                        e = i + 1;
                        if (q[i] == '"') { while (e < q.size() && q[e] != '"') e++; if (e < q.size()) e++; }
                        else if (word(q[i])) while (e < q.size() && word(q[e])) e++;
                        string w = q.substr(i, e - i), u = upper(w);
                        for (const char *k : {"XLOOKUP", "IFS", "SWITCH", "MAXIFS", "MINIFS", "CONCAT", "TEXTJOIN", "XOR", "IFNA", "DAYS"}) if (u == k && e < q.size() && q[e] == '(') src += "_xlfn.";
                        src += w == ";" ? "," : w;
                    }
                    f = "<f>" + escape(src) + "</f>";
                }
                if (v.t == Num) o += ">" + f + "<v>" + general(v.n, 17) + "</v></c>";
                else if (v.t == Bool) o += " t=\"b\">" + f + "<v>" + (v.n ? "1" : "0") + "</v></c>";
                else if (v.t == Err) o += " t=\"e\">" + f + "<v>" + text + "</v></c>";
                else if (v.t == Nil) o += "/>";
                else if (!f.empty()) o += " t=\"str\">" + f + "<v>" + text + "</v></c>";
                else o += " t=\"inlineStr\"><is><t xml:space=\"preserve\">" + text + "</t></is></c>";
            }
            o += "</row>";
        }
        string rules, tail;
        int order = 0;
        if (auto &m = B.sheets[s].merged; !m.empty()) {
            rules = "<mergeCells count=\"" + std::to_string(m.size()) + "\">";
            for (auto &a : m) rules += "<mergeCell ref=\"" + refStr({a.c0, a.r0}) + ":" + refStr({a.c1, a.r1}) + "\"/>";
            rules += "</mergeCells>";
        }
        for (auto &q : B.sheets[s].rules) {
            string on;
            for (auto &a : q.on) on += (on.empty() ? "" : " ") + refStr({a.c0, a.r0}) + ":" + refStr({a.c1, std::min(a.r1, 1048575)});
            rules += "<conditionalFormatting sqref=\"" + on + "\"><cfRule priority=\"" + std::to_string(++order) + "\"";
            if (!q.scale.empty()) {
                rules += " type=\"colorScale\"><colorScale>";
                for (auto &p : q.scale) rules += "<cfvo type=\"" + p.type + "\"" + (p.type == "min" || p.type == "max" ? "" : " val=\"" + general(p.value, 17) + "\"") + "/>";
                for (auto &p : q.scale) rules += color("color", p.color);
                rules += "</colorScale>";
            } else {
                rules += " type=\"expression\" dxfId=\"" + std::to_string(dxf++) + "\"" + (q.stop ? " stopIfTrue=\"1\"" : "") + "><formula>" + escape(q.test) + "</formula>";
                dxfs += string("<dxf><font>") + (q.style & Bold ? "<b/>" : "") + (q.style & Italic ? "<i/>" : "") + (q.style & Strike ? "<strike/>" : "") + (q.style & Underline ? "<u/>" : "") + (q.look.ink ? color("color", q.look.ink) : "") + "</font>" + (q.look.fill ? "<fill><patternFill patternType=\"solid\">" + color("fgColor", q.look.fill) + color("bgColor", q.look.fill) + "</patternFill></fill>" : "") + "</dxf>";
            }
            rules += "</cfRule></conditionalFormatting>";
        }
        string i = std::to_string(s + 1);
        if (auto &list = B.sheets[s].charts; !list.empty()) {
            const string open = head + ("<Relationships xmlns=\"" + ns + "package/2006/relationships\">"), draw = ns + "drawingml/2006/", office = "application/vnd.openxmlformats-officedocument.drawing";
            string d = head + ("<xdr:wsDr xmlns:xdr=\"" + draw + "spreadsheetDrawing\" xmlns:a=\"" + draw + "main\">"), refs = open;
            for (auto &h : list) {
                string n = std::to_string(++charts);
                auto corner = [&](const char *tag, int c, i64 px, i64 r, i64 py) {
                    while (c < MaxCols - 1 && px >= colPx(s, c)) px -= colPx(s, c++);
                    while (px < 0 && c) px += colPx(s, --c);
                    r += py >= 0 ? py / 27 : -((26 - py) / 27), py = (py % 27 + 27) % 27;
                    return string("<xdr:") + tag + "><xdr:col>" + std::to_string(c) + "</xdr:col><xdr:colOff>" + std::to_string(std::max(i64(0), px) * 9525) + "</xdr:colOff><xdr:row>" + std::to_string(std::clamp(r, i64(0), i64(1048575))) + "</xdr:row><xdr:rowOff>" + std::to_string(py * 9525 * 20 / 27) + "</xdr:rowOff></xdr:" + tag + ">";
                };
                d += "<xdr:twoCellAnchor>" + corner("from", h.c, h.dx, h.r, h.dy) + corner("to", h.c, h.dx + h.w, h.r, h.dy + h.h) + "<xdr:graphicFrame macro=\"\"><xdr:nvGraphicFramePr><xdr:cNvPr id=\"" + std::to_string(charts + 1) + "\" name=\"Chart " + n + "\"/><xdr:cNvGraphicFramePr/></xdr:nvGraphicFramePr><xdr:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"0\" cy=\"0\"/></xdr:xfrm><a:graphic><a:graphicData uri=\"" + draw + "chart\"><c:chart xmlns:c=\"" + draw + "chart\" xmlns:r=\"" + rel + "\" r:id=\"rId" + n + "\"/></a:graphicData></a:graphic></xdr:graphicFrame><xdr:clientData/></xdr:twoCellAnchor>";
                refs += "<Relationship Id=\"rId" + n + "\" Type=\"" + rel + "/chart\" Target=\"../charts/chart" + n + ".xml\"/>";
                files.push_back({"xl/charts/chart" + n + ".xml", chartXml(h)});
                types += "<Override PartName=\"/xl/charts/chart" + n + ".xml\" ContentType=\"" + office + "ml.chart+xml\"/>";
            }
            files.push_back({"xl/drawings/drawing" + i + ".xml", d + "</xdr:wsDr>"});
            files.push_back({"xl/drawings/_rels/drawing" + i + ".xml.rels", refs + "</Relationships>"});
            files.push_back({"xl/worksheets/_rels/sheet" + i + ".xml.rels", open + "<Relationship Id=\"rId1\" Type=\"" + rel + "/drawing\" Target=\"../drawings/drawing" + i + ".xml\"/></Relationships>"});
            types += "<Override PartName=\"/xl/drawings/drawing" + i + ".xml\" ContentType=\"" + office + "+xml\"/>";
            tail = "<drawing r:id=\"rId1\"/>";
        }
        files.push_back({"xl/worksheets/sheet" + i + ".xml", o + "</sheetData>" + rules + tail + "</worksheet>"});
        if (files.back().second.size() > 0xF0000000u) return false;
        types += "<Override PartName=\"/xl/worksheets/sheet" + i + ".xml\" ContentType=\"" + ct + "worksheet+xml\"/>";
        list += "<sheet name=\"" + escape(B.sheets[s].name) + "\" sheetId=\"" + i + "\" r:id=\"rId" + i + "\"/>";
        rels += "<Relationship Id=\"rId" + i + "\" Type=\"" + rel + "/worksheet\" Target=\"worksheets/sheet" + i + ".xml\"/>";
    }
    string fmts, xfs, fonts, fills, edges;
    vector<std::array<u32, 4>> frames{{}};
    vector<std::pair<int, u32>> faces;
    vector<u32> paints{0, 0};
    auto slot = [](auto &list, auto v, int from) { size_t i = std::find(list.begin() + from, list.end(), v) - list.begin(); if (i == list.size()) list.push_back(v); return std::to_string(i); };
    slot(faces, std::pair<int, u32>{0, 0}, 0);
    for (size_t i = 0; i < styles.size(); i++) {
        int fmt = styles[i] >> 16 & 255, dec = styles[i] >> 8 & 255, st = styles[i] & 255;
        Look look = B.looks[styles[i] >> 32];
        string zeros = dec ? "." + string(dec, '0') : "", id = std::to_string(fmt ? 164 + i : 0);
        string code[] = {"", "#,##0" + zeros, "\"$\"#,##0" + zeros, "0" + zeros + "%", "yyyy-mm-dd", "yyyy-mm-dd hh:mm:ss"};
        if (fmt) fmts += "<numFmt numFmtId=\"" + id + "\" formatCode=\"" + escape(code[fmt]) + "\"/>";
        xfs += "<xf numFmtId=\"" + id + "\" fontId=\"" + slot(faces, std::pair<int, u32>{st & (Bold | Italic | Underline | Strike), look.ink}, 0) + "\" fillId=\"" + (look.fill ? slot(paints, look.fill, 2) : "0") + "\" applyFill=\"1\" borderId=\"" + slot(frames, look.rim, 0) + "\" applyBorder=\"1\" xfId=\"0\" applyNumberFormat=\"1\" applyFont=\"1\"";
        const char *al = st & Left ? "left" : st & Center ? "center" : st & Right ? "right" : nullptr;
        xfs += al ? string(" applyAlignment=\"1\"><alignment horizontal=\"") + al + "\"/></xf>" : "/>";
    }
    for (auto [st, ink] : faces) fonts += string("<font>") + (st & Bold ? "<b/>" : "") + (st & Italic ? "<i/>" : "") + (st & Strike ? "<strike/>" : "") + (st & Underline ? "<u/>" : "") + "<sz val=\"11\"/>" + (ink ? color("color", ink) : "") + "<name val=\"Calibri\"/></font>";
    for (size_t i = 2; i < paints.size(); i++) fills += "<fill><patternFill patternType=\"solid\">" + color("fgColor", paints[i]) + "</patternFill></fill>";
    for (auto &f : frames) {
        edges += "<border>";
        for (auto [tag, k] : {std::pair{"left", 2}, {"right", 3}, {"top", 0}, {"bottom", 1}}) edges += string("<") + tag + (f[k] ? string(" style=\"") + rims[f[k] >> 24 & 15] + "\">" + (f[k] >> 31 ? "<color auto=\"1\"/>" : color("color", 0xff000000 | f[k])) + "</" + tag + ">" : "/>");
        edges += "<diagonal/></border>";
    }
    if (!fmts.empty()) fmts = "<numFmts count=\"" + std::to_string(std::count(fmts.begin(), fmts.end(), '<')) + "\">" + fmts + "</numFmts>";
    files.insert(files.begin(), {
        {"[Content_Types].xml", head + ("<Types xmlns=\"" + ns + "package/2006/content-types\"><Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/><Default Extension=\"xml\" ContentType=\"application/xml\"/><Override PartName=\"/xl/workbook.xml\" ContentType=\"" + ct + "sheet.main+xml\"/><Override PartName=\"/xl/styles.xml\" ContentType=\"" + ct + "styles+xml\"/>" + types + "</Types>")},
        {"_rels/.rels", head + ("<Relationships xmlns=\"" + ns + "package/2006/relationships\"><Relationship Id=\"rId1\" Type=\"" + rel + "/officeDocument\" Target=\"xl/workbook.xml\"/></Relationships>")},
        {"xl/workbook.xml", head + ("<workbook xmlns=\"" + main + "\" xmlns:r=\"" + rel + "\"><sheets>" + list + "</sheets><calcPr fullCalcOnLoad=\"1\"/></workbook>")},
        {"xl/_rels/workbook.xml.rels", head + ("<Relationships xmlns=\"" + ns + "package/2006/relationships\">" + rels + "<Relationship Id=\"rIdStyles\" Type=\"" + rel + "/styles\" Target=\"styles.xml\"/></Relationships>")},
        {"xl/styles.xml", head + ("<styleSheet xmlns=\"" + main + "\">" + fmts + "<fonts count=\"" + std::to_string(faces.size()) + "\">" + fonts + "</fonts><fills count=\"" + std::to_string(paints.size()) + "\"><fill><patternFill patternType=\"none\"/></fill><fill><patternFill patternType=\"gray125\"/></fill>" + fills + "</fills><borders count=\"" + std::to_string(frames.size()) + "\">" + edges + "</borders><cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs><cellXfs count=\"" + std::to_string(styles.size()) + "\">" + xfs + "</cellXfs><dxfs count=\"" + std::to_string(dxf) + "\">" + dxfs + "</dxfs></styleSheet>")},
    });
    return writeFile(path, {zip(files)});
}

inline bool isXlsx(const string &p) { string u = upper(p); return u.ends_with(".XLSX") || u.ends_with(".XLSM"); }
inline bool isOds(const string &p) { return upper(p).ends_with(".ODS"); }
inline string odsFormula(string_view f) {
    if (size_t i = f.find(":="); i < 12) f.remove_prefix(i + 1);
    string o;
    for (size_t i = 0; i < f.size(); i++) {
        if (f[i] == '"') { do o += f[i++]; while (i < f.size() && f[i] != '"'); o += '"'; continue; }
        if (f[i] == ';') { o += ','; continue; }
        for (string_view lead : {"COM.MICROSOFT.", "ORG.LIBREOFFICE.", "ORG.OPENOFFICE."}) if (f.substr(i).starts_with(lead)) i += lead.size();
        if (f[i] != '[') { o += f[i]; continue; }
        bool quoted = false, bad = false, first = true;
        string part, sheet, all;
        for (i++; i < f.size(); i++) {
            char c = f[i];
            if (c == '\'') quoted = !quoted;
            if (!quoted && c == '#') bad = true;
            if (!quoted && c == '.') { sheet = part.starts_with("$") ? part.substr(1) : part; part.clear(); continue; }
            if (!quoted && (c == ':' || c == ']')) {
                all += (first ? sheet.empty() ? "" : sheet + "!" : ":") + part;
                first = false;
                part.clear();
                if (c == ']') break;
                continue;
            }
            part += c;
        }
        o += bad ? "#REF!" : all;
    }
    return o;
}
inline bool loadOds(const string &path) {
    Zip z;
    if (!z.open(path)) return false;
    std::map<string, Cell, std::less<>> looks;
    std::map<string, std::pair<int, int>, std::less<>> codes;
    std::map<string, int, std::less<>> widths;
    auto color = [](string_view v) { return v.size() == 7 && v[0] == '#' ? 0xff000000 | (u32)strtoul(string(v.substr(1)).c_str(), nullptr, 16) : 0; };
    auto inch = [](string_view v) { string s(v); char *e; double n = strtod(s.c_str(), &e); return n * (string_view(e) == "in" ? 96 : string_view(e) == "cm" ? 37.8 : string_view(e) == "mm" ? 3.78 : string_view(e) == "pt" ? 1.333 : 0); };
    string data;
    B.sheets.clear();
    for (const char *part : {"styles.xml", "content.xml"}) {
        data = z.read(part);
        Cell *now = nullptr;
        string column, code, skip;
        int depth = 0, r = 0, c = 0, again = 1, wide = 1;
        i64 budget = 8000000;
        vector<Cell> base;
        vector<std::pair<int, Cell>> row;
        bool inCell = false, text = false, lines = false, filled = false;
        string type, value, form, dress, words;
        auto style = [&](string_view n) { auto i = looks.find(n); return i == looks.end() ? Cell{} : i->second; };
        for (Xml x{data}; x.next();) {
            auto n = x.name;
            if (depth) { if (n == skip && !x.self) depth += x.close ? -1 : 1; continue; }
            if (!x.close && !x.self && (n == "tracked-changes" || n == "shapes" || n == "frame" || n == "annotation" || n == "custom-shape")) { skip = n; depth = 1; continue; }
            if (inCell && text) words += unescape(x.text);
            if (n == "style" && !x.close) {
                now = nullptr, column.clear();
                string name(x.attr("style:name"));
                if (x.attr("style:family") == "table-column") column = name;
                if (x.attr("style:family") != "table-cell") continue;
                Cell base = style(x.attr("style:parent-style-name"));
                if (auto i = codes.find(x.attr("style:data-style-name")); i != codes.end()) base.fmt = i->second.first, base.dec = i->second.second;
                now = &(looks[name] = base);
            } else if (n == "table-column-properties" && !column.empty()) { if (int w = inch(x.attr("style:column-width"))) widths[column] = std::clamp(w, 20, 900); }
            else if (now && !x.close && n.ends_with("-properties")) {
                Look l = B.looks[now->look];
                if (n == "table-cell-properties") {
                    if (auto v = x.attr("fo:background-color"); !v.empty()) l.fill = color(v);
                    static const char *keys[] = {"fo:border-top", "fo:border-bottom", "fo:border-left", "fo:border-right"};
                    for (int s = 0; s < 4; s++) {
                        auto v = x.attr("fo:border");
                        if (v.empty()) v = x.attr(keys[s]);
                        if (v.empty()) continue;
                        double w = inch(v.substr(0, v.find(' ')));
                        u32 kind = v == "none" || w <= 0 ? 0 : v.find("double") != v.npos ? 6 : v.find("dashed") != v.npos ? 3 : v.find("dotted") != v.npos ? 4 : w < 1.7 ? 1 : w < 2.9 ? 2 : 5, tint = v.find('#') == v.npos ? 0 : color(v.substr(v.find('#'), 7)) & 0xffffff;
                        l.rim[s] = kind ? kind << 24 | (tint ? tint : 0x80000000) : 0;
                    }
                } else if (n == "text-properties") {
                    auto set = [&](const char *key, u8 bit, string_view off) { if (auto v = x.attr(key); !v.empty()) now->style = v == off ? now->style & ~bit : now->style | bit; };
                    set("fo:font-weight", Bold, "normal"), set("fo:font-style", Italic, "normal"), set("style:text-underline-style", Underline, "none"), set("style:text-line-through-style", Strike, "none");
                    if (auto v = x.attr("fo:color"); !v.empty()) l.ink = color(v) == 0xff000000 ? 0 : color(v);
                } else if (auto v = x.attr("fo:text-align"); n == "paragraph-properties" && !v.empty()) now->style = (now->style & ~(Left | Center | Right)) | (v == "center" ? Center : v == "end" || v == "right" ? Right : Left);
                now->look = lookId(l);
            } else if (n.ends_with("-style") && !x.close && !x.attr("style:name").empty()) {
                code = x.attr("style:name");
                codes[code] = {n == "currency-style" ? Number : n == "percentage-style" ? Percent : n == "date-style" ? Date : n == "time-style" ? DateTime : General, 2};
            } else if (n == "number" && !x.close && !code.empty()) {
                auto &f = codes[code];
                f.second = std::clamp(x.number("number:decimal-places"), 0, 10);
                if (!f.first && (!x.attr("number:decimal-places").empty() || x.attr("number:grouping") == "true")) f.first = Number;
            } else if (n == "hours" && !code.empty()) codes[code].first = DateTime;
            else if (n == "currency-symbol" && x.close && x.text.find('$') != string_view::npos) codes[code].first = Money;
            else if (n == "table" && !x.close) { B.sheets.push_back({unescape(x.attr("table:name")), {}, {}, {}}); r = c = 0; base.clear(); row.clear(); }
            else if (B.sheets.empty()) continue;
            else if (n == "table-column" && !x.close) {
                Sheet &sh = B.sheets.back();
                Cell def = style(x.attr("table:default-cell-style-name"));
                auto w = widths.find(x.attr("table:style-name"));
                for (int k = std::min(x.number("table:number-columns-repeated", 1), 1024 - (int)base.size()); k-- > 0;) {
                    if (w != widths.end()) sh.width.resize(base.size()), sh.width.push_back(w->second);
                    base.push_back(def);
                }
            } else if (n == "table-row") {
                if (!x.close) again = std::max(1, x.number("table:number-rows-repeated", 1)), c = 0, filled = false, row.clear();
                if (!x.close && !x.self) continue;
                Sheet &sh = B.sheets.back();
                if (r + i64(again) > MaxRows) break;
                if (!row.empty() && (filled || again < 1000)) for (int k = 0; k < again; k++) {
                    if (k && (budget -= row.back().first + 1) < 0) { B.lossy = true; break; }
                    if (r + k >= (int)sh.rows.size()) sh.rows.resize(r + k + 1);
                    for (auto &[at, q] : row) sh.rows[r + k].at(at) = k && q.kind == Form ? [&] { Cell f = formula(q.f->src); f.f->cached = q.f->cached; f.dress(q); return f; }() : q;
                }
                r += again;
            } else if (n == "table-cell" || n == "covered-table-cell") {
                if (!x.close) {
                    wide = std::clamp(x.number("table:number-columns-repeated", 1), 1, MaxCols);
                    type = x.attr("office:value-type"), form = unescape(x.attr("table:formula")), dress = x.attr("table:style-name");
                    value = x.attr(type == "date" ? "office:date-value" : type == "boolean" ? "office:boolean-value" : type == "time" ? "office:time-value" : "office:value");
                    words.clear(), inCell = true, text = lines = false;
                    int h = x.number("table:number-rows-spanned", 1), w = x.number("table:number-columns-spanned", 1);
                    if ((h > 1 || w > 1) && h > 0 && w > 0 && h < MaxRows - r && w <= MaxCols - c) B.sheets.back().merged.push_back({(int)B.sheets.size() - 1, c, r, c + w - 1, r + h - 1});
                }
                if (!x.close && !x.self) continue;
                inCell = false;
                Cell st = dress.empty() ? c < (int)base.size() ? base[c] : Cell{} : style(dress), q;
                if (type == "time") { int h = 0, m = 0; float s = 0; sscanf(value.c_str(), "PT%dH%dM%fS", &h, &m, &s); value = general((h * 3600 + m * 60 + s) / 86400.0); if (!st.fmt) st.fmt = DateTime; }
                if (type == "date" && value.size() > 19) value.resize(19);
                if (type == "boolean") value = value == "true" ? "TRUE" : "FALSE";
                bool number = type == "float" || type == "currency" || type == "percentage" || type == "time";
                if (type == "string" || (type.empty() && value.empty())) value = words;
                double d;
                u8 f;
                if (!form.empty()) {
                    q = formula(odsFormula(form));
                    Value &v = q.f->cached;
                    if (number) v = num(strtod(value.c_str(), nullptr));
                    else if (type == "boolean") v = boolean(value == "TRUE");
                    else if (type == "string") v = str(value);
                } else if (number) q = literal(general(strtod(value.c_str(), nullptr)));
                else if (!value.empty()) q = literal(value, type != "date" && type != "boolean" && toNum(value, d, f) ? Text : Raw);
                q.dress(st);
                bool content = q.len || q.kind == Form;
                filled |= content;
                if (content || (!q.plain() && wide < 256)) for (int k = 0; k < std::min(wide, MaxCols - c); k++) row.push_back({c + k, q});
                c = std::min(MaxCols, c + wide);
            } else if (inCell && n == "p") {
                if (!x.close && lines) words += '\n';
                text = !x.close && !x.self, lines = true;
            } else if (inCell && !x.close && n == "s") words.append(std::clamp(x.number("text:c", 1), 1, 1000), ' ');
            else if (inCell && !x.close && (n == "tab" || n == "line-break")) words += n == "tab" ? '\t' : '\n';
        }
    }
    return !B.sheets.empty();
}
inline void blank() { indexes.clear(); B = Book{}; hasForm = false; csv.buf = nullptr; B.sheets.push_back({"Sheet1", {}, {}, {}}); }
inline bool load(const string &path) {
    Book old = std::move(B);
    char *buf = csv.buf;
    bool forms = hasForm;
    blank();
    if (isXlsx(path) ? loadXlsx(path) : isOds(path) ? loadOds(path) : csv.open(path)) { B.path = path == "-" ? "" : path; return true; }
    B = std::move(old);
    indexes.clear();
    hasForm = forms;
    csv.buf = buf;
    return false;
}
inline bool save(const string &path, bool values = false) {
    csv.finish();
    if (upper(path).ends_with(".XLSM") || isOds(path)) return false;
    string u = upper(path);
    char d = u.ends_with(".TSV") ? '\t' : B.path == path || !isXlsx(B.path) ? B.delim : ',';
    if (u.ends_with(".CSV") && d == '\t' && B.path != path) d = ',';
    return isXlsx(path) ? saveXlsx(path) : writeFile(path, csvText(B.cur, d, values || B.sheets.size() > 1));
}
inline bool bare() { for (auto &h : B.sheets) if (!h.merged.empty() || !h.charts.empty()) return false; return B.looks.size() < 2; }
