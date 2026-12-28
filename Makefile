CXX = $(or $(shell command -v ftlc),$(HOME)/.ftlc/bin/ftlc)
CXXFLAGS = -std=c++23 -O3 -Wno-int-division
PREFIX = $(HOME)/.local
FTLC = https://rysana.com/ftlc/releases/0.5.1/ftlc-x64-linux
FTLC_SHA256 = 13efc47f86116ba380c9990bad8af4bde88172cb98058be9ff5fe60965a821ec

rulo: src/main.cpp $(wildcard src/*.hpp)
	$(CXX) $(CXXFLAGS) -o $@ src/main.cpp

compiler:
	mkdir -p $(HOME)/.ftlc/bin
	curl -fsSL --proto =https -o $(HOME)/.ftlc/bin/ftlc.new $(FTLC)
	echo "$(FTLC_SHA256)  $(HOME)/.ftlc/bin/ftlc.new" | sha256sum -c
	chmod 755 $(HOME)/.ftlc/bin/ftlc.new
	mv $(HOME)/.ftlc/bin/ftlc.new $(HOME)/.ftlc/bin/ftlc

test: rulo
	mkdir -p tests/out
	$(CXX) $(CXXFLAGS) -o tests/out/test tests/test.cpp
	tests/out/test
	sh tests/cli.sh

install: rulo
	install -Dm755 rulo $(PREFIX)/bin/rulo
	install -Dm644 rulo.svg $(PREFIX)/share/icons/hicolor/scalable/apps/rulo.svg
	install -Dm644 rulo.desktop $(PREFIX)/share/applications/rulo.desktop
	-update-desktop-database $(PREFIX)/share/applications

default: install
	xdg-mime default rulo.desktop text/csv text/tab-separated-values application/vnd.openxmlformats-officedocument.spreadsheetml.sheet application/vnd.oasis.opendocument.spreadsheet

.PHONY: compiler test install default
