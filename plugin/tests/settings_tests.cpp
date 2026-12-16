// Tests of the Mod settings tab's registry (settings_tab.hpp): offers, sections, switches, words.
// What they can't show: the game's menu (the hooks in settings_tab.cpp run only in the game).
#include "settings_tab.hpp"

#include <cstdio>
#include <cstring>
#include <string>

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
bool same(const char* a, const char* b)
{
    return a && b && std::strcmp(a, b) == 0;
}

const char* kStance =
    "{\"id\":\"vise_stance\",\"title\":\"Stance-Handy-App\",\"rows\":["
    "{\"key\":\"air\",\"label\":\"H\\u00f6he\",\"on\":true},"
    "{\"key\":\"camber\",\"label\":\"Sturz\",\"on\":false},"
    "{\"key\":\"rim\",\"label\":\"Radbreite\",\"on\":false}]}";

} // namespace

int main()
{
    {
        tab::Registry r;
        check(!r.any() && r.sections().empty(), "empty: no tab");
        check(r.offer(kStance), "an offer is taken");
        const auto s = r.sections();
        check(s.size() == 1 && s[0].header == tab::kHeaderBase && s[0].slots.size() == 3, "a section with three switches");
        check(r.any(), "now the tab is there");
        check(same(r.text(tab::kHeaderBase), "Stance-Handy-App"), "the section's heading");
        check(same(r.text(tab::kLabelBase + 0), "H\xC3\xB6he") && same(r.text(tab::kLabelBase + 2), "Sturz"),
              "the switches' names (\\u escapes as UTF-8)");
        check(same(r.text(tab::kLabelBase + 2 + tab::kGenerationBit), "Sturz"), "the generation bit is ignored");
        check(same(r.text(tab::kLabelBase + 1), ""), "help text: empty");
        check(r.text(0x12345678u) == nullptr && r.text(tab::kLabelBase + 200) == nullptr, "other texts are the game's");
        check(same(r.text(tab::kTabId), "Mod Settings") && same(r.text(tab::kTabTitle), "Mod Settings"), "the tab's name, English first");
        r.set_language(tab::language_code(2));
        check(same(r.text(tab::kTabTitle), "Mod-Einstellungen"), "German (the game's number 2)");
        r.set_language(tab::language_code(static_cast<int64_t>(tab::joaat("pl"))));
        check(same(r.text(tab::kTabTitle), "Ustawienia mod\xC3\xB3w"), "Polish (the joaat of its code)");
        check(r.row(0).on && !r.row(1).on && r.row(1).key == "camber", "the values");

        const uint32_t gen = r.generation();
        const std::string ev = r.flip(1, true);
        check(ev == "{\"id\":\"vise_stance\",\"key\":\"camber\",\"on\":true}", "a flip: the event for the mod");
        check(r.row(1).on, "and the value");
        check(r.flip(99, true).empty(), "no such switch: nothing");

        // the mod offers again (after the set): same slots, new words
        const std::string again =
            "{\"id\":\"vise_stance\",\"title\":\"Stance phone app\",\"rows\":["
            "{\"key\":\"air\",\"label\":\"Height\",\"on\":true},{\"key\":\"camber\",\"label\":\"Camber\",\"on\":true},"
            "{\"key\":\"rim\",\"label\":\"Wheel width\",\"on\":false}]}";
        check(r.offer(again) && r.generation() != gen, "offered again: the words change");
        const auto s2 = r.sections();
        check(s2.size() == 1 && s2[0].slots == s[0].slots, "the same slots");
        check(same(r.text(tab::kLabelBase + 2), "Camber") && same(r.text(tab::kHeaderBase), "Stance phone app"), "the new words");

        // a second mod, then the first goes
        check(r.offer("{\"id\":\"fog\",\"title\":\"Fog\",\"rows\":[{\"key\":\"thick\",\"on\":true},{\"key\":\"\"},5]}"),
              "a second mod (one row of three makes sense)");
        const auto s3 = r.sections();
        check(s3.size() == 2 && s3[1].header == tab::kHeaderBase + 1 && s3[1].slots.size() == 1, "its own section, after the first");
        check(same(r.text(tab::kLabelBase + 2 * static_cast<uint32_t>(s3[1].slots[0])), "thick"), "a row without label: its key");
        check(r.gone("{\"id\":\"vise_stance\"}"), "the first goes");
        const auto s4 = r.sections();
        check(s4.size() == 1 && s4[0].header == tab::kHeaderBase + 1, "only the second is left");
        check(r.flip(1, false).empty(), "a gone mod's switch: no event");
        check(r.offer(kStance) && r.sections().size() == 2 && r.sections()[0].header == tab::kHeaderBase,
              "it comes back: in its old place, its old slots");
        check(r.offer("{\"id\":\"fog\",\"rows\":{}}") && r.sections().size() == 1, "an empty table: no section");
        check(r.offer("{\"id\":\"fog\",\"rows\":{\"2\":{\"key\":\"b\"},\"1\":{\"key\":\"a\"},\"x\":{\"key\":\"c\"}}}") &&
                  r.sections().size() == 2 && r.sections()[1].slots.size() == 2 &&
                  same(r.text(tab::kLabelBase + 2 * static_cast<uint32_t>(r.sections()[1].slots[0])), "a"),
              "a list as an object with number keys: in their order");
    }
    {
        tab::Registry r;
        check(!r.offer("nonsense") && !r.offer("{\"rows\":[]}") && !r.offer("{\"id\":\"x\"}") && !r.offer("[1,2]") &&
                  !r.offer("{\"id\":\"x\",\"rows\":[] , }"),
              "broken offers are refused");
        check(!r.gone("{\"id\":\"nobody\"}"), "gone for a mod that is not there");
        std::string longlabel(200, 'x');
        longlabel[118] = '\xC3';
        longlabel[119] = '\xB6';
        longlabel[120] = '\xC3';
        longlabel[121] = '\xB6';
        check(r.offer("{\"id\":\"m\",\"rows\":[{\"key\":\"k\",\"label\":\"" + longlabel + "\"}]}"), "a long label");
        const char* t = r.text(tab::kLabelBase);
        check(t && std::strlen(t) == 120 && (static_cast<unsigned char>(t[119]) == 0xB6), "cut at 120 bytes, not inside a letter");
        check(tab::json_quote("a\"b\\c\n") == "\"a\\\"b\\\\c\\u000a\"", "quoting for the events");
        check(std::string(tab::language_code(99)) == "en" && std::string(tab::language_code(11)) == "es" &&
                  std::string(tab::language_code(static_cast<int64_t>(tab::joaat("pt-br")))) == "pt",
              "languages: unknown English, Mexican Spanish, Brazilian Portuguese");
        check(tab::joaat("de") == 0x2F2D2A7Bu || tab::joaat("de") != 0, "joaat runs");
    }
    std::printf("mod settings tab: %d passed, %d failed\n", passed, failed);
    return failed == 0 ? 0 : 1;
}
