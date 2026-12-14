// Tests of the folder's registry, against a stand-in for VISE's phone calls.
#include "registry.hpp"

#include <cstdio>
#include <string>
#include <vector>

namespace {

int passed = 0, failed = 0;
void check(bool ok, const char* what)
{
    if (ok) {
        ++passed;
    } else {
        ++failed;
        std::printf("FAIL: %s\n", what);
    }
}

// VISE as the stand-in: ids from 0x4C415001, tiles kept, launches by id.
struct Vise {
    uint32_t next = 0x4C415001u;
    std::vector<uint32_t> tiles;
    std::vector<uint32_t> removed;
    std::vector<uint32_t> launches;
    bool closed = false; // the phone's home is closed: UNAVAILABLE with the id
};
Vise v;

int32_t add(void*, const char*, const char*, uint64_t, uint32_t* out)
{
    *out = v.next++;
    v.tiles.push_back(*out);
    return v.closed ? folder::kUnavailable : folder::kOk;
}
int32_t remove(void*, uint32_t id)
{
    for (std::size_t i = 0; i < v.tiles.size(); ++i)
        if (v.tiles[i] == id) {
            v.tiles.erase(v.tiles.begin() + static_cast<std::ptrdiff_t>(i));
            v.removed.push_back(id);
            return folder::kOk;
        }
    return folder::kNotFound;
}
int32_t poll(void*, uint32_t id, uint32_t* out)
{
    *out = 0;
    for (std::size_t i = 0; i < v.launches.size(); ++i)
        if (v.launches[i] == id) {
            v.launches.erase(v.launches.begin() + static_cast<std::ptrdiff_t>(i));
            *out = id;
        }
    return folder::kOk;
}

folder::Real real()
{
    folder::Real r;
    r.add = &add;
    r.remove = &remove;
    r.poll = &poll;
    return r;
}

bool has(const std::string& s, const char* part)
{
    return s.find(part) != std::string::npos;
}

} // namespace

int main()
{
    {
        // the folder first, then two apps: only the folder's tile is on the phone
        v = Vise{};
        v.closed = true;
        folder::Registry reg(real());
        uint32_t fid = 0, a = 0, b = 0;
        check(reg.add(folder::kFolderName, "Apps", 0x11, &fid) == folder::kUnavailable && fid == 0x4C415001u,
              "the folder's own app_add goes on to VISE (its answer and id unchanged)");
        check(reg.add("vise_trailer", "Trailer Hoes", 0x22, &a) == folder::kOk && a == folder::kFirstId,
              "an app gets an id of the folder's");
        check(reg.add("vise_stance", "Stance", 0x33, &b) == folder::kOk && b == folder::kFirstId + 1, "and a second one");
        check(v.tiles.size() == 1, "on the phone: only the folder's tile");
        uint32_t again = 0;
        check(reg.add("vise_trailer", "Trailer Hoes", 0x22, &again) == folder::kOk && again == a,
              "the same app again: the same id (VISE keeps a tile by name too)");
        reg.picture(0x22, "vise_trailer_icon");
        const auto j = reg.json();
        check(has(j, "\"folder\":true") && has(j, "\"label\":\"Trailer Hoes\"") && has(j, "\"label\":\"Stance\"") &&
                  has(j, "\"picture\":\"vise_trailer_icon\"") && has(j, "\"icon\":\"0x0000000000000022\""),
              "the list for the folder script: both apps, the icon's key and picture name");
        uint32_t opened = 7;
        check(reg.poll(a, &opened) == folder::kOk && opened == 0, "not chosen: app_poll answers 0");
        check(reg.open(a) && reg.poll(a, &opened) == folder::kOk && opened == a, "chosen in the folder: its app_poll reports it");
        check(reg.poll(a, &opened) == folder::kOk && opened == 0, "once");
        v.launches.push_back(fid);
        check(reg.poll(fid, &opened) == folder::kOk && opened == fid, "the folder's own tile: VISE's launches");
        check(reg.lock(b, true) && has(reg.json(), "\"locked\":true"), "a lock of a kept app is noted for the folder");
        check(reg.remove(b) == folder::kOk && !has(reg.json(), "Stance") && v.removed.empty(),
              "app_remove of a kept app: gone from the folder, nothing asked of VISE");
        check(!reg.open(12345), "an unknown id cannot be opened");
        uint32_t x = 0;
        check(reg.poll(12345, &x) == folder::kOk, "an unknown id is VISE's");
    }
    {
        // the apps first, then the folder: their tiles go off the phone and into the folder
        v = Vise{};
        folder::Registry reg(real());
        uint32_t a = 0, fid = 0;
        check(reg.add("vise_trailer", "Trailer Hoes", 0x22, &a) == folder::kOk && a == 0x4C415001u,
              "no folder yet: the app gets VISE's tile, as without the plugin");
        check(!has(reg.json(), "Trailer"), "(not listed while it has its own tile)");
        v.launches.push_back(a);
        uint32_t opened = 0;
        check(reg.poll(a, &opened) == folder::kOk && opened == a, "its own tile's launches come from VISE");
        reg.add(folder::kFolderName, "Apps", 0x11, &fid);
        check(v.tiles.size() == 1 && v.tiles[0] == fid && v.removed.size() == 1 && v.removed[0] == a,
              "the folder comes: the app's tile is taken off the phone");
        check(has(reg.json(), "\"label\":\"Trailer Hoes\""), "and it is in the folder, with the id it has");
        check(reg.open(a) && reg.poll(a, &opened) == folder::kOk && opened == a, "chosen there: its app_poll reports it");
        check(reg.remove(fid) == folder::kOk && !reg.has_folder(), "the folder's tile removed: no folder");
        uint32_t b = 0;
        reg.add("vise_stance", "Stance", 0x33, &b);
        check(b == 0x4C415003u, "then new apps get their own tiles again");
    }
    {
        // a refused app (no icon key, say) is not kept
        v = Vise{};
        folder::Registry reg(real());
        struct Refuse {
            static int32_t add(void*, const char*, const char*, uint64_t, uint32_t* out)
            {
                *out = 0;
                return 1; // VISE_ERR_INVALID_ARG
            }
        };
        folder::Real r = real();
        r.add = &Refuse::add;
        folder::Registry reg2(r);
        uint32_t id = 9;
        check(reg2.add("bad", "Bad", 0, &id) == 1 && id == 0 && reg2.apps().empty(), "VISE refuses an app: not kept");
        check(folder::Registry(real()).json() == "{\"folder\":false,\"apps\":[]}", "an empty list");
        (void)reg;
    }
    std::printf("folder: %d passed, %d failed\n", passed, failed);
    return failed == 0 ? 0 : 1;
}
