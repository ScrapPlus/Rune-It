#include "Flow.h"
#include "Hooks.h"
#include "Minigame.h"
#include "Settings.h"
#include "SettingsMenu.h"
#include "SettingsPage.h"
#include "UI.h"
#include "logger.h"

void OnMessage(SKSE::MessagingInterface::Message* message) {
    switch (message->type) {
        case SKSE::MessagingInterface::kPostLoad:
            SettingsMenu::Setup();  // Risa's All In One Menu entry
            break;
        case SKSE::MessagingInterface::kDataLoaded:
            Settings::Load();
            Minigame::Init();  // needs Magelight.dll, which is loaded by now
            Hooks::Install();
            Flow::Init();
            UI::Register();
            SettingsPage::Init();  // the Magelight settings page
            break;
        case SKSE::MessagingInterface::kNewGame:
        case SKSE::MessagingInterface::kPostLoadGame:
            Flow::Reset();
            break;
        default:
            break;
    }
}

SKSE_PLUGIN_LOAD(const SKSE::LoadInterface* skse) {
    // SKSE::Init must run first: it resolves the plugin name/handle and the SKSE interfaces.
    // It also sets up its own default log, which would reopen (and truncate) the same
    // <plugin>.log, so it is turned off here and SetupLog() below creates the log instead.
    SKSE::Init(skse, {.log = false});
    SetupLog();
    logger::info("Plugin loaded");
    SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
    return true;
}
