#!/bin/sh
set -eu
rm -rf Rulo.app
mkdir -p Rulo.app/Contents/MacOS Rulo.app/Contents/Resources
cp rulo Rulo.app/Contents/MacOS/rulo
sed "s/VERSION/$1/" packaging/Info.plist > Rulo.app/Contents/Info.plist
cp packaging/rulo.icns Rulo.app/Contents/Resources/rulo.icns
codesign --force --sign - Rulo.app
codesign --verify --strict Rulo.app
