PREFIX = $(HOME)/.local
TOOLS = $(HOME)/.ftlc/bin
FLAGS = -std=c++23 -O3
VERSION = $(shell sed -n 's/^.define RULO_VERSION "\(.*\)"/\1/p' src/update.hpp)
SOURCES = $(wildcard src/*.hpp)
ZIG = $(or $(shell command -v zig),$(TOOLS)/zig/zig)
WINDOWS = $(ZIG) c++ -target x86_64-windows-gnu -march=haswell $(FLAGS) -s -D_FILE_OFFSET_BITS=64 -D_USE_MATH_DEFINES -Wl,--stack,125829120
WINDOWS_LIBS = -lws2_32 -ldwmapi -lgdi32 -luser32

ifeq ($(shell uname -s),Darwin)
SDK = $(shell xcrun --show-sdk-path)
CXX = $(ZIG) c++ -target aarch64-macos.13.0
CXXFLAGS = $(FLAGS) -s -x objective-c++ -fobjc-arc -F$(SDK)/System/Library/Frameworks -idirafter $(SDK)/usr/include -L$(SDK)/usr/lib -Wl,-stack_size,0x7800000 -framework Cocoa -framework IOSurface -framework QuartzCore
else
CXX = $(or $(shell command -v ftlc),$(TOOLS)/ftlc)
CXXFLAGS = $(FLAGS) -Wno-int-division
endif

rulo: src/main.cpp $(SOURCES)
	$(CXX) $(CXXFLAGS) -o $@ src/main.cpp

rulo.exe: src/main.cpp $(SOURCES) $(wildcard packaging/rulo.*)
	$(WINDOWS) -Wl,--subsystem,windows -o $@ src/main.cpp packaging/rulo.rc $(WINDOWS_LIBS)

compiler:
	sh packaging/compiler.sh $(TOOLS)

test: rulo
	mkdir -p tests/out
	$(CXX) $(CXXFLAGS) -o tests/out/test tests/test.cpp
	tests/out/test
	sh tests/cli.sh

test.exe: tests/test.cpp $(SOURCES)
	mkdir -p tests/out
	$(WINDOWS) -o tests/out/test.exe tests/test.cpp $(WINDOWS_LIBS)

bench: tests/bench.cpp $(SOURCES)
	mkdir -p tests/out
	$(CXX) $(CXXFLAGS) -o tests/out/bench tests/bench.cpp
	tests/out/bench

bench.exe: tests/bench.cpp $(SOURCES)
	mkdir -p tests/out
	$(WINDOWS) -o tests/out/bench.exe tests/bench.cpp $(WINDOWS_LIBS)

Rulo.app: rulo $(wildcard packaging/*)
	sh packaging/app.sh $(VERSION)

packages: rulo
	sh packaging/linux.sh $(VERSION) $(TOOLS)/appimage

install: rulo
	install -Dm755 rulo $(PREFIX)/bin/rulo
	install -Dm644 rulo.svg $(PREFIX)/share/icons/hicolor/scalable/apps/rulo.svg
	install -Dm644 rulo.desktop $(PREFIX)/share/applications/rulo.desktop
	-update-desktop-database $(PREFIX)/share/applications

default: install
	xdg-mime default rulo.desktop text/csv text/tab-separated-values application/vnd.openxmlformats-officedocument.spreadsheetml.sheet application/vnd.oasis.opendocument.spreadsheet

.PHONY: compiler test test.exe bench bench.exe packages install default
