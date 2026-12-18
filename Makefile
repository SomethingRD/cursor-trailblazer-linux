# Cursor Trailblazer for Linux
VERSION  = 1.1.0
PREFIX  ?= /usr
BINDIR  ?= $(PREFIX)/bin
DATADIR ?= $(PREFIX)/share
PKGDATA  = $(DATADIR)/cursor-trailblazer

CXX      ?= g++
CXXFLAGS ?= -O2
CXXFLAGS += -std=c++17 -Wall -Wextra -Wno-unused-parameter -DVERSION='"$(VERSION)"' -DPKGDATADIR='"$(PKGDATA)"' -Isrc -Igen
PKGS     = wayland-client xkbcommon x11 xext xrender xfixes xcursor cairo pangocairo fontconfig gio-2.0 gio-unix-2.0 libjpeg
CXXFLAGS += $(shell pkg-config --cflags $(PKGS))
LIBS     = $(shell pkg-config --libs $(PKGS)) -lpthread

WP_DIR  := $(shell pkg-config --variable=pkgdatadir wayland-protocols)
GEN      = gen
PROTO_H  = $(GEN)/xdg-shell-client-protocol.h $(GEN)/viewporter-client-protocol.h \
           $(GEN)/fractional-scale-v1-client-protocol.h $(GEN)/xdg-output-unstable-v1-client-protocol.h \
           $(GEN)/wlr-layer-shell-unstable-v1-client-protocol.h \
           $(GEN)/cursor-shape-v1-client-protocol.h $(GEN)/tablet-v2-client-protocol.h
PROTO_C  = $(PROTO_H:client-protocol.h=protocol.c)

CORE = common settings images library gfx_cairo wl_common overlay_wl overlay_x11 source engine window window_wl window_x11 dotcursor dbus control
CORE_O = $(CORE:%=$(GEN)/%.o) $(GEN)/protocols.o

all: cursor-trailblazer

$(GEN):
	mkdir -p $(GEN)

$(GEN)/xdg-shell-%-protocol.h: | $(GEN)
	wayland-scanner client-header $(WP_DIR)/stable/xdg-shell/xdg-shell.xml $@
$(GEN)/xdg-shell-protocol.c: | $(GEN)
	wayland-scanner private-code $(WP_DIR)/stable/xdg-shell/xdg-shell.xml $@
$(GEN)/xdg-shell-client-protocol.h: | $(GEN)
	wayland-scanner client-header $(WP_DIR)/stable/xdg-shell/xdg-shell.xml $@
$(GEN)/viewporter-client-protocol.h: | $(GEN)
	wayland-scanner client-header $(WP_DIR)/stable/viewporter/viewporter.xml $@
$(GEN)/viewporter-protocol.c: | $(GEN)
	wayland-scanner private-code $(WP_DIR)/stable/viewporter/viewporter.xml $@
$(GEN)/fractional-scale-v1-client-protocol.h: | $(GEN)
	wayland-scanner client-header $(WP_DIR)/staging/fractional-scale/fractional-scale-v1.xml $@
$(GEN)/fractional-scale-v1-protocol.c: | $(GEN)
	wayland-scanner private-code $(WP_DIR)/staging/fractional-scale/fractional-scale-v1.xml $@
$(GEN)/xdg-output-unstable-v1-client-protocol.h: | $(GEN)
	wayland-scanner client-header $(WP_DIR)/unstable/xdg-output/xdg-output-unstable-v1.xml $@
$(GEN)/xdg-output-unstable-v1-protocol.c: | $(GEN)
	wayland-scanner private-code $(WP_DIR)/unstable/xdg-output/xdg-output-unstable-v1.xml $@
$(GEN)/cursor-shape-v1-client-protocol.h: | $(GEN)
	wayland-scanner client-header $(WP_DIR)/staging/cursor-shape/cursor-shape-v1.xml $@
$(GEN)/cursor-shape-v1-protocol.c: | $(GEN)
	wayland-scanner private-code $(WP_DIR)/staging/cursor-shape/cursor-shape-v1.xml $@
$(GEN)/tablet-v2-client-protocol.h: | $(GEN)
	wayland-scanner client-header $(WP_DIR)/stable/tablet/tablet-v2.xml $@
$(GEN)/tablet-v2-protocol.c: | $(GEN)
	wayland-scanner private-code $(WP_DIR)/stable/tablet/tablet-v2.xml $@

# The protocol has an argument called "namespace", a C++ keyword; rename it in the header.
$(GEN)/wlr-layer-shell-unstable-v1-client-protocol.h: | $(GEN)
	wayland-scanner client-header protocols/wlr-layer-shell-unstable-v1.xml $@
	sed -i 's/const char \*namespace)/const char *name_space)/; s/const char \*namespace,/const char *name_space,/; s/, namespace)/, name_space)/' $@
$(GEN)/wlr-layer-shell-unstable-v1-protocol.c: | $(GEN)
	wayland-scanner private-code protocols/wlr-layer-shell-unstable-v1.xml $@

# All the generated protocol code in one object.
$(GEN)/protocols.c: $(PROTO_C)
	cat $(PROTO_C) > $@
$(GEN)/protocols.o: $(GEN)/protocols.c
	$(CC) $(CFLAGS) -O2 -c $< -o $@

$(GEN)/%.o: src/%.cpp $(wildcard src/*.h) $(PROTO_H)
	$(CXX) $(CXXFLAGS) -c $< -o $@

cursor-trailblazer: src/main.cpp $(CORE_O)
	$(CXX) $(CXXFLAGS) $< $(CORE_O) -o $@ $(LIBS)

tests/render_ui: tests/render_ui.cpp $(CORE_O)
	$(CXX) $(CXXFLAGS) $< $(CORE_O) -o $@ $(LIBS)

install: cursor-trailblazer
	install -Dm755 cursor-trailblazer $(DESTDIR)$(BINDIR)/cursor-trailblazer
	install -Dm644 data/fonts/Rubik-Regular.ttf $(DESTDIR)$(PKGDATA)/fonts/Rubik-Regular.ttf
	install -Dm644 data/fonts/Rubik-Bold.ttf $(DESTDIR)$(PKGDATA)/fonts/Rubik-Bold.ttf
	install -Dm644 data/fonts/Rubik-ExtraBold.ttf $(DESTDIR)$(PKGDATA)/fonts/Rubik-ExtraBold.ttf
	install -Dm644 data/fonts/OFL.txt $(DESTDIR)$(PKGDATA)/fonts/OFL.txt
	install -Dm644 data/cursor-trailblazer-mime.xml $(DESTDIR)$(DATADIR)/mime/packages/cursor-trailblazer.xml
	install -Dm644 data/cursor-trailblazer.desktop $(DESTDIR)$(DATADIR)/applications/cursor-trailblazer.desktop
	install -Dm644 data/cursor-trailblazer-256.png $(DESTDIR)$(DATADIR)/icons/hicolor/256x256/apps/cursor-trailblazer.png
	install -Dm644 LICENSE $(DESTDIR)$(DATADIR)/licenses/cursor-trailblazer/LICENSE

dist:
	rm -rf /tmp/ctl-dist && mkdir -p /tmp/ctl-dist/cursor-trailblazer-linux-$(VERSION)
	cp -r Makefile LICENSE README.md preview.png src data protocols tests docs /tmp/ctl-dist/cursor-trailblazer-linux-$(VERSION)/
	tar -C /tmp/ctl-dist -czf cursor-trailblazer-linux-$(VERSION).tar.gz cursor-trailblazer-linux-$(VERSION)

clean:
	rm -rf $(GEN) cursor-trailblazer tests/render_ui
.PHONY: all clean install dist
