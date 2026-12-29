#pragma once
#include "tools.hpp"

#define RULO_VERSION "0.1.1"
#ifndef RULO_REPO
#define RULO_REPO "znxr/rulo"
#endif
#ifndef RULO_API
#define RULO_API "https://api.github.com"
#define RULO_SITE "https://github.com"
#endif

inline bool newer(const string &a, const string &b) {
    int x[3]{}, y[3]{};
    if (sscanf(a.c_str() + (a[0] == 'v'), "%d.%d.%d", x, x + 1, x + 2) < 2) return false;
    sscanf(b.c_str(), "%d.%d.%d", y, y + 1, y + 2);
    return std::lexicographical_compare(y, y + 3, x, x + 3);
}
inline vector<string> fetch(const string &url) { return {"curl", "-fsSL", "--proto", url.starts_with("https") ? "=https" : "=http", "--proto-redir", "=https", "--connect-timeout", "10", "--max-time", "300", "--", url}; }
inline string latestUrl() { return RULO_API "/repos/" RULO_REPO "/releases/latest"; }
inline string update() {
    string out, me = selfPath(), next = me + ".new", want = RULO_ASSET, url, sum;
    if (!Job::run(fetch(latestUrl()), out)) return "Could not check for updates: " + out.substr(0, 200);
    Json j = parseJson(out);
    string tag = j["tag_name"].s;
    if (!newer(tag, RULO_VERSION)) return "";
    for (auto &[_, a] : j["assets"].k) if (a["name"].s == want) url = a["browser_download_url"].s, sum = a["digest"].s;
    if (!url.starts_with(RULO_SITE "/" RULO_REPO "/releases/download/") || !sum.starts_with("sha256:") || sum.size() != 71) return "Version " + tag + " has no verified download for this computer";
    if (access(me.substr(0, me.rfind('/') + 1).c_str(), W_OK)) return "Download " + tag + " from github.com/" RULO_REPO "/releases to update this installation";
    auto get = fetch(url);
    get.insert(get.begin() + 1, {"-o", next});
    string error;
    if (!Job::run(get, out)) error = "Download failed: " + out.substr(0, 200);
    else if (!Job::run(checksum(next), out) || out.find(sum.substr(7)) == string::npos) error = "The download does not match its checksum";
    else if (chmod(next.c_str(), 0755) || !Job::run({next, "-v"}, out) || newer(tag, out.substr(std::min<size_t>(5, out.size())))) error = "The new version does not run here";
    else if (!swapIn(next, me)) error = "Could not replace " + me;
    if (!error.empty()) { unlink(next.c_str()); return error; }
    return "";
}
