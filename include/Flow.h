#pragma once

// Orchestrates enchanting-table actions around the mini games.
namespace Flow {

    void Init();   // registers the menu-close watcher (call after kDataLoaded)
    void Reset();  // drop any pending action (new game / load)

    // Called from the hooks when the player presses "Yes" in the confirmation box.
    // Return true when the mini game took over: the vanilla action is then NOT run now,
    // it is run later from the mini game result (with its outcome applied).
    bool OnCraftConfirmed(RE::IMessageBoxCallback* callback);
    bool OnDisenchantConfirmed(RE::IMessageBoxCallback* callback);

}  // namespace Flow
