#include "../src/files.hpp"
#include "../src/window.hpp"

static double now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
template <class F> void time(const char *name, int times, F f) {
    double best = 1e18;
    for (int i = 0; i < times; i++) { double t = now(); f(); best = std::min(best, now() - t); }
    printf("| %s | %.*f ms |\n", name, best < 10 ? 2 : 0, best);
    fflush(stdout);
}
int main() {
    setup();
    const string csvFile = "tests/out/bench.csv", big = "tests/out/bench.xlsx";
    vector<string> rows{"id,name,qty,price,date\n"};
    for (int i = 0; i < 3000000; i++) rows.back() += std::to_string(i) + ",Item " + std::to_string(i * 7919 % 10007) + "," + std::to_string(i % 50) + "," + std::to_string(i % 997) + ".25,2026-01-" + (i % 28 < 9 ? "0" : "") + std::to_string(i % 28 + 1) + "\n";
    writeFile(csvFile, rows);
    static App a;
    if (!a.loadFont()) return 1;
    a.setZoom(1);
    a.px.resize(1200 * 760);
    time("Open a CSV with 3 million rows", 1, [&] { load(csvFile); csv.finish(); });
    a.reset();
    time("Draw the window", 100, [&] { a.move(a.r + 1, 0); a.draw(); });
    time("`SUM` of 3 million cells", 3, [] { evaluate("SUM(C:C)"); });
    time("`SUMIFS` with two conditions over 3 million rows", 3, [] { evaluate("SUMIFS(D:D,B:B,\"Item 5\",C:C,\">10\")"); });
    time("`XLOOKUP` of the last of 3 million rows", 3, [] { evaluate("XLOOKUP(2999999,A:A,B:B)"); });
    time("Sort 3 million rows by a number", 1, [&] { a.c = 2; a.sort(true); });
    time("Save that CSV", 1, [] { save("tests/out/bench-saved.csv"); });
    B.sheets[0].rows.resize(100000);
    save(big);
    time("Open an Excel file with 100,000 rows", 3, [&] { load(big); });
    time("Save that Excel file", 3, [&] { save(big); });
}
