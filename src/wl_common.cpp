#include "wl_common.h"
#include <errno.h>
#include <poll.h>
#include <sys/mman.h>
#include <unistd.h>
#include <algorithm>
#include <cstring>

namespace wl {

// ---- outputs ----

namespace {

void dropOutput(wl_output* o) {
    if (wl_output_get_version(o) >= WL_OUTPUT_RELEASE_SINCE_VERSION) wl_output_release(o);
    else wl_output_destroy(o);
}

void outGeometry(void* data, wl_output*, int32_t x, int32_t y, int32_t, int32_t, int32_t,
                 const char*, const char*, int32_t) {
    Output* o = (Output*)data;
    if (!o->haveXdgPosition) { o->x = x; o->y = y; }
}
void outMode(void* data, wl_output*, uint32_t flags, int32_t w, int32_t h, int32_t) {
    Output* o = (Output*)data;
    if (flags & WL_OUTPUT_MODE_CURRENT) { o->modeW = w; o->modeH = h; }
}
void outScale(void* data, wl_output*, int32_t factor) { ((Output*)data)->intScale = factor; }
void outName(void* data, wl_output*, const char* name) { ((Output*)data)->label = name; }
void outDescription(void*, wl_output*, const char*) {}

void xdgPosition(void* data, zxdg_output_v1*, int32_t x, int32_t y) {
    Output* o = (Output*)data;
    o->x = x;
    o->y = y;
    o->haveXdgPosition = true;
}
void xdgSize(void* data, zxdg_output_v1*, int32_t w, int32_t h) {
    Output* o = (Output*)data;
    o->w = w;
    o->h = h;
    o->haveXdgSize = true;
}
void xdgDone(void*, zxdg_output_v1*) {}
void xdgName(void*, zxdg_output_v1*, const char*) {}
void xdgDescription(void*, zxdg_output_v1*, const char*) {}

const zxdg_output_v1_listener kXdgListener = {xdgPosition, xdgSize, xdgDone, xdgName,
                                              xdgDescription};

void seatCaps(void* data, wl_seat* seat, uint32_t caps) {
    Client* c = (Client*)data;
    if (c->onSeat) c->onSeat(seat, caps);
}
void seatName(void*, wl_seat*, const char*) {}
const wl_seat_listener kSeatListener = {seatCaps, seatName};

}  // namespace

void Client::trackXdgOutput(Output* o) {
    if (!outputManager || o->xdg) return;
    o->xdg = zxdg_output_manager_v1_get_xdg_output(outputManager, o->output);
    zxdg_output_v1_add_listener(o->xdg, &kXdgListener, o);
}

void Client::bindOutput(uint32_t name, uint32_t version) {
    auto out = std::make_unique<Output>();
    out->name = name;
    out->output = (wl_output*)wl_registry_bind(registry, name, &wl_output_interface,
                                               std::min<uint32_t>(version, 4));
    Output* o = out.get();
    o->owner = this;
    static const auto done = [](void* data, wl_output*) {
        Output* o = (Output*)data;
        if (o->announced) return;
        o->announced = true;
        if (o->owner && o->owner->onOutputAdded) o->owner->onOutputAdded(o);
    };
    static const wl_output_listener listener = {outGeometry, outMode, done, outScale, outName,
                                                outDescription};
    wl_output_add_listener(o->output, &listener, o);
    outputs.push_back(std::move(out));
    trackXdgOutput(o);
}

// ---- registry ----

void Client::globalAdd(void* data, wl_registry* reg, uint32_t name, const char* iface,
                       uint32_t version) {
    Client* c = (Client*)data;
    auto is = [&](const wl_interface& i) { return std::strcmp(iface, i.name) == 0; };
    if (is(wl_compositor_interface)) {
        if (version >= 4)
            c->compositor = (wl_compositor*)wl_registry_bind(reg, name, &wl_compositor_interface, 4);
    } else if (is(wl_shm_interface)) {
        c->shm = (wl_shm*)wl_registry_bind(reg, name, &wl_shm_interface, 1);
    } else if (is(wl_seat_interface)) {
        if (!c->seat) {
            c->seat = (wl_seat*)wl_registry_bind(reg, name, &wl_seat_interface, std::min<uint32_t>(version, 5));
            c->seatName = name;
            wl_seat_add_listener(c->seat, &kSeatListener, c);
        }
    } else if (is(zwlr_layer_shell_v1_interface)) {
        c->layerShell = (zwlr_layer_shell_v1*)wl_registry_bind(
            reg, name, &zwlr_layer_shell_v1_interface, std::min<uint32_t>(version, 4));
    } else if (is(zxdg_output_manager_v1_interface)) {
        c->outputManager = (zxdg_output_manager_v1*)wl_registry_bind(
            reg, name, &zxdg_output_manager_v1_interface, std::min<uint32_t>(version, 3));
        for (auto& o : c->outputs) c->trackXdgOutput(o.get());
    } else if (is(wp_viewporter_interface)) {
        c->viewporter = (wp_viewporter*)wl_registry_bind(reg, name, &wp_viewporter_interface, 1);
    } else if (is(wp_fractional_scale_manager_v1_interface)) {
        c->fractional = (wp_fractional_scale_manager_v1*)wl_registry_bind(
            reg, name, &wp_fractional_scale_manager_v1_interface, 1);
    } else if (is(wp_cursor_shape_manager_v1_interface)) {
        c->cursorShape = (wp_cursor_shape_manager_v1*)wl_registry_bind(
            reg, name, &wp_cursor_shape_manager_v1_interface, 1);
    } else if (is(wl_output_interface)) {
        c->bindOutput(name, version);
    }
}

void Client::globalRemove(void* data, wl_registry*, uint32_t name) {
    Client* c = (Client*)data;
    for (size_t i = 0; i < c->outputs.size(); ++i) {
        if (c->outputs[i]->name != name) continue;
        std::unique_ptr<Output> gone = std::move(c->outputs[i]);
        c->outputs.erase(c->outputs.begin() + i);
        if (c->onOutputRemoved) c->onOutputRemoved(gone.get());
        if (gone->xdg) zxdg_output_v1_destroy(gone->xdg);
        if (gone->output) dropOutput(gone->output);
        return;
    }
}

bool Client::connect(std::string& why) {
    display = wl_display_connect(nullptr);
    if (!display) { why = "cannot connect to the Wayland display"; return false; }
    registry = wl_display_get_registry(display);
    static const wl_registry_listener listener = {globalAdd, globalRemove};
    wl_registry_add_listener(registry, &listener, this);
    wl_display_roundtrip(display);  // the globals
    wl_display_roundtrip(display);  // what the outputs report
    if (!compositor || !shm) { why = "the compositor lacks wl_compositor or wl_shm"; return false; }
    return true;
}

Client::~Client() {
    if (!display) return;
    for (auto& o : outputs) {
        if (o->xdg) zxdg_output_v1_destroy(o->xdg);
        if (o->output) dropOutput(o->output);
    }
    outputs.clear();
    wl_display_disconnect(display);
}

bool Client::pump() {
    while (wl_display_prepare_read(display) != 0)
        if (wl_display_dispatch_pending(display) < 0) return false;
    if (wl_display_flush(display) < 0 && errno != EAGAIN) {
        wl_display_cancel_read(display);
        return false;
    }
    pollfd p{fd(), POLLIN, 0};
    if (poll(&p, 1, 0) > 0 && (p.revents & POLLIN)) {
        if (wl_display_read_events(display) < 0) return false;
    } else {
        wl_display_cancel_read(display);
    }
    return wl_display_dispatch_pending(display) >= 0;
}

Output* Client::outputAt(float x, float y) {
    for (auto& o : outputs) {
        int w = o->logicalW(), h = o->logicalH();
        if (x >= o->x && x < o->x + w && y >= o->y && y < o->y + h) return o.get();
    }
    return outputs.empty() ? nullptr : outputs[0].get();
}

// ---- shared memory ----

namespace {
void released(void* data, wl_buffer*) { ((ShmSurface::Buf*)data)->busy = false; }
const wl_buffer_listener kBufferListener = {released};
}  // namespace

void ShmSurface::destroy() {
    for (Buf& b : bufs_) {
        if (b.buffer) wl_buffer_destroy(b.buffer);
        b = Buf();
    }
    if (map_) munmap(map_, bytes_);
    map_ = nullptr;
    bytes_ = 0;
    w_ = h_ = 0;
}

bool ShmSurface::resize(wl_shm* shm, int w, int h) {
    if (w == w_ && h == h_ && map_) return true;
    destroy();
    if (w <= 0 || h <= 0 || w > 16384 || h > 16384) return false;
    const size_t each = (size_t)w * h * 4;
    bytes_ = each * kCount;
    int fd = memfd_create("cursor-trailblazer", MFD_CLOEXEC);
    if (fd < 0) return false;
    if (ftruncate(fd, (off_t)bytes_) != 0) { close(fd); return false; }
    map_ = mmap(nullptr, bytes_, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (map_ == MAP_FAILED) { map_ = nullptr; close(fd); return false; }
    wl_shm_pool* pool = wl_shm_create_pool(shm, fd, (int32_t)std::min<size_t>(bytes_, 0x7fffffff));
    close(fd);
    for (int i = 0; i < kCount; ++i) {
        bufs_[i].px = (uint32_t*)((char*)map_ + each * i);
        bufs_[i].buffer = wl_shm_pool_create_buffer(pool, (int32_t)(each * i), w, h, w * 4,
                                                    WL_SHM_FORMAT_ARGB8888);
        wl_buffer_add_listener(bufs_[i].buffer, &kBufferListener, &bufs_[i]);
    }
    wl_shm_pool_destroy(pool);
    w_ = w;
    h_ = h;
    return true;
}

ShmSurface::Buf* ShmSurface::acquire() {
    for (Buf& b : bufs_) {
        if (b.busy || !b.buffer) continue;
        Rect r = b.dirty.clamp(w_, h_);
        for (int y = r.y0; y < r.y1; ++y)
            std::memset(b.px + (size_t)y * w_ + r.x0, 0, (size_t)(r.x1 - r.x0) * 4);
        b.dirty = Rect();
        return &b;
    }
    return nullptr;
}

void ShmSurface::clearAll() {
    if (map_) std::memset(map_, 0, bytes_);
    for (Buf& b : bufs_) b.dirty = Rect();
}

}  // namespace wl
