#include "SettingsPage.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <memory>
#include <thread>

#include "MagelightUI_API.h"
#include "RisaMenuIntegrationAPI.h"
#include "logger.h"

namespace SettingsPage {

    namespace {
        namespace ML = MAGELIGHT_API;
        namespace R = RisaMenuIntegrationAPI;

        const std::uint32_t kMinHost = ML::PackVersion(0, 30, 1);  // CreateViewEx, RegisterJSListenerEx, PostGameTask

        Spec g_spec;
        bool g_hasSpec{false};

        const ML::MagelightApi4* g_api{nullptr};
        ML::ModId                g_mod{0};
        ML::ViewId               g_view{0};
        std::atomic<bool>        g_failed{false};

        // game thread only, except g_open which Risa's IsMenuOpen reads
        std::atomic<bool> g_open{false};
        bool              g_entered{false};
        std::string       g_lastError;

        void Notify(const std::string& a_text) {
            const auto text = g_spec.title + ": " + a_text;
            logger::info("{}", text);
            RE::SendHUDMessage::ShowHUDMessage(text.c_str());
        }

        // ---- hop to the game thread from any thread (Magelight's render thread, Risa's UI thread)
        void RunTask(void* a_user) {
            std::unique_ptr<std::function<void()>> fn(static_cast<std::function<void()>*>(a_user));
            if (fn && *fn) (*fn)();
        }

        bool Post(std::function<void()> a_fn) {
            if (!g_api || !g_api->PostGameTask) return false;
            auto* p = new std::function<void()>(std::move(a_fn));
            if (g_api->PostGameTask(&RunTask, p) != ML::Result::Ok) {
                delete p;
                return false;
            }
            return true;
        }

        // ---- schema / values
        const char* KindName(Kind a_kind) {
            switch (a_kind) {
                case Kind::Header: return "header";
                case Kind::Note: return "note";
                case Kind::Toggle: return "toggle";
                case Kind::Slider: return "slider";
                case Kind::Choice: return "choice";
                case Kind::Button: return "button";
            }
            return "note";
        }

        json ItemJson(const Item& a_it) {
            json j{{"kind", KindName(a_it.kind)}, {"label", a_it.label}};
            if (!a_it.id.empty()) j["id"] = a_it.id;
            if (!a_it.tip.empty()) j["tip"] = a_it.tip;
            if (a_it.kind == Kind::Slider) {
                j["min"] = a_it.min;
                j["max"] = a_it.max;
                j["step"] = a_it.step;
                j["scale"] = a_it.scale;
                j["decimals"] = a_it.decimals;
                j["unit"] = a_it.unit;
                j["signed"] = a_it.signedDisplay;
            } else if (a_it.kind == Kind::Choice) {
                j["options"] = a_it.options;
            } else if (a_it.kind == Kind::Button) {
                j["danger"] = a_it.danger;
            }
            return j;
        }

        json ValuesJson(const std::vector<Page>& a_pages) {
            json v = json::object();
            for (const auto& p : a_pages) {
                for (const auto& it : p.items) {
                    if (!it.id.empty() && it.get) {
                        try {
                            v[it.id] = it.get();
                        } catch (...) {
                        }
                    }
                }
            }
            return v;
        }

        std::vector<Page> Build() { return g_spec.build ? g_spec.build() : std::vector<Page>{}; }

        void Call(const char* a_fn, const json& a_arg) {
            if (!g_api || !g_view) return;
            const auto text = a_arg.dump(-1, ' ', true, json::error_handler_t::replace);  // ASCII only
            g_api->InteropCall(g_view, a_fn, text.c_str());
        }

        void PushSchema() {
            const auto pages = Build();
            json j{{"title", g_spec.title}, {"subtitle", g_spec.subtitle}, {"file", g_spec.settingsFile}, {"accent", g_spec.accent}};
            j["pages"] = json::array();
            for (const auto& p : pages) {
                json pj{{"name", p.name}, {"items", json::array()}};
                for (const auto& it : p.items) pj["items"].push_back(ItemJson(it));
                j["pages"].push_back(std::move(pj));
            }
            j["values"] = ValuesJson(pages);
            Call("slLoad", j);
        }

        void PushValues(const char* a_status) {
            Call("slValues", json{{"values", ValuesJson(Build())}, {"status", a_status}});
        }

        void Commit() {
            try {
                if (g_spec.commit) g_spec.commit();
            } catch (const std::exception& e) {
                logger::error("Settings page: saving failed: {}", e.what());
            }
        }

        const Item* Find(const std::vector<Page>& a_pages, const std::string& a_id) {
            for (const auto& p : a_pages)
                for (const auto& it : p.items)
                    if (it.id == a_id) return &it;
            return nullptr;
        }

        // The page sent {"id": "...", "value": ...}. Validated against the item, applied, saved.
        void ApplySet(const std::string& a_text) {
            const auto msg = json::parse(a_text, nullptr, false);
            if (!msg.is_object() || !msg.contains("id") || !msg["id"].is_string() || !msg.contains("value")) return;
            const auto pages = Build();
            const auto* it = Find(pages, msg["id"].get<std::string>());
            if (!it || !it->set) return;
            const auto& v = msg["value"];
            switch (it->kind) {
                case Kind::Toggle:
                    if (!v.is_boolean()) return;
                    it->set(v);
                    break;
                case Kind::Slider: {
                    if (!v.is_number()) return;
                    double d = v.get<double>();
                    if (!std::isfinite(d)) return;
                    d = std::clamp(d, it->min, it->max);
                    if (it->step > 0) d = it->min + std::round((d - it->min) / it->step) * it->step;
                    d = std::clamp(d, it->min, it->max);
                    it->set(json(d));
                    break;
                }
                case Kind::Choice: {
                    if (!v.is_number_integer()) return;
                    const auto n = static_cast<int>(it->options.size());
                    it->set(json(std::clamp(v.get<int>(), 0, std::max(0, n - 1))));
                    break;
                }
                default:
                    return;
            }
            Commit();
            if (g_spec.rebuildOnChange) PushSchema();
            PushValues("saved");
        }

        void ApplyPress(const std::string& a_id) {
            const auto pages = Build();
            const auto* it = Find(pages, a_id);
            if (!it || it->kind != Kind::Button || !it->press) return;
            it->press();
            Commit();
            PushSchema();  // a button may change more than values (presets, resets)
            PushValues("saved");
        }

        void FinishClose() {
            g_open = false;
            g_entered = false;
            if (g_api && g_view) g_api->ShowView(g_view, false);
            if (g_spec.onClose) g_spec.onClose();
            logger::info("Settings page closed.");
        }

        // ---- JS -> C++ (render/page thread: copy, then post)
        void OnJsReady(ML::ViewId, const char*, void*) {
            Post([] { PushSchema(); });
        }
        void OnJsSet(ML::ViewId, const char* a_arg, void*) {
            std::string text = a_arg ? a_arg : "";
            if (text.size() > 4096) return;
            Post([text = std::move(text)] { ApplySet(text); });
        }
        void OnJsPress(ML::ViewId, const char* a_arg, void*) {
            std::string id = a_arg ? a_arg : "";
            if (id.size() > 128) return;
            Post([id = std::move(id)] { ApplyPress(id); });
        }
        void OnJsClose(ML::ViewId, const char*, void*) {
            Post([] { Close(); });
        }

        // ---- Magelight events (game thread)
        void OnEvent(const ML::EventData* a_ev, void*) {
            if (!a_ev) return;
            if (a_ev->type == ML::Event::RenderDead) {
                g_failed = true;
                if (g_open) FinishClose();
                return;
            }
            if (!g_view || a_ev->view != g_view) return;
            switch (a_ev->type) {
                case ML::Event::ViewDomReady:
                case ML::Event::ViewReloaded:
                    PushSchema();
                    break;
                case ML::Event::ViewLoadFailed:
                    g_failed = true;
                    logger::error("Settings page failed to load: {}", a_ev->detail ? a_ev->detail : "");
                    if (g_open) FinishClose();
                    break;
                case ML::Event::UIModeEntered:
                    if (g_open) g_entered = true;
                    break;
                case ML::Event::UIModeExited:
                    // Escape, the host's toggle key, a load: the player left the menu
                    if (g_open) FinishClose();
                    break;
                case ML::Event::UIModeRefused:
                    if (g_open) {
                        FinishClose();
                        Notify("the settings menu could not open right now");
                    }
                    break;
                default:
                    break;
            }
        }

        void OnLog(int a_level, const char* a_msg, void*) {
            if (!a_msg) return;
            if (a_level >= 2) logger::error("Magelight (settings): {}", a_msg);
            else if (a_level == 1) logger::warn("Magelight (settings): {}", a_msg);
            else logger::info("Magelight (settings): {}", a_msg);
        }

        std::string PagePath() {
            wchar_t buf[MAX_PATH]{};
            GetModuleFileNameW(nullptr, buf, MAX_PATH);
            const auto p = std::filesystem::path(buf).parent_path() / L"Data" / L"Magelight" /
                           std::filesystem::path(g_spec.modFolder) / L"views" / L"settings" / L"index.html";
            const auto u = p.u8string();
            return std::string(reinterpret_cast<const char*>(u.data()), u.size());
        }

        // ---- Risa's All In One Menu (its UI thread: post)
        bool RisaOpen(void*) {
            if (!g_api || !g_view || g_failed) return false;
            // let Risa's own menu close and hand the screen back first
            std::thread([] {
                std::this_thread::sleep_for(std::chrono::milliseconds(150));
                Post([] { Open(); });
            }).detach();
            return true;
        }
        void RisaClose(void*) {
            Post([] { Close(); });
        }
        bool RisaIsOpen(void*) { return g_open.load(); }
        void RisaHotkey(void*, bool) {}  // no hotkey of our own

        void RegisterWithRisa() {
            auto* module = ::GetModuleHandleW(L"RisaAllInOneMenu.dll");
            if (!module) {
                logger::info("Risa's All In One Menu not installed; the settings page has no launcher entry.");
                return;
            }
            const auto getInterface =
                reinterpret_cast<R::GetInterfaceFn>(::GetProcAddress(module, "RisaAllInOneMenu_GetIntegrationAPI"));
            const auto* risa = getInterface ? getInterface(R::kInterfaceVersion) : nullptr;
            if (!risa || !risa->RegisterMenu) {
                logger::warn("Risa's All In One Menu has no integration API.");
                return;
            }
            static std::string name;  // Risa copies, but keep it alive anyway
            name = g_spec.title + " Settings";
            R::MenuRegistrationV1 reg{};
            reg.menuId = g_spec.risaMenuId.c_str();
            reg.displayName = name.c_str();
            reg.iconCodepoint = g_spec.iconCodepoint;
            reg.nativeHotkeyLabel = "None";
            reg.OpenMenu = &RisaOpen;
            reg.CloseMenu = &RisaClose;
            reg.IsMenuOpen = &RisaIsOpen;
            reg.SetHotkeyEnabled = &RisaHotkey;
            const auto r = risa->RegisterMenu(&reg);
            logger::info("Risa's All In One Menu registration ({}): {}", g_spec.risaMenuId, static_cast<std::uint32_t>(r));
        }

        bool HasUiModeCancel() {
            return g_api && g_api->hostVersionNumber >= 10100 && g_api->QueryCapability("uiModeCancel") == 1;
        }
    }  // namespace

    void Setup(Spec a_spec) {
        g_spec = std::move(a_spec);
        g_hasSpec = true;
        if (::GetModuleHandleW(L"Magelight.dll")) RegisterWithRisa();
        else logger::info("Magelight UI not loaded; no in-game settings page (edit {} instead).", g_spec.settingsFile);
    }

    void Init() {
        if (!g_hasSpec || g_api) return;
        const auto* api = ML::RequestApi4();
        if (!api) {
            logger::info("Magelight UI not installed: no in-game settings page.");
            return;
        }
        ML::ModDesc md{};
        md.size = sizeof(md);
        md.modId = g_spec.magelightModId.c_str();
        md.displayName = g_spec.title.c_str();
        md.modVersion = ML::PackVersion(1, 0, 0);
        md.minHostVersion = kMinHost;
        md.callbackThread = ML::CallbackThread::GameThread;
        md.onEvent = &OnEvent;
        md.onLog = &OnLog;
        md.sessionName = nullptr;
        if (const auto r = api->RegisterMod(&md, &g_mod); r != ML::Result::Ok) {
            logger::warn("Magelight refused the settings page registration ({}).", static_cast<int>(r));
            g_mod = 0;
            return;
        }
        g_api = api;

        const auto page = PagePath();
        ML::ViewDesc vd{};
        vd.size = sizeof(vd);
        vd.name = "settings";
        vd.htmlPath = page.c_str();
        vd.anchor = ML::Anchor::TopLeft;
        vd.fullscreen = true;
        vd.clickThrough = false;
        vd.startVisible = false;
        vd.layer = ML::Layer::Popup;
        vd.uiScale = 0.0f;
        if (const auto r = g_api->CreateViewEx(g_mod, &vd, &g_view); r != ML::Result::Ok || !g_view) {
            logger::error("Magelight refused the settings view ({}): {}", static_cast<int>(r),
                          g_api->GetLastErrorMessage ? g_api->GetLastErrorMessage(g_mod) : "");
            g_view = 0;
            return;
        }
        g_api->RegisterJSListenerEx(g_view, "slReady", &OnJsReady, nullptr);
        g_api->RegisterJSListenerEx(g_view, "slSet", &OnJsSet, nullptr);
        g_api->RegisterJSListenerEx(g_view, "slPress", &OnJsPress, nullptr);
        g_api->RegisterJSListenerEx(g_view, "slClose", &OnJsClose, nullptr);
        logger::info("Settings page view {} created from {}", g_view, page);
    }

    void Open() {
        if (!g_api || !g_view || g_failed || !g_api->IsViewValid(g_view)) {
            Notify("the settings menu needs Magelight UI");
            return;
        }
        if (g_open) {
            g_api->RaiseView(g_view);
            return;
        }
        PushSchema();
        g_api->ShowView(g_view, true);
        g_api->RaiseView(g_view);
        std::uint32_t flags = ML::kUIModeFlagPause | ML::kUIModeFlagQueue | ML::kUIModeFlagNoTextEntry;
        if (const auto r = g_api->RequestUIMode(g_view, flags); r != ML::Result::Ok) {
            g_api->ShowView(g_view, false);
            logger::warn("Settings page: UI mode not granted ({}).", static_cast<int>(r));
            Notify("the settings menu could not open right now");
            return;
        }
        g_open = true;
        g_entered = false;
        logger::info("Settings page opened.");
    }

    void Close() {
        if (!g_open) return;
        if (g_api && g_mod) {
            if (HasUiModeCancel()) g_api->CancelUIModeRequest(g_mod);
            g_api->ReleaseUIMode(g_mod);
        }
        FinishClose();
    }

    bool IsOpen() { return g_open; }

    // ---- builders
    Item Header(std::string a_label) {
        Item it;
        it.kind = Kind::Header;
        it.label = std::move(a_label);
        return it;
    }

    Item Note(std::string a_text) {
        Item it;
        it.kind = Kind::Note;
        it.label = std::move(a_text);
        return it;
    }

    Item Toggle(std::string a_id, std::string a_label, bool& a_value, std::string a_tip) {
        Item it;
        it.kind = Kind::Toggle;
        it.id = std::move(a_id);
        it.label = std::move(a_label);
        it.tip = std::move(a_tip);
        bool* p = &a_value;
        it.get = [p] { return json(*p); };
        it.set = [p](const json& v) { *p = v.get<bool>(); };
        return it;
    }

    Item SliderF(std::string a_id, std::string a_label, float& a_value, double a_min, double a_max, double a_step,
                 int a_decimals, std::string a_unit, std::string a_tip, double a_scale) {
        Item it;
        it.kind = Kind::Slider;
        it.id = std::move(a_id);
        it.label = std::move(a_label);
        it.tip = std::move(a_tip);
        it.min = a_min;
        it.max = a_max;
        it.step = a_step;
        it.decimals = a_decimals;
        it.unit = std::move(a_unit);
        it.scale = a_scale;
        it.signedDisplay = a_min < 0;
        float* p = &a_value;
        it.get = [p] { return json(static_cast<double>(*p)); };
        it.set = [p](const json& v) { *p = static_cast<float>(v.get<double>()); };
        return it;
    }

    Item SliderI(std::string a_id, std::string a_label, int& a_value, int a_min, int a_max, std::string a_unit,
                 std::string a_tip, int a_step) {
        Item it;
        it.kind = Kind::Slider;
        it.id = std::move(a_id);
        it.label = std::move(a_label);
        it.tip = std::move(a_tip);
        it.min = a_min;
        it.max = a_max;
        it.step = std::max(1, a_step);
        it.decimals = 0;
        it.unit = std::move(a_unit);
        it.signedDisplay = a_min < 0;
        int* p = &a_value;
        it.get = [p] { return json(*p); };
        it.set = [p](const json& v) { *p = static_cast<int>(std::lround(v.get<double>())); };
        return it;
    }

    Item Choice(std::string a_id, std::string a_label, int& a_value, std::vector<std::string> a_options, std::string a_tip) {
        Item it;
        it.kind = Kind::Choice;
        it.id = std::move(a_id);
        it.label = std::move(a_label);
        it.tip = std::move(a_tip);
        it.options = std::move(a_options);
        int* p = &a_value;
        it.get = [p] { return json(*p); };
        it.set = [p](const json& v) { *p = v.get<int>(); };
        return it;
    }

    Item Button(std::string a_id, std::string a_label, std::function<void()> a_press, std::string a_tip, bool a_danger) {
        Item it;
        it.kind = Kind::Button;
        it.id = std::move(a_id);
        it.label = std::move(a_label);
        it.tip = std::move(a_tip);
        it.press = std::move(a_press);
        it.danger = a_danger;
        return it;
    }

}  // namespace SettingsPage
