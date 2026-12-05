#include "Logic.h"
#include <cstdio>
#include <cstdlib>
#include <string>
static int fails = 0;
#define CHECK(c) do { if(!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while(0)
int main() {
    using namespace Logic;
    const std::array<float,5> em{0.30f,0.55f,0.75f,0.90f,0.97f};
    CHECK(EnchantTierFromScore(0.0f, em) == EnchantTier::Failed);
    CHECK(EnchantTierFromScore(0.299f, em) == EnchantTier::Failed);
    CHECK(EnchantTierFromScore(0.30f, em) == EnchantTier::Flawed);
    CHECK(EnchantTierFromScore(0.549f, em) == EnchantTier::Flawed);
    CHECK(EnchantTierFromScore(0.55f, em) == EnchantTier::Standard);
    CHECK(EnchantTierFromScore(0.75f, em) == EnchantTier::Fine);
    CHECK(EnchantTierFromScore(0.90f, em) == EnchantTier::Superior);
    CHECK(EnchantTierFromScore(0.969f, em) == EnchantTier::Superior);
    CHECK(EnchantTierFromScore(0.97f, em) == EnchantTier::Masterwork);
    CHECK(EnchantTierFromScore(1.0f, em) == EnchantTier::Masterwork);
    const std::array<float,3> dm{0.35f,0.65f,0.90f};
    CHECK(DisenchantTierFromScore(0.0f, dm) == DisenchantTier::Backlash);
    CHECK(DisenchantTierFromScore(0.35f, dm) == DisenchantTier::Partial);
    CHECK(DisenchantTierFromScore(0.65f, dm) == DisenchantTier::Clean);
    CHECK(DisenchantTierFromScore(0.95f, dm) == DisenchantTier::Perfect);
    // tier ids match what the web page expects
    CHECK(std::string(kEnchantTierNames[5].id) == "masterwork");
    CHECK(std::string(kDisenchantTierNames[0].id) == "backlash");
    // monotonic
    std::array<float,5> bad{0.8f,0.2f,1.4f,-1.f,0.5f}; MakeMonotonic(bad);
    for (size_t i=1;i<bad.size();++i) CHECK(bad[i] >= bad[i-1]);
    CHECK(bad[0]==0.8f && bad[2]==1.0f && bad[4]==1.0f);
    // difficulty: bounded, rises with strength, falls with skill
    float lo = EnchantDifficulty(0,1,1,100,-0.3f), hi = EnchantDifficulty(1,2,5,0,0.3f);
    CHECK(lo >= 0 && lo <= 1 && hi >= 0 && hi <= 1 && hi > lo);
    CHECK(EnchantDifficulty(0.5f,1,3,15,0) < EnchantDifficulty(0.9f,1,3,15,0));
    CHECK(EnchantDifficulty(0.5f,1,3,80,0) < EnchantDifficulty(0.5f,1,3,15,0));
    float mid = EnchantDifficulty(0.5f,1,3,15,0);
    std::printf("typical enchant difficulty %.3f (expect ~0.46)\n", mid);
    CHECK(mid > 0.40f && mid < 0.52f);
    CHECK(StrengthFromCost(0) == 0.0f && StrengthFromCost(-5) == 0.0f);
    CHECK(StrengthFromCost(1000) > 0.99f && StrengthFromCost(1e9f) == 1.0f);
    CHECK(StrengthFromCost(50) < StrengthFromCost(500));
    CHECK(DisenchantDifficulty(0.5f, 15, 0) > DisenchantDifficulty(0.5f, 90, 0));
    CHECK(GemLevelForStrength(0.0f, 5) == 1);
    CHECK(GemLevelForStrength(1.0f, 5) == 5);
    CHECK(GemLevelForStrength(1.0f, 3) == 3);
    CHECK(GemLevelForStrength(0.5f, 9) == 3);
    std::printf(fails ? "%d FAILURES\n" : "all logic tests passed\n", fails);
    return fails ? 1 : 0;
}
