#include "dbus.h"
#include <gio/gio.h>
#include <unistd.h>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include "common.h"

namespace dbus {
namespace {

const char* kItemXml =
    "<node><interface name='org.kde.StatusNotifierItem'>"
    "<method name='Activate'><arg type='i' direction='in'/><arg type='i' direction='in'/></method>"
    "<method name='SecondaryActivate'><arg type='i' direction='in'/><arg type='i' direction='in'/></method>"
    "<method name='ContextMenu'><arg type='i' direction='in'/><arg type='i' direction='in'/></method>"
    "<method name='Scroll'><arg type='i' direction='in'/><arg type='s' direction='in'/></method>"
    "<property name='Category' type='s' access='read'/><property name='Id' type='s' access='read'/>"
    "<property name='Title' type='s' access='read'/><property name='Status' type='s' access='read'/>"
    "<property name='WindowId' type='i' access='read'/><property name='IconName' type='s' access='read'/>"
    "<property name='IconPixmap' type='a(iiay)' access='read'/>"
    "<property name='ItemIsMenu' type='b' access='read'/><property name='Menu' type='o' access='read'/>"
    "<signal name='NewIcon'/><signal name='NewStatus'><arg type='s'/></signal>"
    "</interface></node>";

const char* kMenuXml =
    "<node><interface name='com.canonical.dbusmenu'>"
    "<method name='GetLayout'><arg type='i' direction='in'/><arg type='i' direction='in'/>"
    "<arg type='as' direction='in'/><arg type='u' direction='out'/><arg type='(ia{sv}av)' direction='out'/></method>"
    "<method name='GetGroupProperties'><arg type='ai' direction='in'/><arg type='as' direction='in'/>"
    "<arg type='a(ia{sv})' direction='out'/></method>"
    "<method name='GetProperty'><arg type='i' direction='in'/><arg type='s' direction='in'/><arg type='v' direction='out'/></method>"
    "<method name='Event'><arg type='i' direction='in'/><arg type='s' direction='in'/><arg type='v' direction='in'/>"
    "<arg type='u' direction='in'/></method>"
    "<method name='EventGroup'><arg type='a(isvu)' direction='in'/><arg type='ai' direction='out'/></method>"
    "<method name='AboutToShow'><arg type='i' direction='in'/><arg type='b' direction='out'/></method>"
    "<method name='AboutToShowGroup'><arg type='ai' direction='in'/><arg type='ai' direction='out'/><arg type='ai' direction='out'/></method>"
    "<property name='Version' type='u' access='read'/><property name='TextDirection' type='s' access='read'/>"
    "<property name='Status' type='s' access='read'/><property name='IconThemePath' type='as' access='read'/>"
    "<signal name='LayoutUpdated'><arg type='u'/><arg type='i'/></signal>"
    "<signal name='ItemsPropertiesUpdated'><arg type='a(ia{sv})'/><arg type='a(ias)'/></signal>"
    "</interface></node>";

std::mutex gMu;  // guards the menu and icon, which are set from other threads
std::vector<Entry> gMenu;
std::vector<unsigned char> gIcon;
int gIconSize = 0;
unsigned gRevision = 1;
bool gWanted = false;  // trayShow() was called

std::function<void(const std::string&)> gOnAction;
GMainLoop* gLoop = nullptr;
GDBusConnection* gConn = nullptr;
std::thread gThread;
bool gRunning = false;
guint gItemReg = 0, gMenuReg = 0, gWatchId = 0;
bool gRegistered = false;
std::string gService;

const Entry* find(int id) {
    for (const Entry& e : gMenu)
        if (e.id == id) return &e;
    return nullptr;
}

GVariant* propsOf(const Entry& e) {
    GVariantBuilder b;
    g_variant_builder_init(&b, G_VARIANT_TYPE("a{sv}"));
    if (e.separator) {
        g_variant_builder_add(&b, "{sv}", "type", g_variant_new_string("separator"));
    } else {
        g_variant_builder_add(&b, "{sv}", "label", g_variant_new_string(e.label.c_str()));
        g_variant_builder_add(&b, "{sv}", "enabled", g_variant_new_boolean(TRUE));
        if (e.check || e.radio) {
            g_variant_builder_add(&b, "{sv}", "toggle-type", g_variant_new_string(e.radio ? "radio" : "checkmark"));
            g_variant_builder_add(&b, "{sv}", "toggle-state", g_variant_new_int32(e.on ? 1 : 0));
        }
        bool hasChild = false;
        for (const Entry& c : gMenu) hasChild |= c.parent == e.id;
        if (hasChild) g_variant_builder_add(&b, "{sv}", "children-display", g_variant_new_string("submenu"));
    }
    return g_variant_builder_end(&b);
}

GVariant* layout(int id, int depth) {
    GVariantBuilder kids;
    g_variant_builder_init(&kids, G_VARIANT_TYPE("av"));
    if (depth != 0)
        for (const Entry& c : gMenu)
            if (c.parent == id) g_variant_builder_add(&kids, "v", layout(c.id, depth - 1));
    GVariant* props;
    if (id == 0) {
        GVariantBuilder b;
        g_variant_builder_init(&b, G_VARIANT_TYPE("a{sv}"));
        g_variant_builder_add(&b, "{sv}", "children-display", g_variant_new_string("submenu"));
        props = g_variant_builder_end(&b);
    } else {
        const Entry* e = find(id);
        Entry none;
        props = propsOf(e ? *e : none);
    }
    return g_variant_new("(i@a{sv}av)", id, props, &kids);
}

void menuCall(GDBusConnection*, const char*, const char*, const char*, const char* method, GVariant* params,
              GDBusMethodInvocation* inv, gpointer) {
    std::lock_guard<std::mutex> lock(gMu);
    const std::string m = method;
    if (m == "GetLayout") {
        gint32 parent, depth;
        g_variant_get(params, "(ii@as)", &parent, &depth, nullptr);
        g_dbus_method_invocation_return_value(inv, g_variant_new("(u@(ia{sv}av))", gRevision, layout(parent, depth)));
    } else if (m == "GetGroupProperties") {
        GVariantBuilder out;
        g_variant_builder_init(&out, G_VARIANT_TYPE("a(ia{sv})"));
        GVariant* ids;
        g_variant_get(params, "(@ais)", &ids, nullptr);
        GVariantIter it;
        g_variant_iter_init(&it, ids);
        gint32 id;
        while (g_variant_iter_next(&it, "i", &id))
            if (const Entry* e = find(id)) g_variant_builder_add(&out, "(i@a{sv})", id, propsOf(*e));
        g_variant_unref(ids);
        g_dbus_method_invocation_return_value(inv, g_variant_new("(a(ia{sv}))", &out));
    } else if (m == "GetProperty") {
        g_dbus_method_invocation_return_error(inv, G_DBUS_ERROR, G_DBUS_ERROR_NOT_SUPPORTED, "use GetLayout");
    } else if (m == "Event") {
        gint32 id;
        const char* type;
        g_variant_get(params, "(i&sv@u)", &id, &type, nullptr, nullptr);
        if (std::strcmp(type, "clicked") == 0)
            if (const Entry* e = find(id))
                if (!e->action.empty() && gOnAction) gOnAction(e->action);
        g_dbus_method_invocation_return_value(inv, nullptr);
    } else if (m == "EventGroup") {
        GVariantBuilder none;
        g_variant_builder_init(&none, G_VARIANT_TYPE("ai"));
        g_dbus_method_invocation_return_value(inv, g_variant_new("(ai)", &none));
    } else if (m == "AboutToShow") {
        g_dbus_method_invocation_return_value(inv, g_variant_new("(b)", FALSE));
    } else if (m == "AboutToShowGroup") {
        GVariantBuilder a, b;
        g_variant_builder_init(&a, G_VARIANT_TYPE("ai"));
        g_variant_builder_init(&b, G_VARIANT_TYPE("ai"));
        g_dbus_method_invocation_return_value(inv, g_variant_new("(aiai)", &a, &b));
    } else {
        g_dbus_method_invocation_return_error(inv, G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_METHOD, "unknown");
    }
}

GVariant* menuGet(GDBusConnection*, const char*, const char*, const char*, const char* prop, GError**, gpointer) {
    const std::string p = prop;
    if (p == "Version") return g_variant_new_uint32(3);
    if (p == "TextDirection") return g_variant_new_string("ltr");
    if (p == "Status") return g_variant_new_string("normal");
    if (p == "IconThemePath") {
        const char* none[] = {nullptr};
        return g_variant_new_strv(none, 0);
    }
    return nullptr;
}

void itemCall(GDBusConnection*, const char*, const char*, const char*, const char* method, GVariant*,
              GDBusMethodInvocation* inv, gpointer) {
    const std::string m = method;
    if (m == "Activate" && gOnAction) gOnAction("open");
    else if (m == "SecondaryActivate" && gOnAction) gOnAction("toggle-pause");
    g_dbus_method_invocation_return_value(inv, nullptr);  // ContextMenu: the host draws the menu itself
}

GVariant* itemGet(GDBusConnection*, const char*, const char*, const char*, const char* prop, GError**, gpointer) {
    const std::string p = prop;
    if (p == "Category") return g_variant_new_string("ApplicationStatus");
    if (p == "Id") return g_variant_new_string("cursor-trailblazer");
    if (p == "Title") return g_variant_new_string("Cursor Trailblazer");
    if (p == "Status") return g_variant_new_string("Active");
    if (p == "WindowId") return g_variant_new_int32(0);
    if (p == "IconName") return g_variant_new_string("");
    if (p == "ItemIsMenu") return g_variant_new_boolean(FALSE);
    if (p == "Menu") return g_variant_new_object_path("/MenuBar");
    if (p == "IconPixmap") {
        std::lock_guard<std::mutex> lock(gMu);
        GVariantBuilder arr;
        g_variant_builder_init(&arr, G_VARIANT_TYPE("a(iiay)"));
        if (gIconSize > 0)
            g_variant_builder_add(&arr, "(ii@ay)", gIconSize, gIconSize,
                                  g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE, gIcon.data(), gIcon.size(), 1));
        return g_variant_builder_end(&arr);
    }
    return nullptr;
}

const GDBusInterfaceVTable kMenuVt = {menuCall, menuGet, nullptr, {}};
const GDBusInterfaceVTable kItemVt = {itemCall, itemGet, nullptr, {}};

void registerWithWatcher() {
    if (!gConn || !gWanted || gRegistered) return;
    g_dbus_connection_call(gConn, "org.kde.StatusNotifierWatcher", "/StatusNotifierWatcher",
                           "org.kde.StatusNotifierWatcher", "RegisterStatusNotifierItem",
                           g_variant_new("(s)", gService.c_str()), nullptr, G_DBUS_CALL_FLAGS_NONE, 3000, nullptr,
                           [](GObject* src, GAsyncResult* res, gpointer) {
                               GError* err = nullptr;
                               GVariant* v = g_dbus_connection_call_finish(G_DBUS_CONNECTION(src), res, &err);
                               if (v) { g_variant_unref(v); gRegistered = true; }
                               if (err) g_error_free(err);
                           },
                           nullptr);
}

void watcherAppeared(GDBusConnection*, const gchar*, const gchar*, gpointer) { gRegistered = false; registerWithWatcher(); }
void watcherVanished(GDBusConnection*, const gchar*, gpointer) { gRegistered = false; }

gboolean doShow(gpointer) {
    if (!gConn) return FALSE;
    if (!gItemReg) {
        GError* err = nullptr;
        GDBusNodeInfo* item = g_dbus_node_info_new_for_xml(kItemXml, nullptr);
        GDBusNodeInfo* menu = g_dbus_node_info_new_for_xml(kMenuXml, nullptr);
        gItemReg = g_dbus_connection_register_object(gConn, "/StatusNotifierItem", item->interfaces[0], &kItemVt,
                                                     nullptr, nullptr, &err);
        if (err) { g_error_free(err); err = nullptr; }
        gMenuReg = g_dbus_connection_register_object(gConn, "/MenuBar", menu->interfaces[0], &kMenuVt, nullptr,
                                                     nullptr, &err);
        if (err) g_error_free(err);
        g_dbus_node_info_unref(item);
        g_dbus_node_info_unref(menu);
        gService = g_dbus_connection_get_unique_name(gConn);
        gWatchId = g_bus_watch_name_on_connection(gConn, "org.kde.StatusNotifierWatcher", G_BUS_NAME_WATCHER_FLAGS_NONE,
                                                  watcherAppeared, watcherVanished, nullptr, nullptr);
    }
    return FALSE;
}

gboolean doUpdate(gpointer) {
    if (!gConn || !gMenuReg) return FALSE;
    unsigned rev;
    {
        std::lock_guard<std::mutex> lock(gMu);
        rev = gRevision;
    }
    g_dbus_connection_emit_signal(gConn, nullptr, "/MenuBar", "com.canonical.dbusmenu", "LayoutUpdated",
                                  g_variant_new("(ui)", rev, 0), nullptr);
    g_dbus_connection_emit_signal(gConn, nullptr, "/StatusNotifierItem", "org.kde.StatusNotifierItem", "NewIcon",
                                  nullptr, nullptr);
    return FALSE;
}

gboolean doHide(gpointer) {
    if (gWatchId) g_bus_unwatch_name(gWatchId);
    gWatchId = 0;
    if (gConn) {
        if (gItemReg) g_dbus_connection_unregister_object(gConn, gItemReg);
        if (gMenuReg) g_dbus_connection_unregister_object(gConn, gMenuReg);
    }
    gItemReg = gMenuReg = 0;
    gRegistered = false;
    return FALSE;
}

// ---------------- file chooser ----------------

using Paths = std::vector<std::string>;
using Done = std::function<void(const Paths&)>;

struct Chooser {
    Done done;
    guint sub = 0;
};

std::string pathFromUri(const char* uri) {
    char* p = g_filename_from_uri(uri, nullptr, nullptr);
    std::string s = p ? p : "";
    g_free(p);
    return s;
}

std::string quoted(const std::string& s) {
    std::string out = "'";
    for (char c : s) {
        if (c == '\'') out += "'\\''";
        else out += c;
    }
    return out + "'";
}

std::string upper(std::string s) {
    for (char& c : s) c = (char)g_ascii_toupper(c);
    return s;
}

// zenity / kdialog, for sessions without a portal.
void fallbackChooser(const FileRequest& req, Done done) {
    std::thread([req, done] {
        std::string out;
        std::string zen = "zenity --file-selection --title=" + quoted(req.title);
        std::string kde = "kdialog --title " + quoted(req.title);
        std::string zenFilter, kdeFilter;
        for (const Filter& f : req.filters) {
            std::string pats;
            for (const std::string& p : f.patterns) pats += (pats.empty() ? "" : " ") + p;
            zenFilter += " --file-filter=" + quoted(f.name + " | " + pats);
            if (kdeFilter.empty()) kdeFilter = pats + "|" + f.name;
        }
        if (req.save) {
            zen += " --save --confirm-overwrite --filename=" + quoted(req.name) + zenFilter;
            kde += " --getsavefilename " + quoted(app::env("HOME") + "/" + req.name) + " " + quoted(kdeFilter);
        } else {
            zen += std::string(req.multiple ? " --multiple --separator='\n'" : "") + zenFilter;
            kde += std::string(" --getopenfilename ") + (req.multiple ? "--multiple --separate-output " : "") +
                   quoted(app::env("HOME")) + " " + quoted(kdeFilter);
        }
        bool ran = false;
        for (const std::string& cmd : {zen, kde}) {
            const char* bin = cmd[0] == 'z' ? "zenity" : "kdialog";
            if (system(("command -v " + std::string(bin) + " >/dev/null 2>&1").c_str()) != 0) continue;
            ran = true;
            if (FILE* f = popen((cmd + " 2>/dev/null").c_str(), "r")) {
                char buf[4096];
                while (fgets(buf, sizeof buf, f)) out += buf;
                pclose(f);
            }
            break;
        }
        if (!ran)
            std::fprintf(stderr, "cursor-trailblazer: no file dialog available "
                                 "(install xdg-desktop-portal-gtk, zenity or kdialog)\n");
        Paths paths;
        for (size_t at = 0; at < out.size();) {
            size_t end = out.find('\n', at);
            if (end == std::string::npos) end = out.size();
            if (end > at) paths.push_back(out.substr(at, end - at));
            at = end + 1;
        }
        done(paths);
    }).detach();
}

void portalChooser(const FileRequest& req, Done done) {
    GVariantBuilder opts;
    g_variant_builder_init(&opts, G_VARIANT_TYPE("a{sv}"));
    // Subscribe to the reply before asking, using the handle path the portal will pick.
    std::string sender = g_dbus_connection_get_unique_name(gConn);
    for (char& c : sender) if (c == '.') c = '_';
    std::string token = "ct" + std::to_string((long)getpid()) + "x" + std::to_string((long)(app::now() * 1000));
    std::string handle = "/org/freedesktop/portal/desktop/request/" + sender.substr(1) + "/" + token;
    g_variant_builder_add(&opts, "{sv}", "handle_token", g_variant_new_string(token.c_str()));
    if (!req.save && req.multiple) g_variant_builder_add(&opts, "{sv}", "multiple", g_variant_new_boolean(TRUE));
    if (req.save && !req.name.empty())
        g_variant_builder_add(&opts, "{sv}", "current_name", g_variant_new_string(req.name.c_str()));
    if (!req.filters.empty()) {
        GVariantBuilder filters;
        g_variant_builder_init(&filters, G_VARIANT_TYPE("a(sa(us))"));
        for (const Filter& f : req.filters) {
            GVariantBuilder pats;
            g_variant_builder_init(&pats, G_VARIANT_TYPE("a(us)"));
            for (const std::string& p : f.patterns) {
                g_variant_builder_add(&pats, "(us)", 0u, p.c_str());
                if (upper(p) != p) g_variant_builder_add(&pats, "(us)", 0u, upper(p).c_str());
            }
            g_variant_builder_add(&filters, "(sa(us))", f.name.c_str(), &pats);
        }
        g_variant_builder_add(&opts, "{sv}", "filters", g_variant_builder_end(&filters));
    }
    auto* ch = new Chooser{done, 0};
    ch->sub = g_dbus_connection_signal_subscribe(
        gConn, "org.freedesktop.portal.Desktop", "org.freedesktop.portal.Request", "Response", handle.c_str(),
        nullptr, G_DBUS_SIGNAL_FLAGS_NONE,
        [](GDBusConnection* c, const gchar*, const gchar*, const gchar*, const gchar*, GVariant* params, gpointer data) {
            auto* ch = (Chooser*)data;
            guint32 code;
            GVariant* results;
            g_variant_get(params, "(u@a{sv})", &code, &results);
            Paths paths;
            if (code == 0) {
                GVariant* uris = g_variant_lookup_value(results, "uris", G_VARIANT_TYPE("as"));
                if (uris) {
                    gsize n = 0;
                    const gchar** list = g_variant_get_strv(uris, &n);
                    for (gsize i = 0; i < n && i < 100; ++i) {
                        std::string p = pathFromUri(list[i]);
                        if (!p.empty()) paths.push_back(p);
                    }
                    g_free(list);
                    g_variant_unref(uris);
                }
            }
            g_variant_unref(results);
            g_dbus_connection_signal_unsubscribe(c, ch->sub);
            auto done = ch->done;
            delete ch;
            done(paths);
        },
        ch, nullptr);
    struct Ctx { Chooser* ch; FileRequest req; };
    auto* ctx = new Ctx{ch, req};
    g_dbus_connection_call(
        gConn, "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", "org.freedesktop.portal.FileChooser",
        req.save ? "SaveFile" : "OpenFile", g_variant_new("(ss@a{sv})", "", req.title.c_str(), g_variant_builder_end(&opts)),
        nullptr, G_DBUS_CALL_FLAGS_NONE, 5000, nullptr,
        [](GObject* src, GAsyncResult* res, gpointer data) {
            auto* ctx = (Ctx*)data;
            GError* err = nullptr;
            GVariant* v = g_dbus_connection_call_finish(G_DBUS_CONNECTION(src), res, &err);
            if (v) {  // the Response signal finishes it
                g_variant_unref(v);
                delete ctx;
                return;
            }
            if (err) g_error_free(err);
            g_dbus_connection_signal_unsubscribe(G_DBUS_CONNECTION(src), ctx->ch->sub);
            auto done = ctx->ch->done;
            delete ctx->ch;
            fallbackChooser(ctx->req, done);
            delete ctx;
        },
        ctx);
}

struct ChooseReq {
    FileRequest req;
    Done done;
};

}  // namespace

bool start(std::function<void(const std::string&)> onAction) {
    if (gRunning) return true;
    gOnAction = std::move(onAction);
    GError* err = nullptr;
    gConn = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &err);
    if (!gConn) {
        if (err) g_error_free(err);
        return false;
    }
    gLoop = g_main_loop_new(nullptr, FALSE);
    gRunning = true;
    gThread = std::thread([] { g_main_loop_run(gLoop); });
    return true;
}

void stop() {
    if (!gRunning) return;
    g_main_context_invoke(nullptr, [](gpointer) -> gboolean { doHide(nullptr); g_main_loop_quit(gLoop); return FALSE; }, nullptr);
    gThread.join();
    g_main_loop_unref(gLoop);
    g_object_unref(gConn);
    gLoop = nullptr;
    gConn = nullptr;
    gRunning = false;
}

bool running() { return gRunning; }

void trayShow(const std::vector<Entry>& menu, const std::vector<unsigned char>& argb, int size) {
    if (!gRunning) return;
    {
        std::lock_guard<std::mutex> lock(gMu);
        gMenu = menu;
        gIcon = argb;
        gIconSize = size;
        ++gRevision;
        gWanted = true;
    }
    g_main_context_invoke(nullptr, doShow, nullptr);
}

void trayUpdate(const std::vector<Entry>& menu, const std::vector<unsigned char>& argb, int size) {
    if (!gRunning) return;
    {
        std::lock_guard<std::mutex> lock(gMu);
        gMenu = menu;
        gIcon = argb;
        gIconSize = size;
        ++gRevision;
    }
    g_main_context_invoke(nullptr, doUpdate, nullptr);
}

void trayHide() {
    if (!gRunning) return;
    gWanted = false;
    g_main_context_invoke(nullptr, doHide, nullptr);
}

bool trayRegistered() { return gRegistered; }

void chooseFiles(const FileRequest& request, std::function<void(const std::vector<std::string>&)> done) {
    if (!gRunning) {
        fallbackChooser(request, std::move(done));
        return;
    }
    auto* req = new ChooseReq{request, std::move(done)};
    g_main_context_invoke(nullptr, [](gpointer p) -> gboolean {
        auto* r = (ChooseReq*)p;
        portalChooser(r->req, r->done);
        delete r;
        return FALSE;
    }, req);
}

}  // namespace dbus
