// Everything that needs D-Bus: the tray icon (StatusNotifierItem + dbusmenu) and the
// file chooser (xdg-desktop-portal). They share one GLib main loop on its own thread.
#pragma once
#include <functional>
#include <string>
#include <vector>

namespace dbus {

struct Entry {
    int id = 0;          // unique, > 0
    int parent = 0;      // 0 = top level
    std::string label;   // "_" marks a mnemonic, as in GTK
    std::string action;  // handed back to onAction when clicked; empty for submenu parents
    bool separator = false;
    bool check = false;  // shows a check mark...
    bool radio = false;  // ...or a radio mark
    bool on = false;
};

// Starts the thread. Returns false if there is no session bus.
bool start(std::function<void(const std::string& action)> onAction);
void stop();
bool running();

// Shows the tray icon (a no-op until a tray host exists; it appears when one does).
void trayShow(const std::vector<Entry>& menu, const std::vector<unsigned char>& argbIcon, int iconSize);
void trayUpdate(const std::vector<Entry>& menu, const std::vector<unsigned char>& argbIcon, int iconSize);
void trayHide();
bool trayRegistered();

struct Filter {
    std::string name;                   // "Pictures (PNG, JPG)"
    std::vector<std::string> patterns;  // "*.png"; case variants are added for you
};
struct FileRequest {
    std::string title;
    std::vector<Filter> filters;
    bool multiple = false;
    bool save = false;
    std::string name;  // suggested file name when saving
};

// Opens a file dialog (the xdg-desktop-portal one, or zenity / kdialog without a portal).
// done gets the chosen paths, or none if cancelled. It may run on any thread.
void chooseFiles(const FileRequest& request, std::function<void(const std::vector<std::string>&)> done);

}  // namespace dbus
