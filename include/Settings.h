#pragma once
#include <array>

namespace Settings {

    struct Config {
        // ---- General
        bool  enabled{true};
        bool  enchantGame{true};
        bool  disenchantGame{true};
        float gameSpeed{1.0f};         // 0.5 .. 1.5, multiplies mini game speed
        float difficultyOffset{0.0f};  // -0.3 .. +0.3, added to the computed difficulty
        bool  showHints{true};
        bool  hideVanillaMenu{true};   // hide the vanilla enchanting menu while a mini game runs (keeps the mini game on top)
        bool  debugLog{false};

        // ---- Enchanting: minimum score per tier and the strength multiplier it grants
        float flawedMin{0.30f};
        float standardMin{0.55f};
        float fineMin{0.75f};
        float superiorMin{0.90f};
        float masterworkMin{0.97f};

        float flawedMult{0.85f};
        float standardMult{1.00f};
        float fineMult{1.15f};
        float superiorMult{1.30f};
        float masterworkMult{1.50f};

        int failureMode{1};  // 0 = nothing lost, 1 = soul gem lost, 2 = soul gem and item lost

        // ---- Disenchanting
        float partialMin{0.35f};
        float cleanMin{0.65f};
        float perfectMin{0.90f};

        bool  backlashLearns{false};        // forgiving mode: still learn the enchantment on backlash
        float backlashDamagePct{10.0f};     // % of max health lost on backlash (never lethal)
        float cleanXP{0.15f};               // bonus Enchanting XP on Clean
        float perfectXP{0.30f};             // bonus Enchanting XP on Perfect
        bool  perfectReturnsGem{true};      // Perfect returns an empty soul gem
        int   maxGemLevel{3};               // 1 petty .. 5 grand
        float keepChance{0.25f};            // chance to keep the item on a Perfect unweave
        int   keepMode{0};                  // 0 = keep item without its enchantment, 1 = keep intact

        [[nodiscard]] std::array<float, 5> EnchantMins() const {
            return {flawedMin, standardMin, fineMin, superiorMin, masterworkMin};
        }
        [[nodiscard]] std::array<float, 5> EnchantMults() const {
            return {flawedMult, standardMult, fineMult, superiorMult, masterworkMult};
        }
        [[nodiscard]] std::array<float, 3> DisenchantMins() const { return {partialMin, cleanMin, perfectMin}; }
    };

    inline constexpr const char* kIniPath = "Data/SKSE/Plugins/RuneIt.ini";

    Config& Get();
    void    Load();
    void    Save();
    void    ResetToDefaults();
    void    Sanitize();  // clamps values and orders thresholds; call after any edit

}  // namespace Settings
