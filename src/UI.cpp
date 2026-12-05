#include "UI.h"

#include "Logic.h"
#include "SKSEMenuFramework.h"
#include "Settings.h"

namespace UI {

    namespace {
        bool g_dirty{false};

        void Tip(const char* a_text) {
            if (ImGuiMCP::IsItemHovered()) ImGuiMCP::SetTooltip("%s", a_text);
        }

        // Each helper marks the settings dirty and re-validates on change.
        void Changed() {
            Settings::Sanitize();
            g_dirty = true;
        }

        void Check(const char* a_label, bool* a_value, const char* a_tip) {
            if (ImGuiMCP::Checkbox(a_label, a_value)) Changed();
            Tip(a_tip);
        }

        void SliderF(const char* a_label, float* a_value, float a_min, float a_max, const char* a_fmt, const char* a_tip) {
            if (ImGuiMCP::SliderFloat(a_label, a_value, a_min, a_max, a_fmt)) Changed();
            Tip(a_tip);
        }

        void SliderI(const char* a_label, int* a_value, int a_min, int a_max, const char* a_fmt, const char* a_tip) {
            if (ImGuiMCP::SliderInt(a_label, a_value, a_min, a_max, a_fmt)) Changed();
            Tip(a_tip);
        }

        void SaveBar() {
            ImGuiMCP::Separator();
            if (ImGuiMCP::Button("Save to INI")) {
                Settings::Save();
                g_dirty = false;
            }
            ImGuiMCP::SameLine();
            if (ImGuiMCP::Button("Reset to defaults")) {
                Settings::ResetToDefaults();
                g_dirty = true;
            }
            ImGuiMCP::SameLine();
            if (g_dirty) {
                ImGuiMCP::TextDisabled("Unsaved changes (saved automatically when this menu closes)");
            } else {
                ImGuiMCP::TextDisabled("Saved");
            }
        }

        void __stdcall RenderGeneral() {
            auto& c = Settings::Get();

            ImGuiMCP::SeparatorText("Mini games");
            Check("Enable Rune It", &c.enabled, "Off = the vanilla enchanting table, no mini games.");
            Check("Rune Rings when enchanting", &c.enchantGame, "The mini game that decides the quality of a new enchantment.");
            Check("Unweave Threads when disenchanting", &c.disenchantGame, "The mini game that decides what you get from disenchanting.");

            ImGuiMCP::SeparatorText("Feel");
            SliderF("Game speed", &c.gameSpeed, 0.5f, 1.5f, "%.2fx", "Slower is more forgiving, faster is harder.");
            SliderF("Difficulty offset", &c.difficultyOffset, -0.3f, 0.3f, "%+.2f",
                    "Added to the computed difficulty. Difficulty rises with enchantment strength and falls with your Enchanting skill.");
            Check("Show hints", &c.showHints, "Show the controls and the perfect-window guide inside the mini games.");
            Check("Hide vanilla menu during mini game", &c.hideVanillaMenu,
                  "Hides the vanilla enchanting menu (and its item preview) while a mini game is open, so the mini game is always on top. It is shown again afterwards.");

            ImGuiMCP::SeparatorText("Troubleshooting");
            Check("Debug logging", &c.debugLog, "Writes the difficulty and score of every craft to RuneIt.log.");

            SaveBar();
        }

        void TierRow(const char* a_label, float* a_min, float* a_mult, int a_id) {
            ImGuiMCP::PushID(a_id);
            ImGuiMCP::Text("%s", a_label);
            ImGuiMCP::SameLine(150.0f);
            ImGuiMCP::PushItemWidth(180.0f);
            SliderF("##min", a_min, 0.0f, 1.0f, "min score %.2f", "Minimum mini game score (0 to 1) needed for this tier.");
            ImGuiMCP::SameLine();
            SliderF("##mult", a_mult, 0.1f, 3.0f, "strength x%.2f", "Multiplier applied to the effect magnitudes of the new enchantment.");
            ImGuiMCP::PopItemWidth();
            ImGuiMCP::PopID();
        }

        void __stdcall RenderEnchanting() {
            auto& c = Settings::Get();

            ImGuiMCP::SeparatorText("Result tiers (Rune Rings)");
            ImGuiMCP::TextWrapped("%s", "Score below the Flawed minimum is a failed enchantment. Each tier multiplies the magnitude of the new enchantment's effects. Charge and soul gem use are unchanged.");
            ImGuiMCP::Spacing();
            ImGuiMCP::Text("%s", "Failed");
            ImGuiMCP::SameLine(150.0f);
            ImGuiMCP::TextDisabled("below the Flawed minimum");
            TierRow("Flawed", &c.flawedMin, &c.flawedMult, 1);
            TierRow("Standard", &c.standardMin, &c.standardMult, 2);
            TierRow("Fine", &c.fineMin, &c.fineMult, 3);
            TierRow("Superior", &c.superiorMin, &c.superiorMult, 4);
            TierRow("Masterwork", &c.masterworkMin, &c.masterworkMult, 5);

            ImGuiMCP::SeparatorText("When it fails");
            if (ImGuiMCP::Combo("##failure", &c.failureMode, "Nothing is lost\0Soul gem is lost\0Soul gem and item are lost\0")) Changed();
            Tip("Lost items are removed after the crafting menu closes.");

            SaveBar();
        }

        void __stdcall RenderDisenchanting() {
            auto& c = Settings::Get();

            ImGuiMCP::SeparatorText("Result tiers (Unweave Threads)");
            ImGuiMCP::TextWrapped("%s", "Disenchanting always destroys the item, as in vanilla. The tier decides whether you learn the enchantment and what you get back.");
            ImGuiMCP::Spacing();
            SliderF("Partial from", &c.partialMin, 0.0f, 1.0f, "score %.2f", "Below this is a Backlash.");
            SliderF("Clean from", &c.cleanMin, 0.0f, 1.0f, "score %.2f", "Clean: you learn the enchantment and gain bonus experience.");
            SliderF("Perfect from", &c.perfectMin, 0.0f, 1.0f, "score %.2f", "Perfect: bonus experience, an empty soul gem, and a chance to keep the item.");

            ImGuiMCP::SeparatorText("Backlash");
            Check("Still learn the enchantment (forgiving)", &c.backlashLearns,
                  "Off (default): a backlash destroys the item and you do NOT learn the enchantment.");
            SliderF("Health lost", &c.backlashDamagePct, 0.0f, 50.0f, "%.0f%% of max health", "Never lethal. 0 disables the damage.");

            ImGuiMCP::SeparatorText("Rewards");
            SliderF("Clean bonus XP", &c.cleanXP, 0.0f, 2.0f, "%.2f", "Extra Enchanting experience on a Clean unweave.");
            SliderF("Perfect bonus XP", &c.perfectXP, 0.0f, 2.0f, "%.2f", "Extra Enchanting experience on a Perfect unweave.");
            Check("Perfect returns an empty soul gem", &c.perfectReturnsGem, "The gem size depends on how strong the enchantment was.");
            SliderI("Largest gem returned", &c.maxGemLevel, 1, 5, "size %d (1 petty, 5 grand)", "Caps the size of the returned soul gem.");

            ImGuiMCP::SeparatorText("Keeping the item (Perfect only)");
            {
                // Stored as 0..1 in the INI, edited as 0..100 here (a 0..1 slider with "%.0f%%" could only show 0% or 1%).
                float pct = c.keepChance * 100.0f;
                if (ImGuiMCP::SliderFloat("Chance to keep", &pct, 0.0f, 100.0f, "%.0f%%")) {
                    c.keepChance = pct / 100.0f;
                    Changed();
                }
                Tip("Rolled after a Perfect unweave. 0 disables it.");
            }
            if (ImGuiMCP::Combo("##keepmode", &c.keepMode, "Item returns without its enchantment\0Item returns intact\0")) Changed();
            Tip("Intact keeps the enchantment too, so you duplicate it. Keep the chance low if you use that.");
            ImGuiMCP::TextDisabled("Premade enchanted items come back as their plain base version (if the game links one), otherwise only with 'intact'.");

            SaveBar();
        }

        void __stdcall RenderAbout() {
            ImGuiMCP::SeparatorText("Rune It");
            ImGuiMCP::TextWrapped("%s", "Rune Rings decide the quality of a new enchantment. Unweave Threads decide what you keep when you disenchant.");
            ImGuiMCP::Spacing();
            ImGuiMCP::Text("%s", "Rune Rings: Space, Enter, E or click locks the current ring when its gap meets the marker.");
            ImGuiMCP::Text("%s", "Unweave Threads: click a thread or press its number at its brightest. Esc cancels (nothing is consumed).");
            ImGuiMCP::Spacing();
            ImGuiMCP::TextDisabled("Settings file: Data/SKSE/Plugins/RuneIt.ini");
            ImGuiMCP::TextDisabled("Requires Magelight UI. Without it the vanilla enchanting table is used.");
        }

        void __stdcall OnMenuEvent(SKSEMenuFramework::Model::EventType a_type) {
            if (a_type == SKSEMenuFramework::Model::kCloseMenu && g_dirty) {
                Settings::Save();
                g_dirty = false;
            }
        }
    }  // namespace

    void Register() {
        if (!SKSEMenuFramework::IsInstalled()) {
            logger::info("SKSE Menu Framework not found; settings are available in RuneIt.ini only.");
            return;
        }
        SKSEMenuFramework::SetSection("Rune It");
        SKSEMenuFramework::AddSectionItem("General", RenderGeneral);
        SKSEMenuFramework::AddSectionItem("Enchanting", RenderEnchanting);
        SKSEMenuFramework::AddSectionItem("Disenchanting", RenderDisenchanting);
        SKSEMenuFramework::AddSectionItem("About", RenderAbout);
        SKSEMenuFramework::AddEvent(OnMenuEvent, 0.0f);
        logger::info("Registered the Rune It pages in SKSE Menu Framework.");
    }

}  // namespace UI
