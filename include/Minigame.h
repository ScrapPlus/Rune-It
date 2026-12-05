#pragma once
#include <functional>
#include <string>
#include <vector>

// Bridge to the Magelight UI overlay that hosts the HTML mini games
// (Data/Magelight/RuneIt/views/game/index.html).
namespace Minigame {

    struct Tier {
        std::string id;
        std::string label;
        float       min{0.0f};
    };

    struct Request {
        std::string       mode;  // "enchant" | "disenchant"
        float             difficulty{0.5f};
        std::string       itemName;
        std::string       effectName;
        std::vector<Tier> tiers;  // ascending by min
        float             luckyChance{0.0f};
        float             timeScale{1.0f};
        bool              showHints{true};
        RE::InventoryEntryData* previewItem{nullptr};  // item the 3D preview shows; put back after the run
    };

    struct Result {
        bool        cancelled{false};
        float       score{0.0f};
        std::string tierId;
        bool        perfect{false};
        bool        lucky{false};
    };

    using DoneFn = void (*)(const Result&);

    void Init();         // call once after kDataLoaded
    bool IsReady();      // Magelight present, the view created and the page not failed
    bool IsRunning();
    bool Start(const Request& request, DoneFn onDone);  // false = could not start, caller should fall back to vanilla
    void Cancel();       // abort silently, no callback

}  // namespace Minigame
