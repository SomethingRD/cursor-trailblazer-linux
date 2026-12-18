// What the app window can see and change. Portable: no Windows headers.
#pragma once
#include <string>
#include <vector>
#include <cstdint>
#include "creation.h"
#include "effects.h"
#include "trail.h"

struct Model {
    trail::Settings s;
    bool dot = true;
    bool paused = false;
    bool toTray = true;    // closing the window keeps the app running in the tray
    bool startup = false;  // start with Windows

    // Workshop creations, oldest first, and which of them are in use. An empty
    // id means the built-in choice in `s`. A full creation covers both.
    std::vector<wk::Creation> creations;
    std::string colorId, styleId, fullId;
    // Cards starred as favorites, in the order they were starred: "b3" for a
    // built-in, "u" and an id for a creation.
    std::vector<std::string> favorites;
    fx::Library art;

    const wk::Creation* find(const std::string& id) const {
        if (!id.empty())
            for (const wk::Creation& c : creations)
                if (c.id == id) return &c;
        return nullptr;
    }
    fx::Look look() { return art.look(s, find(colorId), find(styleId), find(fullId)); }
};

struct Host {
    virtual ~Host() = default;
    virtual Model& model() = 0;
    virtual void apply() = 0;  // save the model and put it into effect
    virtual void toggleStartup() = 0;
    virtual void quit() = 0;
    virtual void closeWindow() = 0;
    virtual void minimizeWindow() = 0;
    virtual void toggleMaximize() = 0;

    // Files. Paths are UTF-8; an empty result means the person cancelled.
    virtual std::vector<std::string> pickImage() = 0;
    virtual std::vector<std::string> pickImport() = 0;
    virtual std::string pickSave(const std::string& name, bool pack) = 0;
    virtual long long fileSize(const std::string& path) = 0;  // -1 if unreadable
    virtual bool readFile(const std::string& path, size_t most, std::vector<uint8_t>& out) = 0;  // the first `most` bytes
    // An osu! skin (.osk) turned into a creation; `why` says what went wrong.
    virtual bool importSkin(const std::string& path, wk::Creation& out, std::string& why) = 0;
    virtual bool writeFile(const std::string& path, const std::vector<uint8_t>& data) = 0;

    // The library on disk.
    virtual bool store(const wk::Creation& c) = 0;
    virtual void erase(const std::string& id) = 0;
    virtual std::string newId() = 0;
};
