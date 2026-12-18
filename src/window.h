// The app window. One implementation draws it on a Wayland layer-shell surface,
// the other as a plain X11 window; both show the same ui::Ui.
#pragma once
#include <functional>
#include <memory>
#include <string>
#include "model.h"

namespace window {

class Backend {
public:
    virtual ~Backend() = default;
    virtual bool init(Host& host, std::function<void()> onQuit, std::string& why) = 0;
    virtual const char* name() const = 0;
    virtual void open() = 0;
    virtual void close(bool thenQuit) = 0;  // slides away, then calls onQuit if asked
    virtual void minimize() = 0;
    virtual void toggleMaximize() = 0;
    virtual void refresh() = 0;  // after settings change elsewhere
    virtual int fd() const = 0;
    virtual bool pump() = 0;     // handles pending events; false once the connection is lost
    virtual int frame() = 0;     // draws if due; returns ms until the next frame, or -1 when idle
    virtual void shutdown() = 0;
    // Opens the window, then imports these files as if they had been dropped on it.
    virtual void openFiles(const std::vector<std::string>& paths) = 0;
    // A file dialog is about to open: get out of its way (the Wayland window sits above
    // ordinary windows), and come back when it is gone.
    virtual void suspend() {}
    virtual void resume() {}
};

std::unique_ptr<Backend> makeWaylandWindow();
std::unique_ptr<Backend> makeX11Window();

// Chooses a backend ("auto", "wayland" or "x11"). Returns null with a reason if none works.
std::unique_ptr<Backend> create(const std::string& which, Host& host, std::function<void()> onQuit,
                                std::string& why);

}  // namespace window
