#include "SettingsMenu.h"

#include "SettingsPage.h"
#include "Settings.h"

// Rune It's pages on the shared Magelight settings menu (SettingsPage), opened from Risa's All In One Menu.
// Same settings as the SKSE Menu Framework pages in UI.cpp; every change is saved to RuneIt.ini at once.
namespace SettingsMenu {

    namespace {
        namespace SP = SettingsPage;

        // maxGemLevel is 1 (petty) .. 5 (grand); the page counts options from 0
        SP::Item GemChoice(int& a_level) {
            auto it = SP::Choice("maxGemLevel", "Largest gem returned", a_level, {"Petty", "Lesser", "Common", "Greater", "Grand"},
                                 "Caps the size of the returned soul gem.");
            int* p = &a_level;
            it.get = [p] { return SP::json(std::clamp(*p, 1, 5) - 1); };
            it.set = [p](const SP::json& v) { *p = v.get<int>() + 1; };
            return it;
        }

        std::vector<SP::Page> Build() {
            auto& c = Settings::Get();
            std::vector<SP::Page> pages;

            pages.push_back({"General", {
                SP::Header("Mini games"),
                SP::Toggle("enabled", "Enable Rune It", c.enabled, "Off = the vanilla enchanting table, no mini games."),
                SP::Toggle("enchantGame", "Rune Rings when enchanting", c.enchantGame, "The mini game that decides the quality of a new enchantment."),
                SP::Toggle("disenchantGame", "Unweave Threads when disenchanting", c.disenchantGame, "The mini game that decides what you get from disenchanting."),
                SP::Header("Feel"),
                SP::SliderF("gameSpeed", "Game speed", c.gameSpeed, 0.5, 1.5, 0.05, 2, "x", "Slower is more forgiving, faster is harder."),
                SP::SliderF("difficultyOffset", "Difficulty offset", c.difficultyOffset, -0.3, 0.3, 0.01, 2, "",
                            "Added to the computed difficulty. Difficulty rises with enchantment strength and falls with your Enchanting skill."),
                SP::Toggle("showHints", "Show hints", c.showHints, "Show the controls and the perfect-window guide inside the mini games."),
                SP::Toggle("hideVanillaMenu", "Hide vanilla menu during mini game", c.hideVanillaMenu,
                           "Hides the vanilla enchanting menu and its item preview while a mini game is open, so the mini game is always on top."),
                SP::Header("Troubleshooting"),
                SP::Toggle("debugLog", "Debug logging", c.debugLog, "Writes the difficulty and score of every craft to RuneIt.log."),
                SP::Header("Defaults"),
                SP::Button("reset", "Reset to defaults", [] { Settings::ResetToDefaults(); }, "Puts every Rune It setting back to its default.", true),
            }});

            pages.push_back({"Enchanting", {
                SP::Header("Result tiers (Rune Rings)"),
                SP::Note("A score below the Flawed minimum fails the enchantment. Each tier multiplies the magnitude of the new "
                         "enchantment's effects; charge and soul gem use are unchanged. Minimums are kept in order automatically."),
                SP::SliderF("flawedMin", "Flawed: minimum score", c.flawedMin, 0.0, 1.0, 0.01, 2),
                SP::SliderF("flawedMult", "Flawed: strength", c.flawedMult, 0.1, 3.0, 0.05, 2, "x"),
                SP::SliderF("standardMin", "Standard: minimum score", c.standardMin, 0.0, 1.0, 0.01, 2),
                SP::SliderF("standardMult", "Standard: strength", c.standardMult, 0.1, 3.0, 0.05, 2, "x"),
                SP::SliderF("fineMin", "Fine: minimum score", c.fineMin, 0.0, 1.0, 0.01, 2),
                SP::SliderF("fineMult", "Fine: strength", c.fineMult, 0.1, 3.0, 0.05, 2, "x"),
                SP::SliderF("superiorMin", "Superior: minimum score", c.superiorMin, 0.0, 1.0, 0.01, 2),
                SP::SliderF("superiorMult", "Superior: strength", c.superiorMult, 0.1, 3.0, 0.05, 2, "x"),
                SP::SliderF("masterworkMin", "Masterwork: minimum score", c.masterworkMin, 0.0, 1.0, 0.01, 2),
                SP::SliderF("masterworkMult", "Masterwork: strength", c.masterworkMult, 0.1, 3.0, 0.05, 2, "x"),
                SP::Header("When it fails"),
                SP::Choice("failureMode", "Lost on a failed enchantment", c.failureMode,
                           {"Nothing", "Soul gem", "Soul gem and item"}, "Lost items are removed after the crafting menu closes."),
            }});

            pages.push_back({"Disenchanting", {
                SP::Header("Result tiers (Unweave Threads)"),
                SP::Note("Disenchanting always destroys the item, as in vanilla. The tier decides whether you learn the "
                         "enchantment and what you get back."),
                SP::SliderF("partialMin", "Partial from", c.partialMin, 0.0, 1.0, 0.01, 2, "", "Below this is a Backlash."),
                SP::SliderF("cleanMin", "Clean from", c.cleanMin, 0.0, 1.0, 0.01, 2, "", "Clean: you learn the enchantment and gain bonus experience."),
                SP::SliderF("perfectMin", "Perfect from", c.perfectMin, 0.0, 1.0, 0.01, 2, "",
                            "Perfect: bonus experience, an empty soul gem and a chance to keep the item."),
                SP::Header("Backlash"),
                SP::Toggle("backlashLearns", "Still learn the enchantment (forgiving)", c.backlashLearns,
                           "Off: a backlash destroys the item and you do not learn the enchantment."),
                SP::SliderF("backlashDamagePct", "Health lost", c.backlashDamagePct, 0.0, 50.0, 1.0, 0, "%",
                            "Percent of max health. Never lethal. 0 turns the damage off."),
                SP::Header("Rewards"),
                SP::SliderF("cleanXP", "Clean bonus XP", c.cleanXP, 0.0, 2.0, 0.01, 2, "", "Extra Enchanting experience on a Clean unweave."),
                SP::SliderF("perfectXP", "Perfect bonus XP", c.perfectXP, 0.0, 2.0, 0.01, 2, "", "Extra Enchanting experience on a Perfect unweave."),
                SP::Toggle("perfectReturnsGem", "Perfect returns an empty soul gem", c.perfectReturnsGem, "The gem size depends on how strong the enchantment was."),
                GemChoice(c.maxGemLevel),
                SP::Header("Keeping the item (Perfect only)"),
                SP::SliderF("keepChance", "Chance to keep", c.keepChance, 0.0, 1.0, 0.01, 0, "%", "Rolled after a Perfect unweave. 0 turns it off.", 100.0),
                SP::Choice("keepMode", "Kept item", c.keepMode, {"Without its enchantment", "Intact"},
                           "Intact keeps the enchantment too, so you duplicate it. Keep the chance low if you use that."),
            }});

            pages.push_back({"About", {
                SP::Header("Rune It"),
                SP::Note("Rune Rings decide the quality of a new enchantment. Unweave Threads decide what you keep when you disenchant."),
                SP::Note("Rune Rings: Space, Enter, E or a click locks the current ring when its gap meets the marker."),
                SP::Note("Unweave Threads: click a thread or press its number at its brightest. Esc cancels; nothing is consumed."),
                SP::Note("Settings are saved to Data/SKSE/Plugins/RuneIt.ini as you change them. Requires Magelight UI."),
            }});
            return pages;
        }
    }  // namespace

    void Setup() {
        SP::Spec s;
        s.magelightModId = "RuneIt.Settings";
        s.risaMenuId = "kuroishitam.RuneIt.Settings";
        s.title = "Rune It";
        s.subtitle = "Enchanting mini games";
        s.modFolder = "RuneIt";
        s.settingsFile = Settings::kIniPath;
        s.iconCodepoint = 0xf72b;  // fa-wand-sparkles
        s.accent = "#8fb7ff";
        s.build = &Build;
        s.commit = [] {
            Settings::Sanitize();
            Settings::Save();
        };
        SP::Setup(std::move(s));
    }

}  // namespace SettingsMenu
