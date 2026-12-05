#pragma once
// SettingsPage: an in-game settings menu on a Magelight UI page, opened from Risa's All In One Menu.
//
// Shared by Forge It, Brew It and Rune It (the same two files in each project). A mod describes its
// settings as pages of items bound to its own config values; this module draws them on
// Data/Magelight/<Mod>/views/settings/index.html, applies every change on the game thread, and calls the
// mod's commit() after each one, which clamps the values and saves them to the mod's settings file.
//
// Threads: Magelight JS listeners run on its render/page thread and Risa's callbacks on Risa's; both only
// copy what they got and hand it to the game thread with Magelight's PostGameTask. Everything else here
// runs on the game thread.
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace SettingsPage {

    using json = nlohmann::json;

    enum class Kind { Header, Note, Toggle, Slider, Choice, Button };

    struct Item {
        Kind        kind{Kind::Note};
        std::string id;      // unique within the menu (not needed for Header/Note)
        std::string label;
        std::string tip;     // shown under the control
        // Slider: the page shows value * scale with `decimals` places, then `unit` ("%", "x", " s" ...)
        double      min{0}, max{1}, step{0.01}, scale{1};
        int         decimals{2};
        std::string unit;
        bool        signedDisplay{false};       // "+0.10"
        std::vector<std::string> options;      // Choice
        std::function<json()>            get;   // current value (Toggle: bool, Slider: number, Choice: int)
        std::function<void(const json&)> set;   // apply a value from the page (already the right type)
        std::function<void()>            press; // Button
        bool        danger{false};             // Button drawn as destructive (asks for a second press)
    };

    struct Page {
        std::string       name;
        std::vector<Item> items;
    };

    struct Spec {
        std::string   magelightModId;  // own Magelight registration, e.g. "RuneIt.Settings" (<= 32 chars)
        std::string   risaMenuId;      // permanent Risa id, e.g. "kuroishitam.RuneIt.Settings"
        std::string   title;           // "Rune It"
        std::string   subtitle;        // short line under the title
        std::string   modFolder;       // Data/Magelight/<modFolder>/views/settings/index.html
        std::string   settingsFile;    // shown in the footer, e.g. "Data/SKSE/Plugins/RuneIt.ini"
        std::uint32_t iconCodepoint{0};  // Font Awesome 6 solid, for Risa's launcher
        std::string   accent;          // page colour, "#rrggbb"
        std::function<std::vector<Page>()> build;   // called whenever the page needs the schema or values
        std::function<void()>              commit;  // clamp + save; called after every change
        std::function<void()>              onClose; // optional
        bool rebuildOnChange{false};  // resend the whole schema after a change (items that appear/disappear, summaries)
    };

    // kPostLoad: registers the menu with Risa's All In One Menu (if installed).
    void Setup(Spec a_spec);
    // kDataLoaded (or later): registers with Magelight and creates the hidden view.
    void Init();

    void Open();    // game thread
    void Close();   // game thread
    bool IsOpen();

    // ---- builders (the bound value must outlive the menu, e.g. a member of the mod's settings singleton)
    Item Header(std::string a_label);
    Item Note(std::string a_text);
    Item Toggle(std::string a_id, std::string a_label, bool& a_value, std::string a_tip = {});
    Item SliderF(std::string a_id, std::string a_label, float& a_value, double a_min, double a_max, double a_step,
                 int a_decimals, std::string a_unit = {}, std::string a_tip = {}, double a_scale = 1.0);
    Item SliderI(std::string a_id, std::string a_label, int& a_value, int a_min, int a_max, std::string a_unit = {},
                 std::string a_tip = {}, int a_step = 1);
    Item Choice(std::string a_id, std::string a_label, int& a_value, std::vector<std::string> a_options,
                std::string a_tip = {});
    Item Button(std::string a_id, std::string a_label, std::function<void()> a_press, std::string a_tip = {},
                bool a_danger = false);

}  // namespace SettingsPage
