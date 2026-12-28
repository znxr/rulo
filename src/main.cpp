#include "files.hpp"
#include "window.hpp"
#include <sys/resource.h>

static const char *help =
    "rulo - fast spreadsheet\n\n"
    "  rulo [FILE]              open FILE (.csv .tsv .xlsx .ods) in a window\n"
    "  rulo FILE -p             print computed values\n"
    "  rulo FILE -e FORMULA     evaluate a formula, e.g. rulo sales.csv -e 'SUM(C:C)'\n"
    "  rulo FILE -o OUT         convert to .csv, .tsv or .xlsx\n"
    "  -s NAME                  select a sheet\n"
    "  --mcp                    serve AI tools over MCP, e.g. claude mcp add rulo -- rulo --mcp\n"
    "  --update                 install the latest release\n"
    "  -h, -v                   help, version\n\n"
    "FILE can be - to read CSV from standard input.\n";

static int fail(const string &s) { fprintf(stderr, "rulo: %s\n", s.c_str()); return 1; }

int main(int argc, char **argv) {
    rlimit stack{120 << 20, RLIM_INFINITY};
    getrlimit(RLIMIT_STACK, &stack);
    stack.rlim_cur = std::min<rlim_t>(stack.rlim_max, 120 << 20);
    setrlimit(RLIMIT_STACK, &stack);
    srand(time(nullptr) ^ getpid());
    string file, sheet, expr, out;
    bool print = false;
    for (int i = 1; i < argc; i++) {
        string a = argv[i];
        if (a == "-h" || a == "--help") { fputs(help, stdout); return 0; }
        if (a == "-v" || a == "--version") { puts("rulo " RULO_VERSION); return 0; }
        if (a == "--update") { string e = update(); puts(e.empty() ? "Rulo is up to date" : e.c_str()); return !e.empty(); }
        if (a == "--mcp") {
            Mcp m;
            if (i + 2 < argc && string(argv[i + 1]) == "--window") m.window = argv[i + 2], m.pinned = true;
            blank();
            return m.run();
        }
        if (a == "-p") print = true;
        else if (a == "-e" || a == "-o" || a == "-s") {
            if (++i >= argc) return fail(a + " needs a value");
            (a == "-e" ? expr : a == "-o" ? out : sheet) = argv[i];
        } else if (a.size() > 1 && a[0] == '-') return fail("unknown option " + a);
        else if (!file.empty()) return fail("only one file can be opened");
        else file = a;
    }
    blank();
    bool cli = print || !expr.empty() || !out.empty();
    if (!file.empty() && !load(file)) {
        if (cli || !access(file.c_str(), F_OK)) return fail("cannot open " + file);
        B.path = file;
    }
    if (!sheet.empty() && (B.cur = sheetIndex(sheet)) < 0) return fail("no sheet named " + sheet);
    if (!cli) return window();
    csv.finish();
    if (!expr.empty()) {
        Value v = evaluate(expr);
        puts(show(v).c_str());
        if (v.t == Err) return 1;
    }
    if (print && !writeFile("-", csvText(B.cur, B.delim, true))) return fail("cannot write output");
    if (!out.empty() && !save(out)) return fail("cannot write " + out);
}
