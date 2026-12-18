# Updating from a new Windows release

Keep the upstream zip you ported from as your baseline, unzip the new one next to it,
and compare only the portable files.

| Upstream file | Here | Notes |
|---|---|---|
| `trail.h`, `effects.h`, `creation.h`, `icons.h` | `src/` | copied unchanged |
| `ui.h`, `screens_home.h`, `screens_editor.h` | `src/` | small edits: .osk import (`isSkin`, `importSkin`), "Start at login" |
| `model.h` | `src/model.h` | adds `Host::importSkin` |
| `images_win.h`, `library_win.h` | `src/images.cpp`, `src/library.cpp` | rewritten (Cairo + libjpeg, POSIX) |
| `engine.cpp` | `src/engine.cpp`, `src/overlay_*.cpp` | rewritten (X11 / Wayland, evdev clicks) |
| `main.cpp`, `window.cpp` | `src/main.cpp`, `src/window_*.cpp` | rewritten (tray over D-Bus, layer-shell) |

1. `diff -ru old/ new/` on the portable files; merge each with
   `git merge-file mine old new`.
2. If `Host` or `Gfx` gained a method, implement it in `main.cpp` / `gfx_cairo.cpp`.
3. `make && make tests/render_ui && ./tests/render_ui out.png` to look at the UI headless.
4. Bump `pkgver` in the PKGBUILD, `updpkgsums`, `makepkg --printsrcinfo > .SRCINFO`.
