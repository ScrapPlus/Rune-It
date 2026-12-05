#include "Settings.h"

#include <SimpleIni.h>

#include "Logic.h"

namespace Settings {

    namespace {
        Config g_cfg;

    }  // namespace

    Config& Get() { return g_cfg; }

    void Sanitize() {
        auto& c = g_cfg;
        c.gameSpeed = std::clamp(c.gameSpeed, 0.5f, 1.5f);
        c.difficultyOffset = std::clamp(c.difficultyOffset, -0.3f, 0.3f);

        auto mins = c.EnchantMins();
        Logic::MakeMonotonic(mins);
        c.flawedMin = mins[0];
        c.standardMin = mins[1];
        c.fineMin = mins[2];
        c.superiorMin = mins[3];
        c.masterworkMin = mins[4];

        c.flawedMult = std::clamp(c.flawedMult, 0.1f, 3.0f);
        c.standardMult = std::clamp(c.standardMult, 0.1f, 3.0f);
        c.fineMult = std::clamp(c.fineMult, 0.1f, 3.0f);
        c.superiorMult = std::clamp(c.superiorMult, 0.1f, 3.0f);
        c.masterworkMult = std::clamp(c.masterworkMult, 0.1f, 3.0f);
        c.failureMode = std::clamp(c.failureMode, 0, 2);

        auto dmins = c.DisenchantMins();
        Logic::MakeMonotonic(dmins);
        c.partialMin = dmins[0];
        c.cleanMin = dmins[1];
        c.perfectMin = dmins[2];

        c.backlashDamagePct = std::clamp(c.backlashDamagePct, 0.0f, 50.0f);
        c.cleanXP = std::clamp(c.cleanXP, 0.0f, 50.0f);
        c.perfectXP = std::clamp(c.perfectXP, 0.0f, 50.0f);
        c.maxGemLevel = std::clamp(c.maxGemLevel, 1, 5);
        c.keepChance = std::clamp(c.keepChance, 0.0f, 1.0f);
        c.keepMode = std::clamp(c.keepMode, 0, 1);
    }

    void ResetToDefaults() {
        g_cfg = Config{};
        Sanitize();
    }

    void Load() {
        g_cfg = Config{};

        CSimpleIniA ini;
        ini.SetUnicode();
        if (ini.LoadFile(kIniPath) < 0) {
            logger::info("No INI found at {}, writing defaults.", kIniPath);
            Sanitize();
            Save();
            return;
        }

        auto B = [&](const char* s, const char* k, bool& v) { v = ini.GetBoolValue(s, k, v); };
        auto F = [&](const char* s, const char* k, float& v) {
            v = static_cast<float>(ini.GetDoubleValue(s, k, static_cast<double>(v)));
        };
        auto I = [&](const char* s, const char* k, int& v) { v = static_cast<int>(ini.GetLongValue(s, k, v)); };

        auto& c = g_cfg;
        B("General", "bEnabled", c.enabled);
        B("General", "bEnchantMiniGame", c.enchantGame);
        B("General", "bDisenchantMiniGame", c.disenchantGame);
        F("General", "fGameSpeed", c.gameSpeed);
        F("General", "fDifficultyOffset", c.difficultyOffset);
        B("General", "bShowHints", c.showHints);
        B("General", "bHideVanillaMenu", c.hideVanillaMenu);
        B("General", "bDebugLog", c.debugLog);

        F("Enchanting", "fFlawedMin", c.flawedMin);
        F("Enchanting", "fStandardMin", c.standardMin);
        F("Enchanting", "fFineMin", c.fineMin);
        F("Enchanting", "fSuperiorMin", c.superiorMin);
        F("Enchanting", "fMasterworkMin", c.masterworkMin);
        F("Enchanting", "fFlawedMult", c.flawedMult);
        F("Enchanting", "fStandardMult", c.standardMult);
        F("Enchanting", "fFineMult", c.fineMult);
        F("Enchanting", "fSuperiorMult", c.superiorMult);
        F("Enchanting", "fMasterworkMult", c.masterworkMult);
        I("Enchanting", "iFailureMode", c.failureMode);

        F("Disenchanting", "fPartialMin", c.partialMin);
        F("Disenchanting", "fCleanMin", c.cleanMin);
        F("Disenchanting", "fPerfectMin", c.perfectMin);
        B("Disenchanting", "bBacklashLearns", c.backlashLearns);
        F("Disenchanting", "fBacklashDamagePercent", c.backlashDamagePct);
        // the 1.1.0 keys (iCleanXP / iPerfectXP, whole numbers) are ignored so the new 1/100 defaults apply
        F("Disenchanting", "fCleanXP", c.cleanXP);
        F("Disenchanting", "fPerfectXP", c.perfectXP);
        B("Disenchanting", "bPerfectReturnsGem", c.perfectReturnsGem);
        I("Disenchanting", "iMaxGemLevel", c.maxGemLevel);
        F("Disenchanting", "fKeepChance", c.keepChance);
        I("Disenchanting", "iKeepMode", c.keepMode);

        Sanitize();
        logger::info("Settings loaded from {}.", kIniPath);
    }

    void Save() {
        CSimpleIniA ini;
        ini.SetUnicode();
        const auto& c = g_cfg;

        auto B = [&](const char* s, const char* k, bool v, const char* cm = nullptr) {
            ini.SetBoolValue(s, k, v, cm);
        };
        auto F = [&](const char* s, const char* k, float v, const char* cm = nullptr) {
            ini.SetDoubleValue(s, k, static_cast<double>(v), cm);
        };
        auto I = [&](const char* s, const char* k, int v, const char* cm = nullptr) {
            ini.SetLongValue(s, k, v, cm);
        };

        B("General", "bEnabled", c.enabled, "; Master switch. Off = vanilla enchanting table.");
        B("General", "bEnchantMiniGame", c.enchantGame, "; Rune Rings when crafting an enchantment.");
        B("General", "bDisenchantMiniGame", c.disenchantGame, "; Unweave Threads when disenchanting.");
        F("General", "fGameSpeed", c.gameSpeed, "; 0.5 (slow) to 1.5 (fast).");
        F("General", "fDifficultyOffset", c.difficultyOffset, "; -0.3 (easier) to +0.3 (harder).");
        B("General", "bShowHints", c.showHints);
        B("General", "bHideVanillaMenu", c.hideVanillaMenu, "; Hide the vanilla enchanting menu while the mini game is open, so it can never draw over the mini game.");
        B("General", "bDebugLog", c.debugLog, "; Extra logging in RuneIt.log.");

        F("Enchanting", "fFlawedMin", c.flawedMin, "; Minimum mini game score (0-1) for each tier. Below Flawed = Failed.");
        F("Enchanting", "fStandardMin", c.standardMin);
        F("Enchanting", "fFineMin", c.fineMin);
        F("Enchanting", "fSuperiorMin", c.superiorMin);
        F("Enchanting", "fMasterworkMin", c.masterworkMin);
        F("Enchanting", "fFlawedMult", c.flawedMult, "; Effect magnitude multiplier for each tier.");
        F("Enchanting", "fStandardMult", c.standardMult);
        F("Enchanting", "fFineMult", c.fineMult);
        F("Enchanting", "fSuperiorMult", c.superiorMult);
        F("Enchanting", "fMasterworkMult", c.masterworkMult);
        I("Enchanting", "iFailureMode", c.failureMode, "; 0 = nothing lost, 1 = soul gem lost, 2 = soul gem and item lost.");

        F("Disenchanting", "fPartialMin", c.partialMin, "; Minimum score for each tier. Below Partial = Backlash.");
        F("Disenchanting", "fCleanMin", c.cleanMin);
        F("Disenchanting", "fPerfectMin", c.perfectMin);
        B("Disenchanting", "bBacklashLearns", c.backlashLearns, "; true = backlash still teaches the enchantment (forgiving).");
        F("Disenchanting", "fBacklashDamagePercent", c.backlashDamagePct, "; Percent of max health lost on backlash. Never lethal.");
        F("Disenchanting", "fCleanXP", c.cleanXP, "; Bonus Enchanting XP on a Clean / Perfect unweave (decimals allowed).");
        F("Disenchanting", "fPerfectXP", c.perfectXP);
        B("Disenchanting", "bPerfectReturnsGem", c.perfectReturnsGem, "; Perfect returns an empty soul gem.");
        I("Disenchanting", "iMaxGemLevel", c.maxGemLevel, "; Largest gem returned: 1 petty .. 5 grand.");
        F("Disenchanting", "fKeepChance", c.keepChance, "; Chance (0-1) to keep the item on a Perfect unweave.");
        I("Disenchanting", "iKeepMode", c.keepMode, "; 0 = item returns without its enchantment, 1 = item returns intact.");

        if (ini.SaveFile(kIniPath, false) < 0) {
            logger::warn("Could not write {}.", kIniPath);
        }
    }

}  // namespace Settings
