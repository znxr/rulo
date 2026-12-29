#!/bin/sh
set -eu
rm -rf dist/work
mkdir -p dist/work/rpm
cd dist/work
top=$(pwd)
src=$top/../..
install -Dm755 "$src/rulo" root/usr/bin/rulo
install -Dm644 "$src/rulo.desktop" root/usr/share/applications/rulo.desktop
install -Dm644 "$src/rulo.svg" root/usr/share/icons/hicolor/scalable/apps/rulo.svg
install -Dm644 "$src/packaging/rulo.png" root/usr/share/icons/hicolor/256x256/apps/rulo.png

cp -R root image
ln -s usr/bin/rulo image/AppRun
ln -s usr/share/applications/rulo.desktop image/rulo.desktop
cp "$src/packaging/rulo.png" image/rulo.png
ln -s rulo.png image/.DirIcon
mksquashfs image image.squashfs -all-root -noappend -quiet -no-progress
cat "$2" image.squashfs > ../Rulo-linux-x86_64.AppImage
chmod 755 ../Rulo-linux-x86_64.AppImage

cp -R root deb
install -Dm644 "$src/LICENSE" deb/usr/share/doc/rulo/copyright
mkdir deb/DEBIAN
cat > deb/DEBIAN/control <<END
Package: rulo
Version: $1
Architecture: amd64
Maintainer: znxr <13396325+znxr@users.noreply.github.com>
Installed-Size: $(du -sk root | cut -f1)
Recommends: curl, fonts-dejavu-core
Section: editors
Priority: optional
Homepage: https://github.com/znxr/rulo
Description: Fast spreadsheet
 Opens CSV, TSV, Excel and OpenDocument files, with formulas, charts,
 a command line and an assistant.
END
dpkg-deb --root-owner-group -Zxz --build deb ../rulo-linux-x86_64.deb

cp "$src/LICENSE" LICENSE
cat > rulo.spec <<END
%global debug_package %{nil}
%global __os_install_post %{nil}
Name: rulo
Version: $1
Release: 1
Summary: Fast spreadsheet
License: MIT
URL: https://github.com/znxr/rulo
Recommends: curl
%description
Opens CSV, TSV, Excel and OpenDocument files, with formulas, charts,
a command line and an assistant.
%install
cp -R $top/root/. %{buildroot}
install -Dm644 $top/LICENSE %{buildroot}%{_datadir}/licenses/rulo/LICENSE
%files
%license %{_datadir}/licenses/rulo/LICENSE
/usr/bin/rulo
/usr/share/applications/rulo.desktop
/usr/share/icons/hicolor/scalable/apps/rulo.svg
/usr/share/icons/hicolor/256x256/apps/rulo.png
END
rpmbuild -bb --quiet --target x86_64 --define "_topdir $top/rpm" --define "_binary_payload w9.xzdio" rulo.spec
mv rpm/RPMS/x86_64/rulo-*.rpm ../rulo-linux-x86_64.rpm
cd ..
rm -rf work
