// vise-phone-folder 0.1.7: one folder on the phone for every mod app (see registry.hpp).
//
// How it gets between the scripts and VISE: after loading every plugin, VISE hands its game UI
// table (vise_gameui_api_v1) to vise-luau.asi by calling that plugin's export
// vise_luau_set_gameui_bridge, which it looks up with GetProcAddress. VISE loads plugins in name
// order, so this one (vise-phone-folder) loads after vise-luau and, at its start, points that export
// at a function of its own. VISE then calls ours: it copies the table, puts its own app_add,
// app_remove, app_poll, app_lock and picture_load in the copy (each hands on to VISE's), and gives
// the copy to vise-luau. Nothing of VISE's code is changed; the scripts see the same functions.
//
// It does so for the table it knows (VISE 0.5.0) and for any later one that only adds functions at its
// end (VISE 0.6.0 added four for the map): version 1, at least 0.5.0's size, the whole table copied. For
// any other it hands VISE's own table on untouched and the apps keep their own tiles, as without it.
//
// The folder script (scripts/vise_phone_folder.luau) and this plugin talk over VISE's event bus:
//   script -> "vise-phone-folder:ask"  {}         plugin -> "vise-phone-folder:apps" (registry.hpp json)
//   script -> "vise-phone-folder:open" { id }     the app's next app_poll reports its icon chosen

#include "registry.hpp"

#include <vise.hpp>
#include <vise_game_ui.hpp>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

namespace {

// vise-luau.asi's export (plugins/luau/include/vise_luau.h in VISE)
using vise_luau_set_gameui_bridge_fn = vise_status_t(VISE_CALL*)(const vise_gameui_api_v1* bridge);

constexpr const char* kPluginName = "vise-phone-folder";
constexpr const char* kPluginVersion = "0.1.7";
constexpr const char* kLuauModule = "vise-luau.asi";
constexpr const char* kBridgeExport = "vise_luau_set_gameui_bridge";
constexpr const char* kEvAsk = "vise-phone-folder:ask";
constexpr const char* kEvOpen = "vise-phone-folder:open";
constexpr const char* kEvApps = "vise-phone-folder:apps";
// Our copy of VISE's table: one page, room for every later table that only grows at its end.
constexpr std::size_t kCopyBytes = 4096;

struct State {
    vise::Host host{nullptr};
    const vise_host_api_v1* raw = nullptr;
    bool events = false;
    vise_handle_t subs[2]{};
    vise_handle_t tick{};
    // the hook
    HMODULE luau = nullptr;
    DWORD* eat_slot = nullptr;
    DWORD eat_old = 0;
    vise_luau_set_gameui_bridge_fn luau_set = nullptr;
    void* trampoline = nullptr;
    // VISE's table and our copy given to vise-luau (kept for the process: vise-luau keeps the pointer)
    const vise_gameui_api_v1* real = nullptr;
    vise_gameui_api_v1* copy = nullptr;
    std::unique_ptr<folder::Registry> reg;
};
State g;

void log(vise_log_level_t level, const std::string& msg)
{
    if (g.host)
        g.host.log(level, std::string(kPluginName) + ": " + msg);
}

void emit(const char* name, const std::string& json)
{
    if (!g.events)
        return;
    const vise_str_view_t n{name, std::strlen(name)};
    const vise_str_view_t p{json.data(), json.size()};
    (void)g.raw->emit_event(g.raw->ctx, n, p, VISE_EVENT_EMIT_DEFERRED);
}

// ------------------------------------------------------------------------- VISE's calls, for the registry

int32_t real_add(void*, const char* name, const char* label, uint64_t icon, uint32_t* out_id)
{
    return g.real->phone_app_add(g.real->ctx, name, label, icon, out_id);
}
int32_t real_remove(void*, uint32_t id)
{
    return g.real->phone_app_remove(g.real->ctx, id);
}
int32_t real_poll(void*, uint32_t id, uint32_t* out_opened)
{
    return g.real->phone_app_poll(g.real->ctx, id, out_opened);
}

// ------------------------------------------------------------------------- ours, in the copy

vise_status_t VISE_CALL our_add(void*, const char* name, const char* label, uint64_t icon, uint32_t* out_id)
{
    const auto s = static_cast<vise_status_t>(g.reg->add(name, label, icon, out_id));
    if (name && std::strcmp(name, folder::kFolderName) != 0)
        log(VISE_LOG_INFO, std::string("an app: '") + name + "' (" + (label ? label : "") + ")" +
                               (g.reg->has_folder() ? ": in the folder" : ": its own tile (no folder yet)"));
    return s;
}
vise_status_t VISE_CALL our_remove(void*, uint32_t id)
{
    return static_cast<vise_status_t>(g.reg->remove(id));
}
vise_status_t VISE_CALL our_poll(void*, uint32_t id, uint32_t* out_opened)
{
    return static_cast<vise_status_t>(g.reg->poll(id, out_opened));
}
vise_status_t VISE_CALL our_lock(void*, uint32_t id, int32_t locked)
{
    if (g.reg->lock(id, locked != 0))
        return VISE_OK;
    return g.real->phone_app_lock(g.real->ctx, id, locked);
}
vise_status_t VISE_CALL our_picture_load(void*, const char* path, const char* name, uint64_t* out_key)
{
    const auto s = g.real->picture_load(g.real->ctx, path, name, out_key);
    if (s == VISE_OK && out_key && *out_key != 0) {
        std::string n = name ? name : "";
        if (n.empty() && path) { // VISE's default: the file's stem
            std::string p = path;
            const auto slash = p.find_last_of("/\\");
            if (slash != std::string::npos)
                p = p.substr(slash + 1);
            const auto dot = p.find_last_of('.');
            n = dot == std::string::npos ? p : p.substr(0, dot);
        }
        g.reg->picture(*out_key, n);
    }
    return s;
}

// ------------------------------------------------------------------------- the hook

vise_status_t VISE_CALL our_set_bridge(const vise_gameui_api_v1* bridge)
{
    if (bridge == nullptr) // VISE takes the table back (core restart, shutdown)
        return g.luau_set(bridge);
    // Later VISEs add functions at the table's end and say so in size (0.6.0: four for the map); the
    // ones we replace stay where 0.5.0 has them. The copy is one page, so it takes any table up to that.
    if (bridge->size < sizeof(vise_gameui_api_v1) || bridge->size > kCopyBytes ||
        bridge->version != VISE_GAMEUI_API_VERSION || !bridge->phone_app_add || !bridge->phone_app_remove ||
        !bridge->phone_app_poll || !bridge->phone_app_lock || !bridge->picture_load) {
        log(VISE_LOG_WARN, "VISE's game UI table is not one this plugin knows (VISE 0.5.0 or later, version 1): "
                           "handed on untouched, the apps keep their own tiles");
        return g.luau_set(bridge);
    }
    if (g.copy == nullptr) {
        g.copy = static_cast<vise_gameui_api_v1*>(VirtualAlloc(nullptr, kCopyBytes, MEM_COMMIT | MEM_RESERVE,
                                                               PAGE_READWRITE));
        if (g.copy == nullptr)
            return g.luau_set(bridge);
    }
    g.real = bridge;
    std::memset(g.copy, 0, kCopyBytes);
    std::memcpy(g.copy, bridge, bridge->size);
    g.copy->phone_app_add = &our_add;
    g.copy->phone_app_remove = &our_remove;
    g.copy->phone_app_poll = &our_poll;
    g.copy->phone_app_lock = &our_lock;
    g.copy->picture_load = &our_picture_load;
    folder::Real r;
    r.add = &real_add;
    r.remove = &real_remove;
    r.poll = &real_poll;
    if (!g.reg)
        g.reg = std::make_unique<folder::Registry>(r);
    const auto s = g.luau_set(g.copy);
    log(VISE_LOG_INFO, std::string("between VISE and the scripts' phone calls: ") +
                           (s == VISE_OK ? "yes, apps go into the folder once it is there" : "vise-luau refused the table") +
                           " (VISE's table: " + std::to_string(bridge->size) + " bytes)");
    return s;
}

// The export's entry in vise-luau's export table holds an offset from that module's base (32 bits), so our
// function is reached through a jump placed near that module.
// The offset is unsigned, so the jump must lie above the module and less than 4 GB from its base. The search
// starts right after the module's own image and walks whole regions, so a crowded neighbourhood (the game's
// image and its reservations) is passed over quickly.
void* near_jump(HMODULE base, void* target)
{
    MEMORY_BASIC_INFORMATION mbi{};
    const auto start = reinterpret_cast<uintptr_t>(base);
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    const uintptr_t step = si.dwAllocationGranularity;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(reinterpret_cast<const uint8_t*>(base) + dos->e_lfanew);
    const uintptr_t first = (start + nt->OptionalHeader.SizeOfImage + step - 1) & ~(step - 1);
    const uintptr_t last = start + 0xFFFF0000u;
    const auto top = reinterpret_cast<uintptr_t>(si.lpMaximumApplicationAddress);
    for (uintptr_t at = first; at < last && at < top;) {
        if (!VirtualQuery(reinterpret_cast<void*>(at), &mbi, sizeof(mbi)))
            break;
        const uintptr_t region_end = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
        if (mbi.State != MEM_FREE) {
            at = (region_end + step - 1) & ~(step - 1);
            continue;
        }
        auto* page = static_cast<uint8_t*>(
            VirtualAlloc(reinterpret_cast<void*>(at), 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        if (page == nullptr) {
            at += step;
            continue;
        }
        page[0] = 0xFF; // jmp [rip+0]
        page[1] = 0x25;
        std::memset(page + 2, 0, 4);
        std::memcpy(page + 6, &target, sizeof(target));
        DWORD old = 0;
        VirtualProtect(page, 0x1000, PAGE_EXECUTE_READ, &old);
        FlushInstructionCache(GetCurrentProcess(), page, 16);
        return page;
    }
    return nullptr;
}

DWORD* export_slot(HMODULE module, const char* wanted)
{
    auto* base = reinterpret_cast<uint8_t*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return nullptr;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return nullptr;
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (dir.VirtualAddress == 0)
        return nullptr;
    const auto* ex = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(base + dir.VirtualAddress);
    const auto* names = reinterpret_cast<const DWORD*>(base + ex->AddressOfNames);
    const auto* ords = reinterpret_cast<const WORD*>(base + ex->AddressOfNameOrdinals);
    auto* funcs = reinterpret_cast<DWORD*>(base + ex->AddressOfFunctions);
    for (DWORD i = 0; i < ex->NumberOfNames; ++i)
        if (std::strcmp(reinterpret_cast<const char*>(base + names[i]), wanted) == 0)
            return &funcs[ords[i]];
    return nullptr;
}

bool hook()
{
    g.luau = GetModuleHandleA(kLuauModule);
    if (g.luau == nullptr) {
        log(VISE_LOG_WARN, "vise-luau.asi is not loaded before this plugin: nothing done");
        return false;
    }
    g.luau_set = reinterpret_cast<vise_luau_set_gameui_bridge_fn>(GetProcAddress(g.luau, kBridgeExport));
    g.eat_slot = export_slot(g.luau, kBridgeExport);
    if (g.luau_set == nullptr || g.eat_slot == nullptr) {
        log(VISE_LOG_WARN, "vise-luau.asi has no vise_luau_set_gameui_bridge: nothing done");
        return false;
    }
    g.trampoline = near_jump(g.luau, reinterpret_cast<void*>(&our_set_bridge));
    if (g.trampoline == nullptr) {
        char where[160];
        std::snprintf(where, sizeof(where), "no room for the jump within 4 GB above vise-luau.asi (at 0x%llX): nothing done",
                      static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(g.luau)));
        log(VISE_LOG_WARN, where);
        return false;
    }
    const auto rva = reinterpret_cast<uintptr_t>(g.trampoline) - reinterpret_cast<uintptr_t>(g.luau);
    DWORD old = 0;
    if (!VirtualProtect(g.eat_slot, sizeof(DWORD), PAGE_READWRITE, &old))
        return false;
    g.eat_old = *g.eat_slot;
    *g.eat_slot = static_cast<DWORD>(rva);
    VirtualProtect(g.eat_slot, sizeof(DWORD), old, &old);
    // our functions stay reachable as long as vise-luau may call them: this module is never unloaded
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                       reinterpret_cast<LPCSTR>(&our_set_bridge), &self);
    return GetProcAddress(g.luau, kBridgeExport) == reinterpret_cast<FARPROC>(g.trampoline);
}

// ------------------------------------------------------------------------- the folder script

void VISE_CALL on_ask(void*, vise_str_view_t, vise_str_view_t)
{
    if (g.reg)
        emit(kEvApps, g.reg->json());
}

void VISE_CALL on_open(void*, vise_str_view_t, vise_str_view_t payload)
{
    if (!g.reg)
        return;
    const std::string p(payload.data ? payload.data : "", payload.len);
    const auto at = p.find("\"id\"");
    if (at == std::string::npos)
        return;
    const auto colon = p.find(':', at);
    if (colon == std::string::npos)
        return;
    const auto id = static_cast<uint32_t>(std::strtoull(p.c_str() + colon + 1, nullptr, 10));
    log(VISE_LOG_INFO, std::string("the folder opens app ") + std::to_string(id) + (g.reg->open(id) ? "" : ": not known"));
}

void VISE_CALL on_tick(void*, double)
{
    if (g.reg && g.reg->take_changed())
        emit(kEvApps, g.reg->json());
}

} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    const vise::Host api(host);
    if (const auto status = api.check(); status != VISE_OK)
        return status;
    if (g.host)
        return VISE_ERR_ALREADY_REGISTERED;
    if (const auto status = vise::fill_info(info, kPluginName, kPluginVersion, "vise-apps"); status != VISE_OK)
        return status;
    g.host = api;
    g.raw = host;
    g.events = host->abi_minor >= 3 && host->subscribe_event && host->emit_event;
    if (!g.events) {
        log(VISE_LOG_WARN, std::string("loaded ") + kPluginVersion + ", but this VISE has no event bus: nothing done");
        return VISE_OK;
    }
    const vise_str_view_t ask{kEvAsk, std::strlen(kEvAsk)};
    const vise_str_view_t open{kEvOpen, std::strlen(kEvOpen)};
    (void)host->subscribe_event(host->ctx, ask, &on_ask, nullptr, &g.subs[0]);
    (void)host->subscribe_event(host->ctx, open, &on_open, nullptr, &g.subs[1]);
    (void)host->register_tick(host->ctx, &on_tick, nullptr, &g.tick);
    const bool ok = hook();
    log(VISE_LOG_INFO, std::string("loaded ") + kPluginVersion +
                           (ok ? ": waits for VISE's game UI table" : ": not between VISE and the scripts"));
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    if (!g.host || g.host.get() != host)
        return;
    for (auto& s : g.subs)
        if (vise_handle_valid(s))
            (void)host->unsubscribe_event(host->ctx, s);
    if (vise_handle_valid(g.tick))
        (void)host->unregister_tick(host->ctx, g.tick);
    // the export goes back to vise-luau's own function; the copy and the jump stay (vise-luau may hold them)
    if (g.eat_slot && GetModuleHandleA(kLuauModule) == g.luau) {
        DWORD old = 0;
        if (VirtualProtect(g.eat_slot, sizeof(DWORD), PAGE_READWRITE, &old)) {
            *g.eat_slot = g.eat_old;
            VirtualProtect(g.eat_slot, sizeof(DWORD), old, &old);
        }
    }
    g.host = vise::Host{nullptr};
    g.events = false;
}
