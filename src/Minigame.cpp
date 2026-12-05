#include "Minigame.h"

#include <atomic>
#include <memory>

#include <nlohmann/json.hpp>

#include "MagelightUI_API.h"
#include "Settings.h"

namespace ML = MAGELIGHT_API;

namespace Minigame {

    namespace {
        constexpr auto kModId = "RuneIt";
        constexpr auto kViewName = "game";
        // Oldest host with everything used below: CreateViewEx, RegisterJSListenerEx, RequestUIMode,
        // SetEscapeCapture (0.28.0) and PostGameTask (0.30.1).
        const std::uint32_t kMinHost = ML::PackVersion(0, 30, 1);

        const ML::MagelightApi4* g_api{nullptr};
        ML::ModId                g_mod{0};
        ML::ViewId               g_view{0};
        std::atomic<bool>        g_domReady{false};
        std::atomic<bool>        g_failed{false};  // page failed to load, or the overlay died

        // Only touched on the game thread (Magelight events and PostGameTask both run there).
        DoneFn g_done{nullptr};
        bool   g_running{false};
        bool   g_entered{false};  // UIModeEntered seen for the current run

        // Pages are loaded from an absolute path: Data/Magelight/RuneIt/views/game/index.html
        std::string PagePath() {
            wchar_t buf[MAX_PATH]{};
            GetModuleFileNameW(nullptr, buf, MAX_PATH);
            const auto p = std::filesystem::path(buf).parent_path() / L"Data" / L"Magelight" / L"RuneIt" / L"views" / L"game" / L"index.html";
            const auto u = p.u8string();  // UTF-8, so a folder the ANSI code page cannot spell still works
            return std::string(reinterpret_cast<const char*>(u.data()), u.size());
        }

        // ---- Keep the mini game on top of the vanilla enchanting menu.
        // Magelight's default "ui" composite draws pages inside the game's own menu pass, so the crafting menu
        // (its Scaleform movie and the 3D item preview) can draw over the page. Rather than depend on a global
        // Magelight.json setting, hide the vanilla menu for the length of the run and show it again afterwards.
        bool g_menuHidden{false};     // we hid the movie
        bool g_previewCleared{false}; // we cleared the 3D item preview
        RE::InventoryEntryData* g_previewItem{nullptr};  // what the preview showed, to put it back afterwards

        RE::GPtr<RE::IMenu> GetCraftingMenu() {
            const auto ui = RE::UI::GetSingleton();
            return ui ? ui->GetMenu(RE::CraftingMenu::MENU_NAME) : nullptr;
        }

        // The 3D item preview is drawn by Inventory3DManager after the UI pass, so it ignores the movie's visibility
        // and draws over Magelight. UnloadInventoryItem hides the model; LoadInventoryItem shows the item again.
        void ClearPreview() {
            if (const auto mgr = RE::Inventory3DManager::GetSingleton()) {
                mgr->UnloadInventoryItem();
                g_previewCleared = true;
            }
        }

        void RestorePreview() {
            if (!g_previewCleared) return;
            g_previewCleared = false;
            const auto item = g_previewItem;
            g_previewItem = nullptr;
            if (!item) return;
            if (const auto mgr = RE::Inventory3DManager::GetSingleton()) mgr->LoadInventoryItem(item);
        }

        void HideVanillaMenu() {
            if (!Settings::Get().hideVanillaMenu || g_menuHidden) return;
            const auto menu = GetCraftingMenu();
            if (!menu) return;
            if (menu->uiMovie) {
                menu->uiMovie->SetVisible(false);
                g_menuHidden = true;
            }
            ClearPreview();
            logger::info("Vanilla enchanting menu hidden for the mini game.");
        }

        void ShowVanillaMenu() {
            if (!g_menuHidden && !g_previewCleared) return;
            // If the menu already closed there is nothing to restore (the next one opens fresh).
            if (const auto menu = GetCraftingMenu()) {
                if (g_menuHidden && menu->uiMovie) menu->uiMovie->SetVisible(true);
                RestorePreview();
            }
            g_previewCleared = false;
            g_previewItem = nullptr;
            g_menuHidden = false;
        }

        bool HasUiModeCancel() { return g_api && g_api->hostVersionNumber >= 10100 && g_api->QueryCapability("uiModeCancel") == 1; }

        // Give UI mode back. CancelUIModeRequest first, so a close right after an open (entry not run yet) leaves nothing behind.
        void LeaveUIMode() {
            if (!g_api || !g_mod) return;
            if (HasUiModeCancel()) g_api->CancelUIModeRequest(g_mod);
            g_api->ReleaseUIMode(g_mod);
        }

        void Finish(const Result& r) {
            ShowVanillaMenu();  // before the callback: the result handler may run the vanilla craft/disenchant
            if (g_api && g_view) {
                LeaveUIMode();
                g_api->ShowView(g_view, false);
            }
            const auto cb = g_done;
            g_done = nullptr;
            g_running = false;
            g_entered = false;
            if (cb) cb(r);
        }

        // The run ended without a result from the page (UI mode lost, page failed). Nothing is consumed.
        void AbortRun(const char* a_why) {
            if (!g_running) return;
            logger::warn("Mini game aborted: {}", a_why);
            if (g_api && g_view) g_api->InteropCall(g_view, "rfCancel", "");
            Result r;
            r.cancelled = true;
            Finish(r);
        }

        // ---- Magelight events: delivered on the game thread (callbackThread = GameThread)
        void OnEvent(const ML::EventData* a_ev, void*) {
            if (!a_ev) return;
            if (a_ev->type == ML::Event::RenderDead) {
                g_failed = true;
                logger::error("Magelight overlay died; the mini games are off for this session.");
                AbortRun("overlay died");
                return;
            }
            if (!g_view || a_ev->view != g_view) return;
            switch (a_ev->type) {
                case ML::Event::ViewDomReady:
                    g_domReady = true;
                    logger::info("RuneIt view is ready.");
                    break;
                case ML::Event::ViewLoadFailed:
                    g_failed = true;
                    logger::error("RuneIt page failed to load: {}", a_ev->detail ? a_ev->detail : "");
                    AbortRun("page load failed");
                    break;
                case ML::Event::UIModeEntered:
                    g_entered = true;
                    break;
                case ML::Event::UIModeExited:
                    // Every exit path lands here: Escape (if not captured), the host's toggle key, a load boundary...
                    // An exit that arrives before our own entry is the tail of the previous run: ignore it.
                    if (g_running && g_entered) AbortRun("UI mode ended");
                    g_entered = false;
                    break;
                case ML::Event::UIModeRefused:
                    AbortRun("UI mode refused");
                    break;
                default:
                    break;
            }
        }

        void OnLog(int a_level, const char* a_msg, void*) {
            if (!a_msg) return;
            if (a_level >= 2) logger::error("Magelight: {}", a_msg);
            else if (a_level == 1) logger::warn("Magelight: {}", a_msg);
            else logger::info("Magelight: {}", a_msg);
        }

        void OnDomReady(ML::ViewId) { g_domReady = true; }

        // ---- JS -> C++. These run on Magelight's render/page thread, never the game thread:
        // copy the argument, then hop to the game thread with PostGameTask (not SKSE's AddTask).
        void OnJsReady(ML::ViewId, const char*, void*) { logger::info("RuneIt page: JS reported ready."); }

        void RunResultOnGameThread(void* a_user) {
            std::unique_ptr<Result> r(static_cast<Result*>(a_user));
            if (!g_running) return;  // late or duplicate message
            Finish(*r);
        }

        void OnJsResult(ML::ViewId, const char* a_json, void*) {
            auto r = std::make_unique<Result>();
            try {
                const auto j = nlohmann::json::parse(a_json ? a_json : "{}");
                r->cancelled = j.value("status", std::string{"done"}) == "cancelled";
                r->score = std::clamp(j.value("score", 0.0f), 0.0f, 1.0f);
                r->tierId = j.value("tierId", std::string{});
                r->perfect = j.value("perfect", false);
                r->lucky = j.value("lucky", false);
            } catch (const std::exception& e) {
                logger::error("Bad result from the mini game page: {}", e.what());
                r->cancelled = true;
            }
            if (!g_api || g_api->PostGameTask(&RunResultOnGameThread, r.get()) == ML::Result::Ok) {
                r.release();  // owned by the task now
            }
        }
    }  // namespace

    void Init() {
        g_api = ML::RequestApi4();
        if (!g_api) {
            logger::warn("Magelight UI is not installed (or too old). The mini games are disabled and vanilla enchanting is used.");
            return;
        }

        ML::ModDesc md{};
        md.size = sizeof(md);
        md.modId = kModId;
        md.displayName = "Rune It";
        md.modVersion = ML::PackVersion(0, 1, 0);
        md.minHostVersion = kMinHost;
        md.callbackThread = ML::CallbackThread::GameThread;
        md.onEvent = &OnEvent;
        md.onLog = &OnLog;
        md.user = nullptr;
        md.sessionName = nullptr;  // own storage jar
        if (const auto res = g_api->RegisterMod(&md, &g_mod); res != ML::Result::Ok) {
            logger::warn("Magelight refused RegisterMod ({}). It is probably older than 0.30.1; the mini games are disabled.", static_cast<int>(res));
            g_api = nullptr;
            g_mod = 0;
            return;
        }

        const std::string page = PagePath();
        ML::ViewDesc vd{};
        vd.size = sizeof(vd);
        vd.name = kViewName;
        vd.htmlPath = page.c_str();
        vd.anchor = ML::Anchor::TopLeft;
        vd.fullscreen = true;
        vd.clickThrough = false;
        vd.startVisible = false;
        vd.layer = ML::Layer::System;  // top tier: above every other Magelight page
        vd.uiScale = 0.0f;
        vd.onDomReady = &OnDomReady;
        if (const auto res = g_api->CreateViewEx(g_mod, &vd, &g_view); res != ML::Result::Ok || !g_view) {
            logger::error("Magelight refused the RuneIt view ({}): {}", static_cast<int>(res), g_api->GetLastErrorMessage(g_mod));
            g_view = 0;
            g_api = nullptr;
            return;
        }
        g_api->RegisterJSListenerEx(g_view, "rfReady", &OnJsReady, nullptr);
        g_api->RegisterJSListenerEx(g_view, "rfResult", &OnJsResult, nullptr);
        // The page handles Escape itself (it cancels the run); without this Escape would just close UI mode.
        g_api->SetEscapeCapture(g_view, true);
        logger::info("Created Magelight view {} from {}", g_view, page);
    }

    // Do not wait for DOM ready: Magelight loads pages one per frame after a save loads, and a call made
    // before DOM ready is delivered after it. A failed load or a dead overlay does turn the mini games off.
    bool IsReady() { return g_api && g_view && !g_failed.load() && g_api->IsViewValid(g_view); }

    bool IsRunning() { return g_running; }

    bool Start(const Request& a_req, DoneFn a_onDone) {
        if (!IsReady() || g_running || !a_onDone) return false;

        nlohmann::json j;
        j["mode"] = a_req.mode;
        j["difficulty"] = std::clamp(a_req.difficulty, 0.0f, 1.0f);
        j["itemName"] = a_req.itemName;
        j["effectName"] = a_req.effectName;
        j["luckyChance"] = std::clamp(a_req.luckyChance, 0.0f, 1.0f);
        j["timeScale"] = a_req.timeScale;
        j["showHints"] = a_req.showHints;
        j["tiers"] = nlohmann::json::array();
        for (const auto& t : a_req.tiers) {
            j["tiers"].push_back({{"id", t.id}, {"label", t.label}, {"min", t.min}});
        }
        const std::string payload = j.dump();

        g_done = a_onDone;
        g_running = true;
        g_entered = false;

        std::uint32_t flags = ML::kUIModeFlagNone;
        if (HasUiModeCancel()) flags |= ML::kUIModeFlagReclaim;  // a quick close and reopen keeps the mode
        if (g_api->QueryCapability("vr") == 1) flags |= ML::kUIModeFlagNoTextEntry;  // no text fields: keep VR's keyboard down

        g_api->ShowView(g_view, true);
        if (const auto res = g_api->RequestUIMode(g_view, flags); res != ML::Result::Ok) {
            // Busy (another mod's page holds UI mode) or Denied: fall back to the vanilla table.
            logger::warn("Could not take UI mode ({}); using vanilla enchanting.", static_cast<int>(res));
            g_api->ShowView(g_view, false);
            g_done = nullptr;
            g_running = false;
            return false;
        }
        g_api->RaiseView(g_view);
        g_previewItem = a_req.previewItem;
        HideVanillaMenu();
        g_api->InteropCall(g_view, "rfStart", payload.c_str());
        logger::info("Mini game started: {}", payload);
        return true;
    }

    void Cancel() {
        if (!g_running) return;
        ShowVanillaMenu();
        if (g_api && g_view) {
            g_api->InteropCall(g_view, "rfCancel", "");
            LeaveUIMode();
            g_api->ShowView(g_view, false);
        }
        g_done = nullptr;
        g_running = false;
        g_entered = false;
    }

}  // namespace Minigame
