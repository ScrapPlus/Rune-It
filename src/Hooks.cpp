#include "Hooks.h"

#include "Flow.h"
#include "Settings.h"

namespace Hooks {

    namespace {
        using RunFn = void (*)(RE::IMessageBoxCallback*, std::uint8_t);

        RunFn g_craftOriginal{nullptr};
        RunFn g_disenchantOriginal{nullptr};

        // Button 0 is the "Yes" button of the table's confirmation message boxes.
        void CraftThunk(RE::IMessageBoxCallback* a_this, std::uint8_t a_button) {
            if (Settings::Get().debugLog) logger::info("[debug] craft confirmation Run(button={})", a_button);
            if (a_button == 0 && Flow::OnCraftConfirmed(a_this)) {
                return;  // the mini game owns the flow now and will call the original later
            }
            g_craftOriginal(a_this, a_button);
        }

        void DisenchantThunk(RE::IMessageBoxCallback* a_this, std::uint8_t a_button) {
            if (Settings::Get().debugLog) logger::info("[debug] disenchant confirmation Run(button={})", a_button);
            if (a_button == 0 && Flow::OnDisenchantConfirmed(a_this)) {
                return;
            }
            g_disenchantOriginal(a_this, a_button);
        }
    }  // namespace

    void Install() {
        // IMessageBoxCallback: [0] destructor, [1] Run(button)
        constexpr std::size_t kRunSlot = 1;

        REL::Relocation<std::uintptr_t> craftVtbl{RE::VTABLE_CraftingSubMenus__EnchantConstructMenu__EnchantMenuCraftCallback[0]};
        g_craftOriginal = reinterpret_cast<RunFn>(craftVtbl.write_vfunc(kRunSlot, &CraftThunk));

        REL::Relocation<std::uintptr_t> disenchantVtbl{
            RE::VTABLE_CraftingSubMenus__EnchantConstructMenu__EnchantMenuDisenchantCallback[0]};
        g_disenchantOriginal = reinterpret_cast<RunFn>(disenchantVtbl.write_vfunc(kRunSlot, &DisenchantThunk));

        logger::info("Enchanting table hooks installed.");
    }

    void CallOriginal(Kind a_kind, RE::IMessageBoxCallback* a_callback, std::uint8_t a_button) {
        const auto fn = (a_kind == Kind::Craft) ? g_craftOriginal : g_disenchantOriginal;
        if (fn && a_callback) fn(a_callback, a_button);
    }

}  // namespace Hooks
