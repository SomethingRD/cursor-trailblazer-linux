<h1 align="left">
  <img src="icon.png" width="40" alt="" align="top">
  Cursor Trailblazer
</h1>

A Linux rewrite of [Cursor Trailblazer](https://github.com/KhoiCookie/cursor-trailblazer) 
(Windows, MIT) using Cairo/Pango, Wayland layer-shell and X11.

A lightweight, click-through cursor trail for Linux, inspired by the trail in rhythm games such as osu!.


> [!CAUTION]
> This project and its code is **very** highly assisted by the use of [Claude AI](https://claude.ai).
> Things might break or not work as expected.

> [!NOTE]
> *Some (around half) of the information below might have been written by AI.*

<p align="center">
  <img src="https://img.shields.io/badge/claude-%23D97757.svg?style=for-the-badge&logo=claude&logoColor=white" alt="Claude" />
  <img src="https://img.shields.io/badge/c%2B%2B-%2300599C.svg?style=for-the-badge&logo=cplusplus&logoColor=white" alt="C++" />
  <img src="https://img.shields.io/badge/LICENSE-MIT-informational?style=for-the-badge" alt="LICENSE">
  <img alt="Fork of Cursor Trailblazer" src="https://img.shields.io/badge/FORK_OF-CURSOR_TRAILBLAZER-lightblue?style=for-the-badge&logo=git&logoColor=white">
</p>

![hello, written by five cursor trails](preview.png)


## Features

- Glow ribbon or classic dots
- Cyan, pink, gold, purple, green or rainbow
- Three lengths and three sizes
- Import an osu! skin `(.osk)` to use its cursor and cursor trail (feature ported from the [cr1msonnnn's fork of Cursor Trailblazer](https://github.com/cr1msonnnn/crimson-trailblazer))
- Glowing dot cursor in your chosen color (turn it off with **Dot cursor** in the tray menu)
- App window with live previews, search, details pages and animations
- Tray menu with pause, start at login and exit
- Written in C++ using Cairo/Pango, Wayland layer-shell and X11.


## Session Compatibility

| Session | Trail overlay | Pointer position | Dot cursor |
|---|---|---|---|
| Hyprland | layer-shell | Hyprland IPC | generated Xcursor theme + `hyprctl setcursor` |
| sway, river, wlroots | layer-shell | not available without a feed* | no |
| X11 (any WM with a compositor) | ARGB window | XQueryPointer | XFixes |
| GNOME / KDE Wayland | via XWayland | [needs the future extension](docs/EXTENSIONS.md) | no |

\* sway users can feed positions through the control socket.


## Build and install 

### (Arch / CachyOS & Other distros that are based on Arch Linux and use `pacman` as its package manager)

    sudo pacman -S --needed base-devel wayland wayland-protocols libxkbcommon libx11 libxext \
         libxrender libxfixes libxcursor cairo pango fontconfig glib2
    make && sudo make install PREFIX=/usr

This automatically builds everything and installs the app for you, you just have to enter your password a couple times and thats it. (remove the `sudo` from these commands if your CLI is already in `su` (superuser) mode.)


## Usage: 

### CLI:
`cursor-trailblazer --tray`, `--help`.

### UI:
Open `cursor-trailblazer` from your applications menu or from the CLI. This will open the UI, you can change your settings there. If you minimize or close the UI, it is minimized to the tray icon. Alternatively, you can also change settings from the tray icon.

### Configuration file:
The entire configuration of this program is stored in `~/.config/cursor-trailblazer/config.ini` inside your home folder (a.k.a. `/home/johndoe/.config/cursor-trailblazer/config.ini`, replace `johndoe` with your username.)

### osu! skins:

Choose **Import .osk** in the app window. Only `cursor.png` and `cursortrail.png` are taken from the skin, using the `@2x` versions when it has them, and saved in `~/.config/cursor-trailblazer/skin` of your home folder. If a skin has just one of the two, the built-in one covers the other. Picking a built-in color or style switches back from the skin's trail; **Use skin** turns it on again.

`skin.ini` is not read, so the cursor is always centered and does not rotate or expand, and `cursormiddle.png` is ignored.


## Known limits:

- Games and apps that draw their own cursor (such as Sober(, the Roblox client for Linux)) keep it instead of the dot.
- The trail may not show over games in exclusive fullscreen, or over the cursor-trailblazer app itself.


## Contributing

Issues and pull requests are welcome. To request more features, contribute [here](https://github.com/KhoiCookie/cursor-trailblazer) (unless it's a linux specific feature).


## License
The app window uses the [Rubik](https://github.com/googlefonts/rubik) font under the [SIL Open Font License](OFL.txt). The code is under the [MIT license](LICENSE). Original program by KhoiCookie; osu! is a trademark of ppy Pty Ltd.
