#pragma once
// Pure game-independent rules: tier mapping and difficulty formulas.
// Kept free of Skyrim/CommonLib headers so it can be unit-tested on any compiler.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace Logic {

    // ---------------------------------------------------------------- tiers
    enum class EnchantTier : int { Failed = 0, Flawed, Standard, Fine, Superior, Masterwork };
    enum class DisenchantTier : int { Backlash = 0, Partial, Clean, Perfect };

    struct TierName {
        const char* id;
        const char* label;
    };

    inline constexpr std::array<TierName, 6> kEnchantTierNames{{
        {"failed", "Failed"},
        {"flawed", "Flawed"},
        {"standard", "Standard"},
        {"fine", "Fine"},
        {"superior", "Superior"},
        {"masterwork", "Masterwork"},
    }};

    inline constexpr std::array<TierName, 4> kDisenchantTierNames{{
        {"backlash", "Backlash"},
        {"partial", "Partial"},
        {"clean", "Clean"},
        {"perfect", "Perfect"},
    }};

    // mins[i] is the minimum score for tier i+1 (flawed, standard, fine, superior, masterwork).
    // Scores below mins[0] are a failure.
    inline EnchantTier EnchantTierFromScore(float score, const std::array<float, 5>& mins) {
        int tier = 0;
        for (std::size_t i = 0; i < mins.size(); ++i) {
            if (score >= mins[i]) tier = static_cast<int>(i) + 1;
        }
        return static_cast<EnchantTier>(tier);
    }

    // mins[i] is the minimum score for tier i+1 (partial, clean, perfect).
    inline DisenchantTier DisenchantTierFromScore(float score, const std::array<float, 3>& mins) {
        int tier = 0;
        for (std::size_t i = 0; i < mins.size(); ++i) {
            if (score >= mins[i]) tier = static_cast<int>(i) + 1;
        }
        return static_cast<DisenchantTier>(tier);
    }

    // Makes a threshold list strictly usable: clamped to [0,1] and non-decreasing.
    template <std::size_t N>
    inline void MakeMonotonic(std::array<float, N>& v) {
        float prev = 0.0f;
        for (auto& x : v) {
            x = std::clamp(x, 0.0f, 1.0f);
            x = std::max(x, prev);
            prev = x;
        }
    }

    // ----------------------------------------------------------- difficulty
    inline float Clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

    // magFrac: mean of (slider magnitude / max magnitude) over the chosen effects, 0..1
    // effectCount: number of effects being imbued (1 or 2)
    // gemLevel: 1 (petty) .. 5 (grand)
    // skill: Enchanting skill level 0..100
    // offset: user difficulty offset from the settings menu
    inline float EnchantDifficulty(float magFrac, int effectCount, int gemLevel, float skill, float offset) {
        const float extraEffects = static_cast<float>(std::max(effectCount, 1) - 1);
        const float gem = static_cast<float>(std::clamp(gemLevel, 1, 5) - 1);
        const float d = 0.30f + 0.32f * Clamp01(magFrac) + 0.06f * extraEffects + 0.02f * gem -
                        0.30f * std::clamp(skill, 0.0f, 100.0f) / 100.0f + offset;
        return Clamp01(d);
    }

    // 0..1 "how powerful is this enchantment", from the summed gold cost of its effects.
    inline float StrengthFromCost(float totalCost) {
        if (totalCost <= 0.0f) return 0.0f;
        return Clamp01(std::log10(1.0f + totalCost) / 3.0f);
    }

    inline float DisenchantDifficulty(float strength, float skill, float offset) {
        const float d = 0.25f + 0.50f * Clamp01(strength) - 0.25f * std::clamp(skill, 0.0f, 100.0f) / 100.0f + offset;
        return Clamp01(d);
    }

    // Soul gem size (1 petty .. 5 grand) handed back by a perfect unweave.
    inline int GemLevelForStrength(float strength, int maxLevel) {
        const int lvl = 1 + static_cast<int>(Clamp01(strength) * 5.0f);
        return std::clamp(lvl, 1, std::clamp(maxLevel, 1, 5));
    }

}  // namespace Logic
