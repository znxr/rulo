#include "../src/files.hpp"
#include "../src/update.hpp"

static int failed, passed;
static void same(const string &what, const string &got, const string &want) {
    if (got == want) { passed++; return; }
    failed++;
    printf("FAIL %s\n  got  %s\n  want %s\n", what.c_str(), got.c_str(), want.c_str());
}
static void is(const string &what, bool ok) { same(what, ok ? "yes" : "no", "yes"); }
static string cell(int r, int c, int sh = 0) { return show(cellValue(sh, r, c)); }
static string tool(const string &name, const string &args) {
    bool ok = true;
    string text = tryTool(name, parseJson(args), ok);
    return ok ? text : "ERROR " + text;
}
static string sheet(int sh = 0) { return csvText(sh, ',', true)[0]; }
static string temp(const string &name) { return "tests/out/" + name; }

static void formulas() {
    blank();
    tool("write", R"({"at":"A1","rows":[["Item","Qty","Price"],["Pen",2,1.5],["Ink",4,3],["Pad",10,2.25]]})");
    static const char *cases[][2] = {
        {"SUM(B2:B4)", "16"}, {"AVERAGE(B2:B4)", "5.33333333333333"}, {"SUMPRODUCT(B2:B4,C2:C4)", "37.5"}, {"MEDIAN(B2:B4)", "4"},
        {"SUMIFS(B:B,A:A,\"P*\")", "12"}, {"COUNTIF(B:B,\">3\")", "2"}, {"XLOOKUP(\"Ink\",A:A,C:C)", "3"}, {"VLOOKUP(\"Pad\",A2:C4,3,FALSE)", "2.25"},
        {"INDEX(A2:A4,MATCH(10,B2:B4,0))", "Pad"}, {"IF(1>2,\"a\",\"b\")", "b"}, {"IFERROR(1/0,\"none\")", "none"}, {"1/0", "#DIV/0!"},
        {"2^3^2", "64"}, {"-2^2", "4"}, {"10%", "0.1"}, {"\"a\"&1+1", "a2"}, {"ROUND(2.345,2)", "2.35"}, {"MOD(-3,5)", "2"},
        {"LEFT(\"\xC3\x91""and\xC3\xBA\",2)", "\xC3\x91""a"}, {"LEN(\"\xF0\x9F\x98\x80\")", "1"}, {"UPPER(\"abc\")", "ABC"}, {"SUBSTITUTE(\"a-b-c\",\"-\",\"+\")", "a+b+c"},
        {"YEAR(DATE(2024,2,29))", "2024"}, {"MONTH(DATE(2024,1,31)+1)", "2"}, {"NOPE(1)", "#NAME?"}};
    for (auto &c : cases) same(c[0], show(evaluate(c[0])), c[1]);
}
static void editing() {
    blank();
    tool("write", R"j({"at":"A1","rows":[["n","x"],[3,"=A2*2"],[1,"=A3*2"],[2,"=SUM(A2:A4)"]]})j");
    string before = sheet();
    same("formula", cell(3, 1), "6");
    tool("structure", R"({"action":"insert","at":"2","count":2})");
    same("insert moves references", cell(5, 1), "6");
    tool("undo", "{}");
    same("undo restores the sheet", sheet(), before);
    tool("format", R"({"range":"A1:B1","merge":true,"border":"outside"})");
    is("merge", B.sheets[0].merged.size() == 1);
    is("merged cells are protected", tool("write", R"({"at":"A1","rows":[["a","b"]]})").starts_with("ERROR"));
    tool("chart", R"({"action":"add","range":"A2:B4","kind":"bar","title":"T"})");
    is("chart", B.sheets[0].charts.size() == 1 && B.sheets[0].charts[0].kind == Chart::Bar);
    tool("structure", R"({"action":"insert","at":"1"})");
    is("merge and chart follow their rows", B.sheets[0].merged[0].r0 == 1 && B.sheets[0].charts[0].series[0].val.r0 == 2);
    tool("sheet", R"({"action":"add","name":"Other"})");
    tool("write", R"j({"sheet":"Other","at":"A1","rows":[["=SUM(Sheet1!A:A)"]]})j");
    same("reference to another sheet", cell(0, 0, 1), "6");
}
static void csvFiles() {
    string text = "a;b;c\n1,5;\"x;\"\"y\"\"\";\n\"two\nlines\";007;2024-02-29\n";
    is("write csv", writeFile(temp("a.csv"), {text}) && load(temp("a.csv")));
    csv.finish();
    is("delimiter", B.delim == ';' && B.comma);
    same("decimal comma", show(evaluate("A2*2")), "3");
    is("save csv", save(temp("b.csv")));
    same("csv round trip", slurp(temp("b.csv")), text);
}
static void look(const string &file, bool charts) {
    auto &s = B.sheets[0];
    same(file + " value", show(evaluate("SUM(B3:B8)")), "920");
    is(file + " merged", s.merged.size() == 3 && s.merged[0].c1 == 3);
    is(file + " borders", B.looks[find(0, 1, 1)->look].rim[1] == 0x05eb6834 && B.looks[find(0, 4, 1)->look].rim[0] == 0x81000000);
    is(file + " charts", !charts || (s.charts.size() == 4 && s.charts[1].stacked && s.charts[3].kind == Chart::Pie && s.charts[0].title == "Sales by region"));
}
static void books() {
    is("open xlsx", load("tests/files/features.xlsx"));
    look("xlsx", true);
    is("save xlsx", save(temp("a.xlsx")) && load(temp("a.xlsx")) && !B.lossy);
    look("saved xlsx", true);
    is("save again", save(temp("b.xlsx")) && slurp(temp("a.xlsx")) == slurp(temp("b.xlsx")));
    is("open ods", load("tests/files/features.ods") && B.sheets.size() == 2);
    same("ods sheet", sheet(), "T\xC3\xADtulo & m\xC3\xA1s,,007\n2026-01-01,\"$1,000.50\",12.5%,TRUE\n2026-01-02,\"$1,001.50\",12.5%,TRUE\n2026-01-03,\"$1,002.50\",12.5%,TRUE\n,\"$3,004.50\",a;b,84\n");
    is("ods is never overwritten", !save(temp("a.ods")));
    is("example", load("example.xlsx") && B.sheets.size() == 3);
}
static void damaged() {
    u32 seed = 7;
    auto next = [&](u32 n) { return (seed = seed * 1103515245 + 12345) / 65536 % n; };
    for (const char *file : {"tests/files/features.xlsx", "tests/files/features.ods"}) {
        Zip z;
        is("open zip", z.open(file));
        vector<std::pair<string, string>> parts;
        for (auto &[name, at] : z.dir) parts.push_back({name, z.read(name)});
        for (int i = 0; i < 150; i++) {
            auto copy = parts;
            for (int k = 0; k < 8; k++) if (string &d = copy[next(copy.size())].second; !d.empty()) {
                size_t at = next(d.size());
                if (int way = next(3); way == 0) d[at] = "0123456789<>/\"-"[next(15)];
                else if (way == 1) d.erase(at, next(60));
                else d.insert(at, d.substr(at, next(80)));
            }
            string to = temp(string("damaged") + (isOds(file) ? ".ods" : ".xlsx"));
            is("write", writeFile(to, {zip(copy)}));
            if (load(to)) { for (size_t s = 0; s < B.sheets.size(); s++) csvText(s, ',', true); save(temp("damaged-out.xlsx")); }
        }
    }
    passed++;
}
static void updates() {
    is("newer", newer("v0.1.1", "0.1.0") && newer("v0.10.0", "0.9.9") && newer("v1.0.0", "0.1.0"));
    is("not newer", !newer("v0.1.0", "0.1.0") && !newer("v0.0.9", "0.1.0") && !newer("", "0.1.0") && !newer("latest", "0.1.0"));
}
static void programs() {
    Job j;
    is("start a program", j.start({"sort"}, "pear\napple\n") && j.pump(true) && !j.finish());
    std::erase(j.out, '\r');
    same("its input and output", j.out, "apple\npear\n");
    is("missing program", !Job().start({"rulo-does-not-exist"}));
    string out;
    const string args[] = {"a \"b\" c", "back\\", "\\\"", "", "{\"k\":[\"C:\\\\x y\"]}", "\xC3\xB1"};
    vector<string> call{selfPath(), "--echo"};
    call.insert(call.end(), std::begin(args), std::end(args));
    is("run itself", Job::run(call, out));
    string want;
    for (auto &a : args) want += a + "\n";
    same("arguments arrive intact", out, want);
    writeFile(temp("sum"), {"abc"});
    is("checksum", Job::run(checksum(fullPath(temp("sum"))), out) && out.find("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") != string::npos);
    int st = 0;
    awaited(aside([] { return true; }), &st, true);
    is("work aside", !st);
    awaited(aside([] { return false; }), &st, true);
    is("failed work aside", st);
}
int main(int argc, char **argv) {
    setup();
    if (argc > 1) { for (int i = 2; i < argc; i++) puts(argv[i]); return 0; }
    formulas(), editing(), csvFiles(), books(), updates(), programs(), damaged();
    printf("%d passed, %d failed\n", passed, failed);
    return failed > 0;
}
