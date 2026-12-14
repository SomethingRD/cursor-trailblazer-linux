#include "window.h"
#include "common.h"

namespace window {

std::unique_ptr<Backend> create(const std::string& which, Host& host, std::function<void()> onQuit,
                                std::string& why) {
    std::string log;
    auto tryOne = [&](std::unique_ptr<Backend> b) -> std::unique_ptr<Backend> {
        std::string reason;
        if (b->init(host, onQuit, reason)) return b;
        log += std::string(b->name()) + ": " + reason + "; ";
        return nullptr;
    };
    // The Wayland window is for sessions where the layer-shell overlay is also used.
    if (which != "x11" && app::isWayland())
        if (auto b = tryOne(makeWaylandWindow())) return b;
    if (which != "wayland" && !app::env("DISPLAY").empty())
        if (auto b = tryOne(makeX11Window())) return b;
    why = log.empty() ? "no display found" : log;
    return nullptr;
}

}  // namespace window
