#pragma once

namespace Hooks {

    enum class Kind { Craft, Disenchant };

    // Replaces the Run() virtual of the enchanting table's "craft" and "disenchant" confirmation callbacks.
    // The vtable slot is patched, so this works unchanged on SE, AE and VR through the Address Library.
    void Install();

    // Calls the game's original Run() for the given callback kind.
    void CallOriginal(Kind kind, RE::IMessageBoxCallback* callback, std::uint8_t button);

}  // namespace Hooks
