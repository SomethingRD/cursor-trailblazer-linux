// Wayland plumbing shared by the trail overlay and the app window: finding the
// compositor's globals, tracking outputs, and shared-memory buffers.
#pragma once
#include <wayland-client.h>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "cursor-shape-v1-client-protocol.h"
#include "fractional-scale-v1-client-protocol.h"
#include "viewporter-client-protocol.h"
#include "wlr-layer-shell-unstable-v1-client-protocol.h"
#include "xdg-output-unstable-v1-client-protocol.h"

namespace wl {

class Client;

struct Rect {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // x1 and y1 are exclusive
    bool empty() const { return x1 <= x0 || y1 <= y0; }
    static Rect unite(const Rect& a, const Rect& b) {
        if (a.empty()) return b;
        if (b.empty()) return a;
        return {a.x0 < b.x0 ? a.x0 : b.x0, a.y0 < b.y0 ? a.y0 : b.y0, a.x1 > b.x1 ? a.x1 : b.x1,
                a.y1 > b.y1 ? a.y1 : b.y1};
    }
    Rect clamp(int w, int h) const {
        Rect r{x0 < 0 ? 0 : x0, y0 < 0 ? 0 : y0, x1 > w ? w : x1, y1 > h ? h : y1};
        return r.empty() ? Rect{} : r;
    }
};

struct Output {
    Client* owner = nullptr;
    uint32_t name = 0;  // registry name
    wl_output* output = nullptr;
    zxdg_output_v1* xdg = nullptr;
    int x = 0, y = 0;  // logical position in the compositor space
    int w = 0, h = 0;  // logical size (0 until the compositor tells us)
    int intScale = 1;
    int modeW = 0, modeH = 0;  // current mode in device pixels, a fallback for the size
    bool haveXdgPosition = false;
    bool haveXdgSize = false;
    bool announced = false;  // onOutputAdded has been called
    std::string label;
    int logicalW() const { return haveXdgSize ? w : modeW / (intScale ? intScale : 1); }
    int logicalH() const { return haveXdgSize ? h : modeH / (intScale ? intScale : 1); }
};

// One connection to the compositor. Not thread safe: use it from one thread.
class Client {
public:
    ~Client();
    bool connect(std::string& why);  // opens the display and gathers the globals

    wl_display* display = nullptr;
    wl_registry* registry = nullptr;
    wl_compositor* compositor = nullptr;
    wl_shm* shm = nullptr;
    wl_seat* seat = nullptr;
    zwlr_layer_shell_v1* layerShell = nullptr;
    zxdg_output_manager_v1* outputManager = nullptr;
    wp_viewporter* viewporter = nullptr;
    wp_fractional_scale_manager_v1* fractional = nullptr;
    wp_cursor_shape_manager_v1* cursorShape = nullptr;
    uint32_t seatName = 0;

    std::vector<std::unique_ptr<Output>> outputs;
    std::function<void(Output*)> onOutputAdded;
    std::function<void(Output*)> onOutputRemoved;
    std::function<void(wl_seat*, uint32_t capabilities)> onSeat;

    int fd() const { return wl_display_get_fd(display); }
    // Reads and handles whatever is waiting, without blocking. False if the
    // connection is gone (the compositor quit).
    bool pump();
    void flush() { wl_display_flush(display); }

    // The output that contains a point, or the first one.
    Output* outputAt(float x, float y);

private:
    static void globalAdd(void*, wl_registry*, uint32_t, const char*, uint32_t);
    static void globalRemove(void*, wl_registry*, uint32_t);
    void bindOutput(uint32_t name, uint32_t version);
    void trackXdgOutput(Output*);
};

// A few shm buffers of one size sharing a pool. Each remembers which part of it
// may be non-empty, so clearing a frame never costs more than what was drawn.
class ShmSurface {
public:
    struct Buf {
        wl_buffer* buffer = nullptr;
        uint32_t* px = nullptr;
        bool busy = false;  // the compositor still has it
        Rect dirty;         // where it may hold something other than transparent black
    };

    ~ShmSurface() { destroy(); }
    bool resize(wl_shm* shm, int w, int h);  // no-op when the size is unchanged
    void destroy();
    Buf* acquire();  // a free buffer with its stale part already cleared, or null
    void clearAll();
    int w() const { return w_; }
    int h() const { return h_; }

private:
    static constexpr int kCount = 3;
    Buf bufs_[kCount];
    void* map_ = nullptr;
    size_t bytes_ = 0;
    int w_ = 0, h_ = 0;
};

}  // namespace wl
