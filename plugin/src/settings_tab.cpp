// vise-mod-settings 0.1.0: a tab "Mod settings" in the game's own Settings, with the game's own switches,
// for every mod that offers some (vise-apps, GPL-3.0-or-later).
//
// How the tab gets into the game's menu follows LARP Native Settings by rdtg
// (https://git.gtahub.st/rdtg/native-settings, GPL-3.0; its widgets are adapted from CNF's Graphics menu
// and fxceless/bbc-mods). The addresses are GTA VI 1.0.2.1's (Xbox Series build, as VISE runs it):
//   - the call that fills the Settings tabs gets one more tab, ours;
//   - when the game fills a tab's rows and it is ours, it gets a section per mod and a switch per row,
//     objects of the game's own switch class with our callbacks in their tables;
//   - the game's text lookup answers our text ids with the mods' words;
//   - the tab's type is the Graphics tab's, so the game draws it as a list of rows.
// The function hooks go through VISE (ABI 1.6 register_hook, with the bytes each function must start
// with); the one call site is changed here, after its bytes are checked. With anything unexpected nothing
// is changed and the log says why.
//
// The mods and the plugin talk on VISE's event bus (see settings_tab.hpp).

#include "settings_tab.hpp"

#include <vise.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

constexpr const char* kName = "vise-mod-settings";
constexpr const char* kVersion = "0.1.0";
constexpr const char* kEvOffer = "vise-mod-settings:offer";
constexpr const char* kEvGone = "vise-mod-settings:gone";
constexpr const char* kEvSet = "vise-mod-settings:set";
constexpr const char* kEvAsk = "vise-mod-settings:ask";
constexpr uint64_t kLanguageNative = 0x397CA033246E825Aull; // LOCALIZATION::GET_CURRENT_LANGUAGE

// ------------------------------------------------------------------ the game (1.0.2.1)

constexpr uint32_t kBuildTimestamp = 1794606036u;
constexpr uintptr_t TAB_CALL = 0x23A551C;
constexpr uint8_t TAB_CALL_BYTES[] = {0xE8, 0x6F, 0x00, 0x00, 0x00};
constexpr uintptr_t FILL_TABS = 0x23A5590;
constexpr uintptr_t ADD_TAB = 0x23A5790;
constexpr uintptr_t FILL_ROWS = 0x239D470;
constexpr uint8_t ROW_BYTES[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57,
                                 0x55, 0x53, 0x48, 0x81, 0xEC, 0xB8, 0x01, 0x00, 0x00};
constexpr uintptr_t UPDATE = 0x23A5BF0;
constexpr uint8_t UPDATE_BYTES[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x80, 0xB9, 0x8C,
                                    0x1B, 0x00, 0x00, 0x01, 0x48, 0x89, 0xCE};
constexpr uintptr_t TAB_TYPE = 0x324A400;
constexpr uint8_t TAB_TYPE_BYTES[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE};
constexpr uintptr_t TEXT = 0x375D280;
constexpr uint8_t TEXT_BYTES[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x40, 0x45, 0x31, 0xC9, 0x31, 0xF6};
constexpr uintptr_t ADD_SECTION = 0x239E120;
constexpr uintptr_t GROW = 0x22BE480;
constexpr uintptr_t SORT = 0x239E0A0;
constexpr uintptr_t SET_ROWS = 0x230F020;
constexpr uintptr_t SET_VISIBLE = 0x5A0ECA0;
constexpr uintptr_t DESCRIBE = 0x239B480;
constexpr uintptr_t PUSH_HASH = 0x23A38E0;
constexpr uintptr_t PUSH_BOOL = 0x239EEE0;
constexpr uintptr_t SET_BOOL = 0x22DA9F0;
constexpr uintptr_t STOCK_SYNC = 0x239EEC0;
constexpr uint32_t GRAPHICS_TITLE = 0x9A46CDB1u;

struct SectionInfo {
    uint32_t header;
    uint32_t order;
};
struct GameSection {
    uint32_t capacity;
    uint32_t count;
    void** items;
    uint32_t header;
    uint32_t order;
    uint8_t tail[8];
};
static_assert(sizeof(SectionInfo) == 8 && sizeof(GameSection) == 0x20 && offsetof(GameSection, items) == 8);

// The game's switch row: it reads the first 0x58 bytes; slot and generation are ours.
struct Toggle {
    const uintptr_t* main;
    const uintptr_t* name;
    const uintptr_t* help;
    uint32_t order;
    uint32_t label;
    uint32_t description;
    uint32_t hashes[4];
    uint32_t widget;
    uint8_t visibility;
    uint8_t enabled;
    uint8_t modified;
    uint8_t reserved[13];
    const uintptr_t* iface;
    uint32_t tag;
    uint8_t value;
    uint8_t pad[3];
    std::size_t slot;
    uint32_t generation;
};
static_assert(offsetof(Toggle, label) == 0x1C && offsetof(Toggle, widget) == 0x34 && offsetof(Toggle, visibility) == 0x38 &&
              offsetof(Toggle, iface) == 0x48 && offsetof(Toggle, value) == 0x54 && offsetof(Toggle, slot) == 0x58);

using FillTabs = void (*)(void* menu);
using AddTab = void (*)(void* menu, const uint32_t* id, uint32_t id2, uint32_t title, uint32_t id3);
using FillRows = void (*)(uint8_t* page, const uint32_t* category);
using Update = void (*)(uint8_t* menu);
using TabType = uint32_t (*)(uint32_t* out, uint32_t token);
using Text = const char* (*)(void* ctx, uint32_t hash, uint32_t flag);
using AddSection = GameSection* (*)(uint8_t* page, const SectionInfo* info);
using Grow = void (*)(GameSection* section, uint32_t capacity);
using Sort = uint32_t (*)(uint8_t* page, uint32_t* visible);
using SetRows = void (*)(uint8_t* page, uint32_t rows);
using SetVisible = void (*)(uint8_t* at, uint32_t visible, uint32_t zero);
using Describe = void (*)(uint8_t* menu);
using PushHash = void (*)(uint32_t* field, uint32_t value, void* binding, uint32_t key);
using PushBool = void (*)(uint8_t* field, uint8_t value, void* binding, uint32_t key);
using SetBool = void (*)(uint8_t* field, uint8_t value, uint32_t zero);
using StockSync = void (*)(Toggle* item, void* binding);

// ------------------------------------------------------------------ state

struct State {
    const vise_host_api_v1* host = nullptr;
    uintptr_t base = 0;
    std::atomic<bool> installed{false};
    bool gave_up = false;
    double retry = 0.0;
    int tries = 0;
    vise_handle_t subs[2]{};
    vise_handle_t tick{};
    vise_handle_t hooks[4]{};
    FillRows orig_rows = nullptr;
    Update orig_update = nullptr;
    TabType orig_tab_type = nullptr;
    Text orig_text = nullptr;
    uint8_t* call_site = nullptr;
    uint8_t call_old[5]{};
    double lang_wait = 0.0;
    int64_t lang_raw = -1;
    std::atomic<bool> dirty{false};
    std::atomic<bool> said_tab{false};
    std::atomic<bool> said_rows{false};
    tab::Registry reg;
    uintptr_t toggle_main[10]{};
    uintptr_t toggle_name[5]{};
    uintptr_t toggle_help[9]{};
    uintptr_t toggle_iface[2]{};
    std::atomic<bool> syncing{false};
    std::atomic<uint32_t> layout{0}; // the sections' shape when the tab was last filled
};
State g;

void log(vise_log_level_t level, const std::string& msg)
{
    if (!g.host)
        return;
    const std::string line = std::string(kName) + ": " + msg;
    g.host->log(g.host->ctx, level, vise_str_view_t{line.data(), line.size()});
}

void emit(const char* name, const std::string& json)
{
    if (!g.host)
        return;
    (void)g.host->emit_event(g.host->ctx, vise_str_view_t{name, std::strlen(name)}, vise_str_view_t{json.data(), json.size()},
                             VISE_EVENT_EMIT_DEFERRED);
}

template <typename F>
F at(uintptr_t rva)
{
    return reinterpret_cast<F>(g.base + rva);
}

uint32_t shape()
{
    // the sections' shape: which mods, which slots (a change needs the rows made again)
    uint32_t h = 2166136261u;
    for (const auto& s : g.reg.sections()) {
        h = (h ^ s.header) * 16777619u;
        for (const auto slot : s.slots)
            h = (h ^ static_cast<uint32_t>(slot)) * 16777619u;
        h = (h ^ 0xFFu) * 16777619u;
    }
    return h;
}

// ------------------------------------------------------------------ the switch's callbacks

template <std::size_t Offset>
void* destroy(uint8_t* sub, uint32_t flags)
{
    if (!sub)
        return nullptr;
    auto* item = reinterpret_cast<Toggle*>(sub - Offset);
    if (flags & 1u)
        delete item;
    return item;
}

uint8_t toggle_visibility(Toggle* item)
{
    if (!item)
        return 0;
    item->visibility = 0; // never locked
    return 1;
}

void toggle_changed(uint8_t* iface, uintptr_t, uintptr_t, uint8_t* field)
{
    if (!iface || g.syncing.load(std::memory_order_acquire) || field != iface + 0xC)
        return;
    auto* item = reinterpret_cast<Toggle*>(iface - 0x48);
    const bool on = item->value != 0;
    const std::string ev = g.reg.flip(item->slot, on);
    if (ev.empty())
        return;
    emit(kEvSet, ev);
    g.dirty.store(true, std::memory_order_release);
    const tab::Row r = g.reg.row(item->slot);
    log(VISE_LOG_INFO, r.mod + ": " + r.key + (on ? " on" : " off"));
}

void toggle_sync(Toggle* item, void* binding)
{
    if (!item)
        return;
    const auto push_hash = at<PushHash>(PUSH_HASH);
    const auto push_bool = at<PushBool>(PUSH_BOOL);
    const auto set_bool = at<SetBool>(SET_BOOL);
    const auto stock_sync = at<StockSync>(STOCK_SYNC);
    const tab::Row current = g.reg.row(item->slot);
    const uint32_t generation = g.reg.generation();
    if (item->generation != generation) {
        item->generation = generation;
        const uint32_t label = item->label ^ tab::kGenerationBit;
        const uint32_t description = item->description ^ tab::kGenerationBit;
        if (binding) {
            push_hash(&item->label, label, binding, 0xACEC22BEu);
            push_hash(&item->description, description, binding, 0x2A6B6DFEu);
        }
        item->label = label;
        item->description = description;
    }
    const uint8_t desired = current.on ? 1u : 0u;
    if (item->value != desired) {
        const bool previous = g.syncing.exchange(true, std::memory_order_acq_rel);
        set_bool(&item->value, desired, 0);
        g.syncing.store(previous, std::memory_order_release);
    }
    stock_sync(item, binding);
    push_bool(&item->enabled, 1u, binding, 0x769B5CD3u);
    push_bool(&item->modified, 0u, binding, 0x654F7DF1u);
}

void make_tables()
{
    const uintptr_t b = g.base;
    const uintptr_t main[10] = {reinterpret_cast<uintptr_t>(&destroy<0>), b + 0x239F880, b + 0x2381F50, b + 0x239EE10,
                                b + 0x239EE40, b + 0x18AB70, b + 0x224D620, b + 0x4380,
                                reinterpret_cast<uintptr_t>(&toggle_visibility), reinterpret_cast<uintptr_t>(&toggle_sync)};
    const uintptr_t name[5] = {reinterpret_cast<uintptr_t>(&destroy<8>), b + 0x239ECA0, b + 0x426320, b + 0x1CEF0, b + 0x239ECB0};
    const uintptr_t help[9] = {reinterpret_cast<uintptr_t>(&destroy<16>), b + 0x239EB80, b + 0x2221120, b + 0x239EB90, b + 0x2221120,
                               b + 0x4810, b + 0x4380, b + 0x4810, b + 0x4380};
    const uintptr_t iface[2] = {reinterpret_cast<uintptr_t>(&destroy<0x48>), reinterpret_cast<uintptr_t>(&toggle_changed)};
    std::memcpy(g.toggle_main, main, sizeof(main));
    std::memcpy(g.toggle_name, name, sizeof(name));
    std::memcpy(g.toggle_help, help, sizeof(help));
    std::memcpy(g.toggle_iface, iface, sizeof(iface));
}

Toggle* make_toggle(std::size_t slot, uint32_t order)
{
    const tab::Row current = g.reg.row(slot);
    auto* t = new Toggle{};
    t->main = g.toggle_main;
    t->name = g.toggle_name;
    t->help = g.toggle_help;
    t->order = order;
    t->label = tab::kLabelBase + 2u * static_cast<uint32_t>(slot);
    t->description = t->label + 1u;
    t->widget = 0x21FD55A2u;
    t->visibility = 0;
    t->enabled = 1;
    t->modified = 0;
    t->iface = g.toggle_iface;
    t->tag = 0x471B54F1u;
    t->value = current.on ? 1u : 0u;
    t->slot = slot;
    t->generation = g.reg.generation();
    return t;
}

// ------------------------------------------------------------------ the hooks

void our_fill_tabs(void* menu)
{
    at<FillTabs>(FILL_TABS)(menu);
    if (!menu || !g.installed || !g.reg.any())
        return;
    const uint32_t id = tab::kTabId;
    at<AddTab>(ADD_TAB)(menu, &id, id, tab::kTabTitle, id);
    if (!g.said_tab.exchange(true))
        log(VISE_LOG_INFO, "the Settings got the tab");
}

void our_fill_rows(uint8_t* page, const uint32_t* category)
{
    if (!g.installed || !page || !category || *category != tab::kTabId) {
        g.orig_rows(page, category);
        return;
    }
    const uint32_t zero = 0;
    g.orig_rows(page, &zero); // category zero clears the old sections
    *reinterpret_cast<uint32_t*>(page + 0x22C) = tab::kTabId;
    const auto sections = g.reg.sections();
    g.layout.store(shape(), std::memory_order_release);
    const auto add_section = at<AddSection>(ADD_SECTION);
    const auto grow = at<Grow>(GROW);
    uint32_t order = static_cast<uint32_t>(sections.size());
    std::size_t made = 0;
    for (const auto& s : sections) {
        --order;
        const SectionInfo info{s.header, order};
        GameSection* section = add_section(page, &info);
        if (!section)
            continue;
        const uint32_t required = section->count + static_cast<uint32_t>(s.slots.size());
        if (section->capacity < required)
            grow(section, required < 8u ? 8u : required);
        if (!section->items || section->capacity < required)
            continue;
        const std::size_t last = s.slots.empty() ? 0 : s.slots.size() - 1;
        for (std::size_t i = 0; i < s.slots.size(); ++i) {
            section->items[section->count] = make_toggle(s.slots[i], static_cast<uint32_t>(last - i)); // higher keys first
            ++section->count;
            ++made;
        }
    }
    uint32_t visible = 0;
    const uint32_t total = at<Sort>(SORT)(page, &visible);
    at<SetRows>(SET_ROWS)(page, total >= 2 ? total - 1 : total);
    at<SetVisible>(SET_VISIBLE)(page + 0x228, visible, 0);
    if (!g.said_rows.exchange(true))
        log(VISE_LOG_INFO, "the tab got " + std::to_string(sections.size()) + " sections, " + std::to_string(made) + " switches");
}

void our_update(uint8_t* menu)
{
    if (!g.installed || !menu || !g.dirty.exchange(false, std::memory_order_acq_rel)) {
        g.orig_update(menu);
        return;
    }
    uint8_t* page = menu + 0x1008;
    const uint32_t category = *reinterpret_cast<uint32_t*>(page + 0x22C);
    if (category != tab::kTabId) {
        g.orig_update(menu);
        return;
    }
    if (shape() != g.layout.load(std::memory_order_acquire))
        our_fill_rows(page, &category); // a mod came or went while the tab is open
    page[0x230] = 1;
    menu[0x1B8C] = 1;
    g.orig_update(menu);
    at<Describe>(DESCRIBE)(menu);
}

uint32_t our_tab_type(uint32_t* out, uint32_t token)
{
    return g.orig_tab_type(out, (g.installed && token == tab::kTabTitle) ? GRAPHICS_TITLE : token);
}

const char* our_text(void* ctx, uint32_t hash, uint32_t flag)
{
    if (g.installed) {
        if (const char* t = g.reg.text(hash))
            return t;
    }
    return g.orig_text(ctx, hash, flag);
}

// ------------------------------------------------------------------ installing

uint8_t* stub_near(uintptr_t target, uintptr_t to)
{
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    const uintptr_t gran = si.dwAllocationGranularity;
    const uintptr_t lo = target > 0x7FF00000u ? target - 0x7FF00000u : gran;
    const uintptr_t hi = target + 0x7FF00000u;
    for (int dir = 0; dir < 2; ++dir) {
        for (uintptr_t a = (target & ~(gran - 1)); dir == 0 ? a > lo : a < hi; a = dir == 0 ? a - gran : a + gran) {
            MEMORY_BASIC_INFORMATION mbi{};
            if (!VirtualQuery(reinterpret_cast<void*>(a), &mbi, sizeof(mbi)) || mbi.State != MEM_FREE)
                continue;
            void* p = VirtualAlloc(reinterpret_cast<void*>(a), gran, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
            if (!p)
                continue;
            auto* s = static_cast<uint8_t*>(p);
            s[0] = 0x48;
            s[1] = 0xB8; // mov rax, imm64
            std::memcpy(s + 2, &to, 8);
            s[10] = 0xFF;
            s[11] = 0xE0; // jmp rax
            DWORD old = 0;
            VirtualProtect(p, gran, PAGE_EXECUTE_READ, &old);
            FlushInstructionCache(GetCurrentProcess(), p, 12);
            return s;
        }
    }
    return nullptr;
}

bool hook(int i, uintptr_t rva, const uint8_t* bytes, uint32_t len, void* detour, void** original, const char* what)
{
    vise_hook_desc_v1 d{};
    d.size = sizeof(d);
    d.target_rva = rva;
    d.detour = detour;
    d.original = original;
    d.expected = bytes;
    d.expected_len = len;
    const vise_status_t s = g.host->register_hook(g.host->ctx, &d, &g.hooks[i]);
    if (s != VISE_OK) {
        char m[200];
        std::snprintf(m, sizeof(m), "the game's %s (+0x%llX) could not be hooked (status %d): no tab", what,
                      static_cast<unsigned long long>(rva), static_cast<int>(s));
        log(VISE_LOG_WARN, m);
        return false;
    }
    return true;
}

void unhook_all()
{
    for (auto& h : g.hooks)
        if (h.id != 0) {
            (void)g.host->unregister_hook(g.host->ctx, h);
            h = vise_handle_t{};
        }
}

// once VISE has matched the game: everything checked, then hooked, else nothing changed
void install()
{
    vise_target_image_info_v1 info{};
    info.size = sizeof(info);
    const vise_status_t s = g.host->target_image(g.host->ctx, &info);
    if (s == VISE_ERR_UNAVAILABLE) {
        g.retry = 2.0;
        return;
    }
    g.gave_up = true;
    if (s != VISE_OK || info.base_address == 0) {
        log(VISE_LOG_WARN, "VISE did not say where the game is: no tab");
        return;
    }
    if (info.coff_timestamp != kBuildTimestamp) {
        log(VISE_LOG_WARN, "not the game build this tab knows (1.0.2.1): no tab");
        return;
    }
    g.base = static_cast<uintptr_t>(info.base_address);
    auto* site = reinterpret_cast<uint8_t*>(g.base + TAB_CALL);
    if (std::memcmp(site, TAB_CALL_BYTES, sizeof(TAB_CALL_BYTES)) != 0) {
        log(VISE_LOG_WARN, "the call that fills the Settings tabs is not as expected (another mod may change the Settings): no tab");
        return;
    }
    make_tables();
    if (!hook(0, FILL_ROWS, ROW_BYTES, sizeof(ROW_BYTES), reinterpret_cast<void*>(&our_fill_rows),
              reinterpret_cast<void**>(&g.orig_rows), "row filler") ||
        !hook(1, UPDATE, UPDATE_BYTES, sizeof(UPDATE_BYTES), reinterpret_cast<void*>(&our_update),
              reinterpret_cast<void**>(&g.orig_update), "Settings update") ||
        !hook(2, TAB_TYPE, TAB_TYPE_BYTES, sizeof(TAB_TYPE_BYTES), reinterpret_cast<void*>(&our_tab_type),
              reinterpret_cast<void**>(&g.orig_tab_type), "tab type") ||
        !hook(3, TEXT, TEXT_BYTES, sizeof(TEXT_BYTES), reinterpret_cast<void*>(&our_text), reinterpret_cast<void**>(&g.orig_text),
              "text lookup")) {
        unhook_all();
        return;
    }
    uint8_t* stub = stub_near(g.base + TAB_CALL, reinterpret_cast<uintptr_t>(&our_fill_tabs));
    if (!stub) {
        log(VISE_LOG_WARN, "no room near the game for the tab call: no tab");
        unhook_all();
        return;
    }
    const int64_t rel = reinterpret_cast<int64_t>(stub) - static_cast<int64_t>(g.base + TAB_CALL + 5);
    if (rel < INT32_MIN || rel > INT32_MAX) {
        log(VISE_LOG_WARN, "the tab call's way is too far: no tab");
        unhook_all();
        return;
    }
    // the hooks only act once installed is set; the call is changed last
    g.installed = true;
    DWORD old = 0;
    if (!VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old)) {
        g.installed = false;
        unhook_all();
        log(VISE_LOG_WARN, "the tab call could not be changed: no tab");
        return;
    }
    std::memcpy(g.call_old, site, 5);
    const int32_t r32 = static_cast<int32_t>(rel);
    std::memcpy(site + 1, &r32, 4);
    VirtualProtect(site, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    g.call_site = site;
    log(VISE_LOG_INFO, std::string("ready: the Settings get a tab for the mods' switches (") + std::to_string(g.reg.sections().size()) +
                           " mods so far)");
}

// ------------------------------------------------------------------ the bus and the tick

void VISE_CALL on_offer(void*, vise_str_view_t, vise_str_view_t payload)
{
    const std::string p(payload.data ? payload.data : "", payload.len);
    if (g.reg.offer(p))
        g.dirty.store(true, std::memory_order_release);
    else
        log(VISE_LOG_WARN, "an offer that makes no sense: " + p.substr(0, 120));
}

void VISE_CALL on_gone(void*, vise_str_view_t, vise_str_view_t payload)
{
    if (g.reg.gone(std::string(payload.data ? payload.data : "", payload.len)))
        g.dirty.store(true, std::memory_order_release);
}

void language_step(double dt)
{
    g.lang_wait -= dt;
    if (g.lang_wait > 0)
        return;
    g.lang_wait = 5.0;
    if (!g.host->invoke_native)
        return;
    vise_native_ctx_v1 c{};
    c.size = sizeof(c);
    if (g.host->invoke_native(g.host->ctx, kLanguageNative, &c) != VISE_OK || c.return_count < 1)
        return;
    const auto n = static_cast<int64_t>(static_cast<int32_t>(c.returns[0] & 0xFFFFFFFFu));
    if (n == g.lang_raw)
        return;
    g.lang_raw = n;
    g.reg.set_language(tab::language_code(n));
    g.dirty.store(true, std::memory_order_release);
}

void VISE_CALL on_tick(void*, double dt)
{
    if (!g.installed && !g.gave_up) {
        g.retry -= dt;
        if (g.retry <= 0)
            install();
    }
    if (g.installed)
        language_step(dt);
}

} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    if (!host || !info)
        return VISE_ERR_INVALID_ARG;
    if (!vise_host_compatible(host))
        return VISE_ERR_ABI_MISMATCH;
    if (g.host)
        return VISE_ERR_ALREADY_REGISTERED;
    info->size = sizeof(*info);
    info->abi_major = VISE_ABI_MAJOR;
    info->abi_minor = VISE_ABI_MINOR;
    info->name = vise_str_view_t{kName, std::strlen(kName)};
    info->version = vise_str_view_t{kVersion, std::strlen(kVersion)};
    info->author = vise_str_view_t{"vise-apps", 9};
    g.host = host;
    int32_t hooks = 0;
    if (host->query_capability(host->ctx, vise_str_view_t{"hooks", 5}, &hooks) != VISE_OK || hooks == 0) {
        log(VISE_LOG_WARN, std::string("loaded ") + kVersion + ", but this VISE cannot hook game functions (needs 0.6.0 in the game): no tab");
        g.gave_up = true;
        return VISE_OK;
    }
    (void)host->subscribe_event(host->ctx, vise_str_view_t{kEvOffer, std::strlen(kEvOffer)}, &on_offer, nullptr, &g.subs[0]);
    (void)host->subscribe_event(host->ctx, vise_str_view_t{kEvGone, std::strlen(kEvGone)}, &on_gone, nullptr, &g.subs[1]);
    (void)host->register_tick(host->ctx, &on_tick, nullptr, &g.tick);
    emit(kEvAsk, "{}");
    log(VISE_LOG_INFO, std::string("loaded ") + kVersion);
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    if (!g.host || g.host != host)
        return;
    g.installed = false; // the hooks pass everything on from here
    if (g.call_site) {
        DWORD old = 0;
        if (VirtualProtect(g.call_site, 5, PAGE_EXECUTE_READWRITE, &old)) {
            std::memcpy(g.call_site, g.call_old, 5);
            VirtualProtect(g.call_site, 5, old, &old);
            FlushInstructionCache(GetCurrentProcess(), g.call_site, 5);
        }
        g.call_site = nullptr;
    }
    for (auto& s : g.subs)
        if (s.id != 0)
            (void)host->unsubscribe_event(host->ctx, s);
    if (g.tick.id != 0)
        (void)host->unregister_tick(host->ctx, g.tick);
    g.host = nullptr;
}
