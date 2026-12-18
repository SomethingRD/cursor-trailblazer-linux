# Writing the GNOME Shell / KDE extensions

GNOME (Mutter) and KDE (KWin) do not let normal programs ask where the pointer is,
and they do not support the layer-shell overlay on GNOME. The app therefore has a
"feed" mode: an extension running inside the compositor sends the pointer position
over a Unix socket, and the app draws the trail from that.

Socket: `$XDG_RUNTIME_DIR/cursor-trailblazer.sock` (stream socket, one command per line).

    pos X Y        pointer position in logical pixels (no reply; send at 60-120 Hz)
    click left|right   a mouse click (no reply), for click bursts
    open           show the settings window
    pause / resume / toggle-pause
    import PATH    import a .cstr, .cstrpak or .osk
    open-files<TAB>P1<TAB>P2   open the window and import these, with feedback
    status         one line saying what the app is using
    quit

The first `pos` line switches the app to feed mode for the rest of the session.

* GNOME: in the extension, listen to `global.stage` `motion-event` (or poll
  `global.get_pointer()` from a 8 ms timeout) and write `pos x y\n`. The trail overlay
  itself must also be drawn by the extension on GNOME, because Mutter has no
  layer-shell; today the app starts X11 overlay through XWayland as the fallback.
* KDE: KWin scripts can use `workspace.cursorPos` with a timer, and send through a
  small helper (`cursor-trailblazer` is not needed: `socat - UNIX-CONNECT:...` works).

Quick manual test: `printf 'pos 400 300\n' | socat - UNIX-CONNECT:$XDG_RUNTIME_DIR/cursor-trailblazer.sock`
