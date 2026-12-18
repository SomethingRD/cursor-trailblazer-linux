> [!IMPORTANT]
> **This Linux rewrite is going to be discontinued/deprecated in the near future.** That’s because I *(SomethingRD)* actually don’t know how to port any of this to Linux. I admit that this project is 100% **vibecoded** *(by Claude AI)* and I do not feel right about it. It doesn’t feel right to have Claude AI to do everything for me and then I take the credit by uploading this *vibecoded slop* onto GitHub. It just doesn’t feel natural for me, even if *“AI is the future”* or whatever, I just don’t want to use AI anymore, it just feels wrong and unnatural. I don’t care if it’s the so called *”future”* or whatever, it just feels wrong to use it in my perspective.
>(I don’t really know how to put this into words, I just typed whatever came into my mind).
> 
> You can either fork this vibecoded slop repository you are currently looking at or you can fork the [original project](https://github.com/KhoiCookie/cursor-trailblazer), or just be patient and wait, because the original creator of this project (KhoiCookie) stated that the **official [Cursor Trailblazer](https://github.com/KhoiCookie/cursor-trailblazer) project is coming soon to Linux.**
> <img width="1206" height="293" alt="IMG_3217" src="https://github.com/user-attachments/assets/e374ce65-6aca-440d-9d79-e1725c35351f" />


<h1 align="center">
  <picture>
    <source media="(max-width: 600px)" srcset="READMEmobileheader.png">
    <img alt="Full sized Cursor Trailblazer logo" src="READMEheader.png">
  </picture>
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

- **Cursor Workshop:** make your own colors, styles and fully custom cursors
- Your own pictures for the cursor, the trail, the particles and the tray icon
- Trail pictures as dots, tiled end to end, or stretched along your path (handy for single-color sprites and patterns), or skip the picture and mix a color ribbon
- A particle system with amount, speed, gravity, lifetime, spread and spin
- Click bursts: little explosions (and an optional ripple) where you click, with separate left and right click amounts
- Favorites: star any cursor and it sits at the top of the home screen
- Type exact slider values: double-click a number and enter it, decimals included
- Share creations as `.cstr` files, or up to 50 at once as a `.cstrpak` pack, with their own file icons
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
## Install

Get the latest .AppImage (x86_64) release [here](https://github.com/SomethingRD/cursor-trailblazer-linux/releases)

## Build and install 

### (Arch / CachyOS & Other distros that are based on Arch Linux and use `pacman` as its package manager)

    sudo pacman -S --needed base-devel wayland wayland-protocols libxkbcommon libx11 libxext \
         libxrender libxfixes libxcursor cairo pango fontconfig glib2
    make && sudo make install PREFIX=/usr

This automatically builds everything and installs the app for you, you just have to enter your password a couple times and thats it. (remove the `sudo` from these commands if your CLI is already in `su` (superuser) mode.)

## Cursor Workshop

Hover the **Cursor Workshop** banner and pick one of three editors:

| Editor | What you change |
| --- | --- |
| Color | Hue, saturation, brightness, glow and an optional second tail color |
| Style | A ribbon (with thickness), dot, star or heart, or your own picture as dots, tiles or a stretched strip, plus spacing, taper, fade and glow |
| Full Custom | Cursor, trail and particle pictures, their size and spin, click bursts, and the tray icon |

In the Full Custom **Trail** tab, the **Image | Color** switch picks between your own picture and a plain color ribbon with the color mixer. With a picture, **Layout** decides how it follows the cursor:

| Layout | Best for |
| --- | --- |
| Dotted | Sprites you want stamped one by one, like stars or hearts |
| Tiled | Patterns and chains, repeated end to end along the path |
| Stretched | Single-color streaks and gradients, bent along the path |

The **Particles** tab has an **On/Off** switch for the trickle of particles and a **Click bursts** switch right beside it. Bursts work on their own, even when the trickle is off. Their sliders are Burst, Left click, Right click and Strength, plus a Ripple toggle.

Double-click the number above any slider to type an exact value; press Enter to keep it, or Esc to cancel.

Press **Save!** to keep a creation and use it right away. **Export** saves it as a file for a friend, who adds it with **Import** or by dropping it on the window. A creation needs a name and an author before it can be exported.

Hover any cursor on the home screen and tick the star in its top left corner to make it a favorite. Favorites always sit at the top, and the arrow on each category header opens that category as a full list.

Pictures can be PNG or JPG, up to 10 MB and 1024x1024. A pack can be up to 100 MB.

The app window edition gives `.cstr` and `.cstrpak` files their own icons and opens them on double-click (it adds the file types for your Windows user the first time it runs; no admin rights needed, and nothing is changed when you only use the tray edition). Windows can take a moment, or an Explorer restart, to refresh icons it already cached.

The tray edition can use your creations too (right-click menu), but you make them in the app.

## Usage: 

### CLI:
`cursor-trailblazer --tray`, `--help`.

### UI:
Open `cursor-trailblazer` from your applications menu or from the CLI. This will open the UI, you can change your settings there. If you minimize or close the UI, it is minimized to the tray icon. Alternatively, you can also change settings from the tray icon.

### Configuration file:
The entire configuration of this program is stored in `~/.config/cursor-trailblazer/config.ini` inside your home folder (a.k.a. `/home/johndoe/.config/cursor-trailblazer/config.ini`, replace `johndoe` with your username.)
Your creations are stored in `~/.local/share/cursor-trailblazer/library` inside your home folder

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
