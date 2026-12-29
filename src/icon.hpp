#pragma once
#include "files.hpp"

inline string icon() {
    static constexpr const char *art =
        "0000002578aaaaaaaaaaaaaaaaaaaaaaaaaaaa8752000000"
        "000016aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa610000"
        "00028aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa82000"
        "002aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa200"
        "018aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa810"
        "06aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa60"
        "2aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa2"
        "5aaaaaaaaaaaaaaaaaaaaaaaaacbaaaaaaaaaaaaaaaaaaa4"
        "7aaaaaaaaaaaaaaaaaaaabgknppppnjeaaaaaaaaaaaaaaa7"
        "8aaaaaaaaaaaacdbaaabioppppppppppnfaaaaaaaaaaaaa8"
        "aaaaaaaaaaafnpppmffoppppppppppppppjaaaaaaaaaaaaa"
        "aaaaaaaaaahpppppppppppppppppppppppplaaaaaaaaaaaa"
        "aaaaaaaaacppppppppppppppppppppppppppiaaaaaaaaaaa"
        "aaaaaaaaahpppppppppppppppppppppppppppdaaaaaaaaaa"
        "aaaaaaaaajpppppppppppppppppppppppppppjaaaaaaaaaa"
        "aaaaaaaaakppppppppppppppmfbbekpppppppoaaaaaaaaaa"
        "aaaaaaaaakppppppppppppphaaaaaafpppppppdaaaaaaaaa"
        "aaaaaaaaakpppppppppppphaagkkdaaippppppeaaaaaaaaa"
        "aaaaaaaaakpppppppppppmablpppnaadppppppfaaaaaaaaa"
        "aaaaaaaaakpppppppppppfajpppplaacppppppeaaaaaaaaa"
        "aaaaaaaaakppppppppppoabpppppcaagppppppcaaaaaaaaa"
        "aaaaaaaaakppppppppppnadpppppdacnpppppoaaaaaaaaaa"
        "aaaaaaaaakpppppppppplacpppppokoppppppjaaaaaaaaaa"
        "aaaaaaaaakpppppppppplaaopppppppppppppcaaaaaaaaaa"
        "aaaaaaaaakpppppppppplaaipppppppppppphaaaaaaaaaaa"
        "aaaaaaaaakpppppppppplaabnppppppppppjaaaaaaaaaaaa"
        "aaaaaaaaakpppppppppplaaadnpppppppohaaaaaaaaaaaaa"
        "aaaaaaaaakpppppppppplaaaabinpppnicaaaaaaaaaaaaaa"
        "aaaaaaaaakpppppppppplaaaaaaabcbaaaaaaaaaaaaaaaaa"
        "aaaaaaaaakpppppppppplaaaaaaaaaaaaaaaaaaaaaaaaaaa"
        "aaaaaaaaakpppppppppplaaaaaaaaaaaaaaaaaaaaaaaaaaa"
        "aaaaaaaaakpppppppppplaaaaaaaaaaaaaaaaaaaaaaaaaaa"
        "aaaaaaaaakpppppppppplaaaaaaaaaaaaaaaaaaaaaaaaaaa"
        "aaaaaaaaakpppppppppplaaaaaaaaaaaaaaaaaaaaaaaaaaa"
        "aaaaaaaaakpppppppppplaaaaaaaaaaaaaaaaaaaaaaaaaaa"
        "aaaaaaaaakpppppppppplaaaaaaaaaaaaaaaaaaaaaaaaaaa"
        "aaaaaaaaakpppppppppplaaaaaaaaaaaaaaaaaaaaaaaaaaa"
        "aaaaaaaaaippppppppppjaaaaaaaaaaaaaaaaaaaaaaaaaaa"
        "8aaaaaaaaeppppppppppeaaaaaaaaaaaaaaaaaaaaaaaaaa8"
        "7aaaaaaaaahppppppppiaaaaaaaaaaaaaaaaaaaaaaaaaaa7"
        "5aaaaaaaaaabdffffdbaaaaaaaaaaaaaaaaaaaaaaaaaaaa4"
        "2aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa2"
        "06aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa60"
        "018aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa810"
        "002aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa200"
        "00028aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa82000"
        "000016aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa610000"
        "0000002478aaaaaaaaaaaaaaaaaaaaaaaaaaaa8742000000";
    string out;
    le<u32>(out, {48, 48});
    for (int i = 0; i < 48 * 48; i++) {
        int c = art[i], d = i % 48 + i / 48, m = c < 'a' ? 0 : c - 'a', a = c < 'a' ? (c - '0') * 28 : 255;
        auto mix = [&](int from, int to, int mark) { int v = from + (to - from) * d / 94; return u32(v + (mark - v) * m / 15); };
        le<u32>(out, {u32(a) << 24 | mix(16, 0, 255) << 16 | mix(136, 62, 250) << 8 | mix(121, 66, 239)});
    }
    return out;
}
