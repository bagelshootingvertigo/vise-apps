// The "Mod settings" tab in the game's Settings: what the mods offer, kept for the game's menu.
//
// Mods offer switches on VISE's event bus (see settings_tab.cpp for the hooks into the game's menu):
//   mod    -> "vise-mod-settings:offer"  { id, title, rows = { { key, label, on }, ... } }
//   mod    -> "vise-mod-settings:gone"   { id }
//   plugin -> "vise-mod-settings:set"    { id, key, on }       the player switched
//   plugin -> "vise-mod-settings:ask"    {}                    at its start: offer again
//
// Everything here is plain C++ (no Windows, no game), so the tests can run it.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace tab {

// ------------------------------------------------------------------ a small JSON reader

struct Json {
    enum class T { Null, Bool, Num, Str, Arr, Obj } t = T::Null;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<Json> a;
    std::vector<std::pair<std::string, Json>> o;

    const Json* get(const std::string& k) const
    {
        if (t != T::Obj)
            return nullptr;
        for (const auto& kv : o)
            if (kv.first == k)
                return &kv.second;
        return nullptr;
    }
    std::string str(const std::string& k) const
    {
        const Json* v = get(k);
        return (v && v->t == T::Str) ? v->s : std::string();
    }
};

class JsonReader {
public:
    explicit JsonReader(const std::string& text) : p_(text) {}

    bool read(Json& out)
    {
        if (!value(out, 0))
            return false;
        space();
        return i_ == p_.size();
    }

private:
    void space()
    {
        while (i_ < p_.size() && (p_[i_] == ' ' || p_[i_] == '\t' || p_[i_] == '\r' || p_[i_] == '\n'))
            ++i_;
    }
    bool lit(const char* w)
    {
        std::size_t k = 0;
        while (w[k]) {
            if (i_ + k >= p_.size() || p_[i_ + k] != w[k])
                return false;
            ++k;
        }
        i_ += k;
        return true;
    }
    bool hex4(uint32_t& out)
    {
        if (i_ + 4 > p_.size())
            return false;
        out = 0;
        for (int k = 0; k < 4; ++k) {
            const char c = p_[i_++];
            out <<= 4;
            if (c >= '0' && c <= '9')
                out |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f')
                out |= static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F')
                out |= static_cast<uint32_t>(c - 'A' + 10);
            else
                return false;
        }
        return true;
    }
    static void put(std::string& s, uint32_t cp)
    {
        if (cp < 0x80) {
            s += static_cast<char>(cp);
        } else if (cp < 0x800) {
            s += static_cast<char>(0xC0 | (cp >> 6));
            s += static_cast<char>(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            s += static_cast<char>(0xE0 | (cp >> 12));
            s += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            s += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            s += static_cast<char>(0xF0 | (cp >> 18));
            s += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            s += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            s += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }
    bool string(std::string& out)
    {
        if (i_ >= p_.size() || p_[i_] != '"')
            return false;
        ++i_;
        while (i_ < p_.size()) {
            const char c = p_[i_++];
            if (c == '"')
                return true;
            if (c != '\\') {
                out += c;
                continue;
            }
            if (i_ >= p_.size())
                return false;
            const char e = p_[i_++];
            switch (e) {
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case '/': out += '/'; break;
            case 'n': out += '\n'; break;
            case 't': out += '\t'; break;
            case 'r': out += '\r'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'u': {
                uint32_t cp = 0;
                if (!hex4(cp))
                    return false;
                if (cp >= 0xD800 && cp <= 0xDBFF) {
                    uint32_t lo = 0;
                    const std::size_t at = i_;
                    if (i_ + 2 <= p_.size() && p_[i_] == '\\' && p_[i_ + 1] == 'u') {
                        i_ += 2;
                        if (hex4(lo) && lo >= 0xDC00 && lo <= 0xDFFF)
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        else {
                            i_ = at;
                            cp = 0xFFFD;
                        }
                    } else {
                        cp = 0xFFFD;
                    }
                }
                put(out, cp);
                break;
            }
            default: return false;
            }
        }
        return false;
    }
    bool value(Json& out, int depth)
    {
        if (depth > 16)
            return false;
        space();
        if (i_ >= p_.size())
            return false;
        const char c = p_[i_];
        if (c == '{') {
            ++i_;
            out.t = Json::T::Obj;
            space();
            if (i_ < p_.size() && p_[i_] == '}') {
                ++i_;
                return true;
            }
            for (;;) {
                space();
                std::string k;
                if (!string(k))
                    return false;
                space();
                if (i_ >= p_.size() || p_[i_] != ':')
                    return false;
                ++i_;
                Json v;
                if (!value(v, depth + 1))
                    return false;
                out.o.emplace_back(std::move(k), std::move(v));
                space();
                if (i_ < p_.size() && p_[i_] == ',') {
                    ++i_;
                    continue;
                }
                if (i_ < p_.size() && p_[i_] == '}') {
                    ++i_;
                    return true;
                }
                return false;
            }
        }
        if (c == '[') {
            ++i_;
            out.t = Json::T::Arr;
            space();
            if (i_ < p_.size() && p_[i_] == ']') {
                ++i_;
                return true;
            }
            for (;;) {
                Json v;
                if (!value(v, depth + 1))
                    return false;
                out.a.push_back(std::move(v));
                space();
                if (i_ < p_.size() && p_[i_] == ',') {
                    ++i_;
                    continue;
                }
                if (i_ < p_.size() && p_[i_] == ']') {
                    ++i_;
                    return true;
                }
                return false;
            }
        }
        if (c == '"') {
            out.t = Json::T::Str;
            return string(out.s);
        }
        if (lit("true")) {
            out.t = Json::T::Bool;
            out.b = true;
            return true;
        }
        if (lit("false")) {
            out.t = Json::T::Bool;
            return true;
        }
        if (lit("null"))
            return true;
        const std::size_t start = i_;
        while (i_ < p_.size() && (std::string("+-0123456789.eE").find(p_[i_]) != std::string::npos))
            ++i_;
        if (i_ == start)
            return false;
        out.t = Json::T::Num;
        out.n = std::strtod(p_.substr(start, i_ - start).c_str(), nullptr);
        return true;
    }

    const std::string& p_;
    std::size_t i_ = 0;
};

inline std::string json_quote(const std::string& s)
{
    std::string out = "\"";
    for (const char c : s) {
        const auto u = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (u < 0x20) {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "\\u%04x", u);
            out += buf;
        } else {
            out += c;
        }
    }
    return out + "\"";
}

// ------------------------------------------------------------------ the text ids the game asks for

constexpr uint32_t kTabId = 0x7E5D0A11u;               // our tab's category
constexpr uint32_t kTabTitle = kTabId + 0x100u;        // and its title token (as native-settings does)
constexpr uint32_t kHeaderBase = 0xB0D50000u;          // + mod's index: a section heading
constexpr uint32_t kLabelBase = 0xB0D40000u;           // + 2 * slot: a switch's name, + 1: its help text
constexpr uint32_t kGenerationBit = 0x8000u;           // flipped when the words change, so the game reads them again
constexpr std::size_t kMaxSlots = 0x3FFFu;
constexpr std::size_t kMaxMods = 0x7FFFu;
constexpr std::size_t kMaxText = 120;

// The tab's name in the game's languages (from LOCALIZATION::GET_CURRENT_LANGUAGE: a small number or the
// joaat of the language's code).
inline uint32_t joaat(const char* s)
{
    uint32_t h = 0;
    for (; *s; ++s) {
        char c = *s;
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
        h += static_cast<unsigned char>(c);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}

inline const char* language_code(int64_t game)
{
    switch (game) {
    case 0: return "en";
    case 1: return "fr";
    case 2: return "de";
    case 3: return "it";
    case 4: case 11: return "es";
    case 5: return "pt";
    case 6: return "pl";
    default: break;
    }
    const auto h = static_cast<uint32_t>(game);
    for (const char* code : {"en", "fr", "de", "it", "es", "pt", "pl"})
        if (h == joaat(code))
            return code;
    if (h == joaat("es-mx") || h == joaat("mx"))
        return "es";
    if (h == joaat("pt-br") || h == joaat("br"))
        return "pt";
    return "en";
}

inline const char* tab_name(const std::string& lang)
{
    if (lang == "de") return "Mod-Einstellungen";
    if (lang == "fr") return "Paramètres des mods";
    if (lang == "es") return "Ajustes de mods";
    if (lang == "it") return "Impostazioni mod";
    if (lang == "pt") return "Configurações de mods";
    if (lang == "pl") return "Ustawienia modów";
    return "Mod Settings";
}

// ------------------------------------------------------------------ the mods' switches

struct Row {
    std::string mod;
    std::string key;
    const char* label = "";
    bool on = false;
    bool live = false; // offered now (a slot stays its switch's for good; gone ones are not shown)
};

struct Section {
    uint32_t header = 0;
    std::vector<std::size_t> slots;
};

class Registry {
public:
    // An offer from a mod (the event's JSON). False when it makes no sense.
    bool offer(const std::string& payload)
    {
        Json j;
        if (!JsonReader(payload).read(j) || j.t != Json::T::Obj)
            return false;
        const std::string id = j.str("id");
        const Json* rows = j.get("rows");
        if (id.empty() || id.size() > kMaxText || !rows || (rows->t != Json::T::Arr && rows->t != Json::T::Obj))
            return false;
        std::string title = j.str("title");
        if (title.empty())
            title = id;
        std::lock_guard<std::mutex> g(m_);
        std::size_t mod = mods_.size();
        for (std::size_t i = 0; i < mods_.size(); ++i)
            if (mods_[i].id == id)
                mod = i;
        if (mod == mods_.size()) {
            if (mods_.size() >= kMaxMods)
                return false;
            mods_.push_back(Mod{id, nullptr, {}, false});
        }
        Mod& md = mods_[mod];
        md.title = intern(cut(title));
        md.live = true;
        for (const std::size_t s : md.slots)
            rows_[s].live = false;
        md.slots.clear();
        // Luau sends a list as a JSON array; an empty table may come as {}, a list perhaps as {"1":..,"2":..}
        std::vector<const Json*> list;
        if (rows->t == Json::T::Arr) {
            for (const Json& r : rows->a)
                list.push_back(&r);
        } else {
            std::vector<std::pair<double, const Json*>> keyed;
            for (const auto& kv : rows->o) {
                char* end = nullptr;
                const double n = std::strtod(kv.first.c_str(), &end);
                if (end && *end == 0 && !kv.first.empty())
                    keyed.emplace_back(n, &kv.second);
            }
            std::sort(keyed.begin(), keyed.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            for (const auto& k : keyed)
                list.push_back(k.second);
        }
        {
            for (const Json* rp : list) {
                const Json& r = *rp;
                if (r.t != Json::T::Obj)
                    continue;
                const std::string key = r.str("key");
                if (key.empty() || key.size() > kMaxText)
                    continue;
                std::string label = r.str("label");
                if (label.empty())
                    label = key;
                const Json* on = r.get("on");
                const std::size_t slot = slot_of(id, key);
                if (slot == kMaxSlots)
                    continue;
                Row& row = rows_[slot];
                row.label = intern(cut(label));
                row.on = on && on->t == Json::T::Bool && on->b;
                row.live = true;
                bool dup = false;
                for (const std::size_t s : md.slots)
                    dup = dup || s == slot;
                if (!dup)
                    md.slots.push_back(slot);
            }
        }
        ++generation_;
        return true;
    }

    bool gone(const std::string& payload)
    {
        Json j;
        if (!JsonReader(payload).read(j))
            return false;
        const std::string id = j.str("id");
        std::lock_guard<std::mutex> g(m_);
        for (Mod& md : mods_) {
            if (md.id == id && md.live) {
                md.live = false;
                for (const std::size_t s : md.slots)
                    rows_[s].live = false;
                md.slots.clear();
                ++generation_;
                return true;
            }
        }
        return false;
    }

    // The tab's sections, in the order the mods came; mods without switches are left out.
    std::vector<Section> sections()
    {
        std::lock_guard<std::mutex> g(m_);
        std::vector<Section> out;
        for (std::size_t i = 0; i < mods_.size(); ++i) {
            const Mod& md = mods_[i];
            if (!md.live || md.slots.empty())
                continue;
            out.push_back(Section{kHeaderBase + static_cast<uint32_t>(i), md.slots});
        }
        return out;
    }

    bool any()
    {
        return !sections().empty();
    }

    Row row(std::size_t slot)
    {
        std::lock_guard<std::mutex> g(m_);
        return slot < rows_.size() ? rows_[slot] : Row{};
    }

    // The player switched: the new value, and the event for the mod ("" when the slot is not a live one).
    std::string flip(std::size_t slot, bool on)
    {
        std::lock_guard<std::mutex> g(m_);
        if (slot >= rows_.size() || !rows_[slot].live)
            return {};
        rows_[slot].on = on;
        return "{\"id\":" + json_quote(rows_[slot].mod) + ",\"key\":" + json_quote(rows_[slot].key) +
               ",\"on\":" + (on ? "true" : "false") + "}";
    }

    void set_language(const std::string& lang)
    {
        std::lock_guard<std::mutex> g(m_);
        if (lang == lang_)
            return;
        lang_ = lang;
        ++generation_;
    }

    // The words for one of our text ids (the label's generation bit ignored), or nullptr for the game's own.
    const char* text(uint32_t hash)
    {
        if (hash == kTabId || hash == kTabTitle) {
            std::lock_guard<std::mutex> g(m_);
            return intern(tab_name(lang_));
        }
        const uint32_t high = hash >> 16;
        if (high != (kHeaderBase >> 16) && high != (kLabelBase >> 16))
            return nullptr;
        const std::size_t low = hash & 0x7FFFu;
        std::lock_guard<std::mutex> g(m_);
        if (high == (kHeaderBase >> 16))
            return low < mods_.size() ? mods_[low].title : nullptr;
        const std::size_t slot = low / 2;
        if (slot >= rows_.size())
            return nullptr;
        return (low % 2 == 0) ? rows_[slot].label : "";
    }

    uint32_t generation() const { return generation_; }

private:
    struct Mod {
        std::string id;
        const char* title;
        std::vector<std::size_t> slots;
        bool live;
    };

    static std::string cut(const std::string& s)
    {
        if (s.size() <= kMaxText)
            return s;
        std::size_t n = kMaxText;
        while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80)
            --n; // not inside a UTF-8 letter
        return s.substr(0, n);
    }

    // Words handed to the game stay where they are for the life of the process.
    const char* intern(const std::string& s)
    {
        return strings_.insert(s).first->c_str();
    }

    std::size_t slot_of(const std::string& mod, const std::string& key)
    {
        const auto k = std::make_pair(mod, key);
        const auto it = slot_by_key_.find(k);
        if (it != slot_by_key_.end())
            return it->second;
        if (rows_.size() >= kMaxSlots)
            return kMaxSlots;
        rows_.push_back(Row{mod, key, "", false, false});
        slot_by_key_[k] = rows_.size() - 1;
        return rows_.size() - 1;
    }

    std::mutex m_;
    std::vector<Mod> mods_;
    std::vector<Row> rows_;
    std::map<std::pair<std::string, std::string>, std::size_t> slot_by_key_;
    std::set<std::string> strings_;
    std::string lang_ = "en";
    uint32_t generation_ = 0;
};

} // namespace tab
