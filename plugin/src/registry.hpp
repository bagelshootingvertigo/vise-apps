// registry.hpp: the apps of the phone folder (no Windows, no VISE host: tested on its own).
//
// The game's phone has 16 places and its own apps take 15, so only one mod icon fits. Every
// script's vise.gameui.phone.app_add goes through here. The folder's own icon (its name is
// kFolderName) goes on to VISE; every other app is kept here instead and gets an id of its own.
// The folder script lists the kept apps and opens one; that app's next app_poll then reports its
// icon as chosen, exactly as if its own tile on the phone had been chosen. The apps are not changed.
//
// Before the folder has said it is there, apps go on to VISE as before (so without the folder
// script nothing changes); when it comes, the tiles they got are taken off the phone and kept here.
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace folder {

constexpr const char* kFolderName = "vise_phone_folder";
constexpr uint32_t kFirstId = 0x46440001u; // "FD", far from VISE's own ids (0x4C415001 ...)

// VISE's own calls, as the registry needs them (status 0 is VISE_OK).
struct Real {
    void* user = nullptr;
    int32_t (*add)(void* user, const char* name, const char* label, uint64_t icon, uint32_t* out_id) = nullptr;
    int32_t (*remove)(void* user, uint32_t id) = nullptr;
    int32_t (*poll)(void* user, uint32_t id, uint32_t* out_opened) = nullptr;
};

constexpr int32_t kOk = 0;
constexpr int32_t kUnavailable = 7; // VISE_ERR_UNAVAILABLE
constexpr int32_t kNotFound = 6;    // VISE_ERR_NOT_FOUND

struct App {
    uint32_t id = 0;
    std::string name;
    std::string label;
    uint64_t icon = 0;
    bool on_phone = false; // went on to VISE before the folder came (a tile of its own)
    bool locked = false;
    uint32_t launches = 0;
};

struct Picture {
    uint64_t key = 0;
    std::string name;
};

class Registry {
public:
    explicit Registry(Real real) : real_(real) {}

    // app_add of any script.
    int32_t add(const char* name, const char* label, uint64_t icon, uint32_t* out_id)
    {
        const std::string n = name ? name : "";
        const std::string l = label ? label : "";
        if (n == kFolderName) {
            const int32_t s = real_.add(real_.user, name, label, icon, out_id);
            if (out_id && *out_id != 0 && (s == kOk || s == kUnavailable)) {
                folder_id_ = *out_id;
                take_over();
            }
            return s;
        }
        App* a = find_name(n);
        if (a == nullptr) {
            apps_.push_back(App{});
            a = &apps_.back();
            a->name = n;
        }
        a->label = l.empty() ? n : l;
        a->icon = icon;
        if (folder_id_ == 0) {
            uint32_t id = 0;
            const int32_t s = real_.add(real_.user, name, label, icon, &id);
            if (id != 0 && (s == kOk || s == kUnavailable)) {
                a->id = id;
                a->on_phone = true;
            } else {
                apps_.erase(apps_.begin() + (a - apps_.data()));
            }
            if (out_id)
                *out_id = id;
            changed_ = true;
            return s;
        }
        if (a->id == 0)
            a->id = next_id_++;
        if (out_id)
            *out_id = a->id;
        changed_ = true;
        return kOk;
    }

    int32_t remove(uint32_t id)
    {
        if (id != 0 && id == folder_id_) {
            folder_id_ = 0;
            return real_.remove(real_.user, id);
        }
        for (std::size_t i = 0; i < apps_.size(); ++i) {
            if (apps_[i].id == id) {
                const bool on_phone = apps_[i].on_phone;
                apps_.erase(apps_.begin() + static_cast<std::ptrdiff_t>(i));
                changed_ = true;
                return on_phone ? real_.remove(real_.user, id) : kOk;
            }
        }
        return real_.remove(real_.user, id);
    }

    int32_t poll(uint32_t id, uint32_t* out_opened)
    {
        App* a = find_id(id);
        if (a == nullptr || a->on_phone)
            return real_.poll(real_.user, id, out_opened);
        if (out_opened)
            *out_opened = 0;
        if (a->launches > 0) {
            --a->launches;
            if (out_opened)
                *out_opened = id;
        }
        return kOk;
    }

    // app_lock of an app kept here: noted for the folder (VISE's lock is for tiles on the phone).
    bool lock(uint32_t id, bool locked)
    {
        App* a = find_id(id);
        if (a == nullptr || a->on_phone)
            return false;
        a->locked = locked;
        changed_ = true;
        return true;
    }

    // The folder chose an app: its next app_poll reports it chosen.
    bool open(uint32_t id)
    {
        App* a = find_id(id);
        if (a == nullptr || a->on_phone)
            return false;
        a->launches = 1;
        return true;
    }

    // picture_load of any script: the picture's name, for the folder to draw its icon.
    void picture(uint64_t key, const std::string& name)
    {
        for (auto& p : pictures_) {
            if (p.key == key) {
                p.name = name;
                return;
            }
        }
        pictures_.push_back(Picture{key, name});
        changed_ = true;
    }

    std::string picture_name(uint64_t key) const
    {
        for (const auto& p : pictures_)
            if (p.key == key)
                return p.name;
        return {};
    }

    // { "folder": true, "apps": [ { "id", "name", "label", "icon", "picture", "locked" }, ... ] }
    std::string json() const
    {
        std::string s = "{\"folder\":";
        s += folder_id_ != 0 ? "true" : "false";
        s += ",\"apps\":[";
        bool first = true;
        for (const auto& a : apps_) {
            if (a.on_phone)
                continue;
            if (!first)
                s += ",";
            first = false;
            char icon[24];
            std::snprintf(icon, sizeof(icon), "0x%016llX", static_cast<unsigned long long>(a.icon));
            s += "{\"id\":" + std::to_string(a.id) + ",\"name\":" + quote(a.name) + ",\"label\":" + quote(a.label) +
                 ",\"icon\":\"" + icon + "\",\"picture\":" + quote(picture_name(a.icon)) +
                 ",\"locked\":" + (a.locked ? "true" : "false") + "}";
        }
        s += "]}";
        return s;
    }

    bool take_changed()
    {
        const bool c = changed_;
        changed_ = false;
        return c;
    }

    bool has_folder() const { return folder_id_ != 0; }
    const std::vector<App>& apps() const { return apps_; }

private:
    // The folder came: the tiles apps got before go off the phone and into the folder.
    void take_over()
    {
        for (auto& a : apps_) {
            if (a.on_phone) {
                (void)real_.remove(real_.user, a.id);
                a.on_phone = false;
            }
        }
        changed_ = true;
    }

    App* find_name(const std::string& n)
    {
        for (auto& a : apps_)
            if (a.name == n)
                return &a;
        return nullptr;
    }

    App* find_id(uint32_t id)
    {
        if (id == 0)
            return nullptr;
        for (auto& a : apps_)
            if (a.id == id)
                return &a;
        return nullptr;
    }

    static std::string quote(const std::string& t)
    {
        std::string s = "\"";
        for (const unsigned char c : t) {
            if (c == '"' || c == '\\') {
                s += '\\';
                s += static_cast<char>(c);
            } else if (c < 0x20) {
                char u[8];
                std::snprintf(u, sizeof(u), "\\u%04x", c);
                s += u;
            } else {
                s += static_cast<char>(c);
            }
        }
        return s + "\"";
    }

    Real real_;
    std::vector<App> apps_;
    std::vector<Picture> pictures_;
    uint32_t folder_id_ = 0;
    uint32_t next_id_ = kFirstId;
    bool changed_ = false;
};

} // namespace folder
