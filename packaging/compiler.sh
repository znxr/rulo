#!/bin/sh
set -eu
mkdir -p "$1/zig"
cd "$1"
fetch() {
    curl -fsSL --proto =https -o download "$1"
    echo "$2  download" | if command -v shasum >/dev/null; then shasum -a 256 -c -; else sha256sum -c -; fi
}
if [ "$(uname -s)" = Darwin ]; then
    fetch https://ziglang.org/download/0.17.1/zig-aarch64-macos-0.17.1.tar.xz 75f1bc7a1e9852f17ec9a0c1895f767c4ec56d46bc8a834920eece1d0359dd8d
else
    fetch https://rysana.com/ftlc/releases/0.5.1/ftlc-x64-linux 13efc47f86116ba380c9990bad8af4bde88172cb98058be9ff5fe60965a821ec
    chmod 755 download
    mv download ftlc
    fetch https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64 2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d
    mv download appimage
    fetch https://ziglang.org/download/0.17.1/zig-x86_64-linux-0.17.1.tar.xz 3581863e3cbcfd0fce0efc682ce7e9e93da96668a977791d356a26d2a7e9b17a
fi
tar -xf download -C zig --strip-components 1
rm download
