#include "Flow.h"

#include <unordered_set>

#include "Hooks.h"
#include "Logic.h"
#include "Minigame.h"
#include "Settings.h"

namespace Flow {

    namespace {
        using EnchantMenu = RE::CraftingSubMenus::EnchantConstructMenu;
        using MenuCallback = EnchantMenu::EnchantMenuCallback;

        enum class Mode { Enchant, Disenchant };

        // Everything we need to know about an item that vanilla is about to destroy.
        struct CapturedItem {
            RE::TESBoundObject*  object{nullptr};
            RE::EnchantmentItem* enchantment{nullptr};
            bool                 hasHealth{false};  // tempering
            float                health{0.0f};
            bool                 hasCharge{false};
            float                charge{0.0f};
            bool                 hasEnchantExtra{false};  // enchantment stored in extra data (player-made)
            std::uint16_t        enchantCharge{0};
            bool                 canKeepStripped{false};  // an unenchanted version of the item can be handed back
            RE::TESBoundObject*  keepObject{nullptr};     // what a "stripped" return gives: the item itself, or the base form of a premade enchanted item
            std::string          name;
            float                totalCost{0.0f};
        };

        struct Pending {
            Mode                                         mode{Mode::Enchant};
            RE::BSTSmartPointer<RE::IMessageBoxCallback> callback;  // keeps the confirmation callback alive
            EnchantMenu*                                 menu{nullptr};
            Settings::Config                             cfg;  // snapshot taken when the game started
            float                                        strength{0.0f};
            // enchanting
            RE::TESBoundObject* soulGem{nullptr};
            RE::TESBoundObject* itemObject{nullptr};
            RE::ExtraDataList*  itemExtra{nullptr};
            // disenchanting
            CapturedItem item;
        };

        // All of this runs on the game thread.
        std::optional<Pending> g_pending;
        bool                   g_bypass{false};

        // ------------------------------------------------------------------ helpers
        bool CraftingMenuOpen() {
            const auto ui = RE::UI::GetSingleton();
            return ui && ui->IsMenuOpen(RE::CraftingMenu::MENU_NAME);
        }

        void Notify(const std::string& a_msg) { RE::SendHUDMessage::ShowHUDMessage(a_msg.c_str()); }

        void Debug(const std::string& a_msg) {
            if (Settings::Get().debugLog) logger::info("[debug] {}", a_msg);
        }

        float PlayerEnchantingSkill() {
            const auto player = RE::PlayerCharacter::GetSingleton();
            return player ? player->AsActorValueOwner()->GetActorValue(RE::ActorValue::kEnchanting) : 0.0f;
        }

        void RunOriginal(Pending& a_p) {
            g_bypass = true;
            Hooks::CallOriginal(a_p.mode == Mode::Enchant ? Hooks::Kind::Craft : Hooks::Kind::Disenchant, a_p.callback.get(), 0);
            g_bypass = false;
        }

        std::string PercentText(float a_mult) {
            const int pct = static_cast<int>(std::lround((a_mult - 1.0f) * 100.0f));
            if (pct == 0) return "standard strength";
            return std::format("{}{}% strength", pct > 0 ? "+" : "", pct);
        }

        // Waits (frame by frame) until the crafting menu is really gone, then runs fn.
        void RunWhenMenuClosed(std::function<void()> a_fn, int a_tries) {
            if (!CraftingMenuOpen()) {
                a_fn();
                return;
            }
            if (a_tries <= 0) {
                logger::warn("Crafting menu did not close in time, skipping the deferred action.");
                return;
            }
            SKSE::GetTaskInterface()->AddTask(
                [fn = std::move(a_fn), a_tries]() mutable { RunWhenMenuClosed(std::move(fn), a_tries - 1); });
        }

        void CloseCraftingMenuThen(std::function<void()> a_fn) {
            if (const auto q = RE::UIMessageQueue::GetSingleton()) {
                q->AddMessage(RE::BSFixedString(RE::CraftingMenu::MENU_NAME.data()), RE::UI_MESSAGE_TYPE::kHide, nullptr);
            }
            RunWhenMenuClosed(std::move(a_fn), 240);
        }

        // ------------------------------------------------------------- enchanting
        using CreatedSet = std::unordered_set<const RE::MagicItem*>;

        CreatedSet SnapshotCreated() {
            CreatedSet set;
            if (const auto m = RE::BGSCreatedObjectManager::GetSingleton()) {
                for (auto& d : m->weaponEnchantments) set.insert(d.magicItem);
                for (auto& d : m->armorEnchantments) set.insert(d.magicItem);
            }
            return set;
        }

        void ScaleEffect(RE::Effect& a_effect, float a_mult) {
            using Flag = RE::EffectSetting::EffectSettingData::Flag;
            // The effect's gold cost is what sets the enchanted item's price (and how fast it drains charge), and it is
            // stored when the enchantment is made, so it does not follow the magnitude on its own. Scale it with the tier.
            a_effect.cost *= a_mult;
            const auto base = a_effect.baseEffect;
            const bool noMagnitude = base && base->data.flags.any(Flag::kNoMagnitude);
            const bool noDuration = base && base->data.flags.any(Flag::kNoDuration);
            if (!noMagnitude) {
                a_effect.effectItem.magnitude *= a_mult;
            } else if (!noDuration && a_effect.effectItem.duration > 0) {
                // effects without a magnitude (e.g. Soul Trap) get a longer or shorter duration instead
                a_effect.effectItem.duration =
                    std::max<std::uint32_t>(1, static_cast<std::uint32_t>(std::lround(a_effect.effectItem.duration * a_mult)));
            }
        }

        // Scales every enchantment that did not exist before the craft. Returns how many were scaled.
        int ScaleNewEnchantments(const CreatedSet& a_before, float a_mult) {
            int  count = 0;
            auto manager = RE::BGSCreatedObjectManager::GetSingleton();
            if (!manager) return 0;
            auto scaleList = [&](RE::BSTArray<RE::BGSCreatedObjectManager::CreatedMagicItemData>& a_list) {
                for (auto& d : a_list) {
                    if (!d.magicItem || a_before.contains(d.magicItem)) continue;
                    for (auto effect : d.magicItem->effects) {
                        if (!effect) continue;
                        const float before = effect->effectItem.magnitude;
                        const auto  dur = effect->effectItem.duration;
                        ScaleEffect(*effect, a_mult);
                        logger::info("RuneIt scaled '{}': magnitude {:.2f} -> {:.2f}, duration {} -> {} (x{:.2f})",
                                     effect->baseEffect ? effect->baseEffect->GetName() : "?", before,
                                     effect->effectItem.magnitude, dur, effect->effectItem.duration, a_mult);
                    }
                    ++count;
                }
            };
            scaleList(manager->weaponEnchantments);
            scaleList(manager->armorEnchantments);
            return count;
        }

        // ---- Finding the enchantment the craft just made.
        // The created-objects lists did not show it on every setup (the log said "no new enchantment was found"),
        // so look at the enchantments carried by the player's items: a crafted item holds its enchantment in an
        // ExtraEnchantment, and anything not on an item before the craft is the new one.
        using EnchantSet = std::unordered_set<RE::EnchantmentItem*>;

        EnchantSet SnapshotPlayerEnchantments() {
            EnchantSet set;
            const auto player = RE::PlayerCharacter::GetSingleton();
            const auto changes = player ? player->GetInventoryChanges() : nullptr;
            if (!changes || !changes->entryList) return set;
            for (const auto entry : *changes->entryList) {
                if (!entry || !entry->extraLists) continue;
                for (const auto xList : *entry->extraLists) {
                    if (!xList) continue;
                    const auto en = xList->GetByType<RE::ExtraEnchantment>();
                    if (en && en->enchantment) set.insert(en->enchantment);
                }
            }
            return set;
        }

        // Templates, so a CommonLib that names these members differently still compiles (the step is then skipped).
        template <class Entry>
        std::int32_t EntryValue(Entry* a_entry) {
            if constexpr (requires { a_entry->GetValue(); }) return static_cast<std::int32_t>(a_entry->GetValue());
            else return -1;
        }

        // Gold value the game reports for the inventory entry carrying this enchantment (-1 = not found).
        std::int32_t ItemValueWith(RE::EnchantmentItem* a_ench) {
            const auto player = RE::PlayerCharacter::GetSingleton();
            const auto changes = player ? player->GetInventoryChanges() : nullptr;
            if (!changes || !changes->entryList) return -1;
            for (const auto entry : *changes->entryList) {
                if (!entry || !entry->extraLists) continue;
                for (const auto xList : *entry->extraLists) {
                    if (!xList) continue;
                    const auto en = xList->GetByType<RE::ExtraEnchantment>();
                    if (en && en->enchantment == a_ench) return EntryValue(entry);
                }
            }
            return -1;
        }

        // Some enchantments carry their own cost on the enchantment record, which the item price can follow instead of
        // the per-effect costs.
        template <class Ench>
        void ScaleCostOverride(Ench* a_ench, float a_mult) {
            if constexpr (requires { a_ench->data.costOverride; }) {
                const auto before = a_ench->data.costOverride;
                if (before != 0) {
                    a_ench->data.costOverride = static_cast<decltype(before)>(std::lround(static_cast<float>(before) * a_mult));
                }
                logger::info("RuneIt enchantment costOverride {} -> {}", before, a_ench->data.costOverride);
            } else {
                logger::info("RuneIt: this CommonLib has no EnchantmentItem::data.costOverride");
            }
        }

        void ScaleEnchantment(RE::EnchantmentItem* a_ench, float a_mult) {
            const auto valueBefore = ItemValueWith(a_ench);
            for (auto effect : a_ench->effects) {
                if (!effect) continue;
                const float before = effect->effectItem.magnitude;
                const float costBefore = effect->cost;
                const auto  dur = effect->effectItem.duration;
                ScaleEffect(*effect, a_mult);
                logger::info("RuneIt scaled '{}': magnitude {:.2f} -> {:.2f}, duration {} -> {}, cost {:.1f} -> {:.1f} (x{:.2f})",
                             effect->baseEffect ? effect->baseEffect->GetName() : "?", before, effect->effectItem.magnitude, dur,
                             effect->effectItem.duration, costBefore, effect->cost, a_mult);
            }
            ScaleCostOverride(a_ench, a_mult);
            logger::info("RuneIt item value with this enchantment: {} -> {}", valueBefore, ItemValueWith(a_ench));
        }

        // The craft may finish a frame or two after Run() returns, so retry for a short while.
        void ScaleNewWhenFound(EnchantSet a_before, CreatedSet a_beforeCreated, float a_mult, std::string a_label, int a_tries) {
            int scaled = 0;
            for (const auto e : SnapshotPlayerEnchantments()) {
                if (e && !a_before.contains(e)) {
                    ScaleEnchantment(e, a_mult);
                    ++scaled;
                }
            }
            if (scaled == 0) scaled = ScaleNewEnchantments(a_beforeCreated, a_mult);  // older route, kept as a fallback
            if (scaled > 0) {
                Debug(std::format("scaled {} enchantment(s) by {:.2f}", scaled, a_mult));
                Notify(std::format("{} enchantment ({}).", a_label, PercentText(a_mult)));
                return;
            }
            if (a_tries > 0) {
                SKSE::GetTaskInterface()->AddTask([=]() mutable {
                    ScaleNewWhenFound(std::move(a_before), std::move(a_beforeCreated), a_mult, std::move(a_label), a_tries - 1);
                });
                return;
            }
            logger::warn("Craft finished but no new enchantment was found, so the {} multiplier was not applied.", a_label);
            Notify(std::format("{} enchantment ({}).", a_label, PercentText(1.0f)));
        }

        void FailEnchant(const Pending& a_p) {
            const int mode = a_p.cfg.failureMode;
            if (mode <= 0) {
                Notify("The runes unravel. The enchantment failed, but nothing was lost.");
                return;
            }
            Notify(mode == 1 ? "The runes unravel. The enchantment failed and the soul gem shattered."
                             : "The runes unravel. The enchantment failed and both the soul gem and item are ruined.");

            // Removing inventory entries while the crafting menu still points at them is unsafe,
            // so close the menu first and remove the items afterwards.
            const auto gem = a_p.soulGem;
            const auto item = a_p.itemObject;
            const auto extra = a_p.itemExtra;
            const bool destroyItem = (mode >= 2);
            CloseCraftingMenuThen([gem, item, extra, destroyItem]() {
                const auto player = RE::PlayerCharacter::GetSingleton();
                if (!player) return;
                if (gem) player->RemoveItem(gem, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                if (destroyItem && item) player->RemoveItem(item, 1, RE::ITEM_REMOVE_REASON::kRemove, extra, nullptr);
            });
        }

        void FinishEnchant(Pending& a_p, const Minigame::Result& a_r) {
            const auto tier = Logic::EnchantTierFromScore(a_r.score, a_p.cfg.EnchantMins());
            const auto tierIndex = static_cast<std::size_t>(tier);
            const auto& tierName = Logic::kEnchantTierNames[tierIndex];
            Debug(std::format("enchant score {:.3f} -> {}", a_r.score, tierName.id));

            if (tier == Logic::EnchantTier::Failed) {
                FailEnchant(a_p);
                return;
            }

            const float mult = a_p.cfg.EnchantMults()[tierIndex - 1];
            logger::info("RuneIt enchant: score {:.3f} -> {} (strength x{:.2f})", a_r.score, tierName.id, mult);

            // Identical effect lists can be merged by the game into one shared enchantment. Nudge the slider
            // values a hair when the multiplier is not 1 so a boosted craft always gets its own enchantment.
            std::vector<std::pair<RE::BSTSmartPointer<EnchantMenu::EnchantmentEntry>, float>> nudged;
            if (std::abs(mult - 1.0f) > 0.001f && a_p.menu) {
                float eps = 0.002f;
                for (auto& entry : a_p.menu->selected.effects) {
                    if (!entry) continue;
                    nudged.emplace_back(entry, entry->magnitude);
                    entry->magnitude += eps;
                    eps += 0.002f;
                }
            }

            const auto before = SnapshotCreated();
            const auto beforeEnchants = SnapshotPlayerEnchantments();
            RunOriginal(a_p);
            for (auto& [entry, original] : nudged) {
                if (entry) entry->magnitude = original;
            }

            if (std::abs(mult - 1.0f) > 0.001f) {
                ScaleNewWhenFound(beforeEnchants, before, mult, tierName.label, 120);
            } else {
                Notify(std::format("{} enchantment ({}).", tierName.label, PercentText(1.0f)));
            }
        }

        // ----------------------------------------------------------- disenchanting
        RE::EnchantmentItem* BaseEnchantment(RE::TESBoundObject* a_object) {
            if (!a_object) return nullptr;
            if (const auto weapon = a_object->As<RE::TESObjectWEAP>()) return weapon->formEnchanting;
            if (const auto armor = a_object->As<RE::TESObjectARMO>()) return armor->formEnchanting;
            return nullptr;
        }

        // Premade enchanted items (e.g. "Imperial Sword of Long-Embers") carry their enchantment on the form, so it cannot
        // be removed from the item. They point at their plain version through the template field instead; hand that back.
        // Templates, so a CommonLib that names these members differently still compiles (then nothing is returned).
        template <class Weapon>
        RE::TESBoundObject* WeaponTemplate(Weapon* a_weapon) {
            if constexpr (requires { a_weapon->templateWeapon; }) return a_weapon->templateWeapon;
            else return nullptr;
        }

        template <class Armor>
        RE::TESBoundObject* ArmorTemplate(Armor* a_armor) {
            if constexpr (requires { a_armor->templateArmor; }) return a_armor->templateArmor;
            else return nullptr;
        }

        RE::TESBoundObject* UnenchantedVersion(RE::TESBoundObject* a_object) {
            if (!a_object) return nullptr;
            if (!BaseEnchantment(a_object)) return a_object;  // player-made enchantment: the item itself, minus the extra data
            RE::TESBoundObject* base = nullptr;
            if (const auto weapon = a_object->As<RE::TESObjectWEAP>()) base = WeaponTemplate(weapon);
            else if (const auto armor = a_object->As<RE::TESObjectARMO>()) base = ArmorTemplate(armor);
            if (base && base != a_object && !BaseEnchantment(base)) return base;
            return nullptr;
        }

        RE::InventoryEntryData* FindDisenchantTarget(EnchantMenu* a_menu) {
            auto usable = [](RE::InventoryEntryData* d) { return d && d->object && d->GetEnchantment(); };

            // 1) the highlighted row of the disenchant list
            if (a_menu->highlightIndex < a_menu->listEntries.size()) {
                const auto& entry = a_menu->listEntries[a_menu->highlightIndex];
                if (entry && entry->filterFlag.any(EnchantMenu::FilterFlag::DisenchantWeapon, EnchantMenu::FilterFlag::DisenchantArmor)) {
                    const auto itemEntry = static_cast<EnchantMenu::ItemChangeEntry*>(entry.get());
                    if (usable(itemEntry->data)) return itemEntry->data;
                }
            }
            // 2) the selected item
            if (a_menu->selected.item && usable(a_menu->selected.item->data)) return a_menu->selected.item->data;
            return nullptr;
        }

        CapturedItem Capture(RE::InventoryEntryData* a_data) {
            CapturedItem c;
            c.object = a_data->object;
            c.enchantment = a_data->GetEnchantment();
            if (const auto n = a_data->GetDisplayName()) c.name = n;

            if (a_data->extraLists) {
                for (const auto xList : *a_data->extraLists) {
                    if (!xList) continue;
                    if (const auto h = xList->GetByType<RE::ExtraHealth>()) {
                        c.hasHealth = true;
                        c.health = h->health;
                    }
                    if (const auto ch = xList->GetByType<RE::ExtraCharge>()) {
                        c.hasCharge = true;
                        c.charge = ch->charge;
                    }
                    if (const auto en = xList->GetByType<RE::ExtraEnchantment>()) {
                        c.hasEnchantExtra = true;
                        c.enchantCharge = en->charge;
                    }
                    break;  // one stack instance is selected in the menu
                }
            }

            c.keepObject = UnenchantedVersion(c.object);
            c.canKeepStripped = (c.keepObject != nullptr);
            if (c.enchantment) {
                for (const auto effect : c.enchantment->effects) {
                    if (effect) c.totalCost += effect->cost;
                }
            }
            return c;
        }

        using KnownSnapshot = std::vector<std::pair<RE::EnchantmentItem*, bool>>;

        constexpr std::uint32_t kKnownBit = static_cast<std::uint32_t>(RE::TESForm::RecordFlags::kKnown);

        KnownSnapshot SnapshotKnown() {
            KnownSnapshot snap;
            if (const auto dh = RE::TESDataHandler::GetSingleton()) {
                for (const auto e : dh->GetFormArray<RE::EnchantmentItem>()) {
                    if (e) snap.emplace_back(e, (e->formFlags & kKnownBit) != 0);
                }
            }
            return snap;
        }

        // Un-learns whatever the disenchant just taught us.
        int RestoreKnown(const KnownSnapshot& a_snap) {
            int reverted = 0;
            for (const auto& [e, wasKnown] : a_snap) {
                if (!wasKnown && (e->formFlags & kKnownBit) != 0) {
                    e->formFlags &= ~kKnownBit;
                    ++reverted;
                }
            }
            return reverted;
        }

        void ReturnItem(const CapturedItem& a_item, bool a_intact) {
            const auto player = RE::PlayerCharacter::GetSingleton();
            if (!player || !a_item.object) return;

            auto xList = new RE::ExtraDataList();
            bool any = false;
            if (a_item.hasHealth) {
                xList->Add(new RE::ExtraHealth(a_item.health));
                any = true;
            }
            if (a_intact && a_item.hasEnchantExtra && a_item.enchantment) {
                xList->Add(new RE::ExtraEnchantment(a_item.enchantment, a_item.enchantCharge));
                any = true;
            }
            if (a_intact && a_item.hasCharge) {
                const auto charge = new RE::ExtraCharge();
                charge->charge = a_item.charge;
                xList->Add(charge);
                any = true;
            }
            if (!any) {
                delete xList;
                xList = nullptr;
            }
            const auto toGive = (!a_intact && a_item.keepObject) ? a_item.keepObject : a_item.object;
            player->AddObjectToContainer(toGive, xList, 1, nullptr);
        }

        RE::TESSoulGem* FindEmptyGem(int a_level) {
            // Vanilla empty gems: petty, lesser, common, greater, grand (Skyrim.esm).
            constexpr std::array<RE::FormID, 5> kVanillaEmptyGems{0x0002E4E2, 0x0002E4E4, 0x0002E4E6, 0x0002E4E8, 0x0002E4EA};
            if (a_level >= 1 && a_level <= 5) {
                const auto gem = RE::TESForm::LookupByID<RE::TESSoulGem>(kVanillaEmptyGems[static_cast<std::size_t>(a_level) - 1]);
                if (gem && gem->GetContainedSoul() == RE::SOUL_LEVEL::kNone && static_cast<int>(gem->GetMaximumCapacity()) == a_level) {
                    return gem;
                }
            }
            // Fallback: scan for the lowest-ID empty vanilla gem of that size.
            RE::TESSoulGem* best = nullptr;
            if (const auto dh = RE::TESDataHandler::GetSingleton()) {
                for (const auto gem : dh->GetFormArray<RE::TESSoulGem>()) {
                    if (!gem || gem->GetContainedSoul() != RE::SOUL_LEVEL::kNone) continue;
                    if (static_cast<int>(gem->GetMaximumCapacity()) != a_level) continue;
                    if (gem->CanHoldNPCSoul()) continue;       // skip black soul gems
                    if ((gem->GetFormID() >> 24) != 0) continue;  // vanilla gems only (Skyrim.esm)
                    if (!best || gem->GetFormID() < best->GetFormID()) best = gem;
                }
            }
            return best;
        }

        // Lowers the current value (the "damage" modifier, same as Papyrus DamageActorValue).
        // CommonLibSSE-NG forks declare this differently, so pick whichever overload this one has.
        template <class Owner>
        void DamageActorValue(Owner* a_owner, RE::ActorValue a_av, float a_amount) {
            if constexpr (requires { a_owner->RestoreActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, a_av, -a_amount); }) {
                a_owner->RestoreActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, a_av, -a_amount);
            } else if constexpr (requires { a_owner->RestoreActorValue(a_av, -a_amount); }) {
                a_owner->RestoreActorValue(a_av, -a_amount);
            } else if constexpr (requires { a_owner->ModActorValue(a_av, -a_amount); }) {
                a_owner->ModActorValue(a_av, -a_amount);
            } else {
                logger::warn("No actor value damage call available in this CommonLib; backlash damage skipped.");
            }
        }

        void ApplyBacklashDamage(float a_percent) {
            if (a_percent <= 0.0f) return;
            const auto player = RE::PlayerCharacter::GetSingleton();
            if (!player) return;
            const auto avOwner = player->AsActorValueOwner();
            const float maxHealth = avOwner->GetPermanentActorValue(RE::ActorValue::kHealth);
            const float current = avOwner->GetActorValue(RE::ActorValue::kHealth);
            const float damage = std::min(maxHealth * a_percent / 100.0f, current - 1.0f);  // never lethal
            if (damage > 0.0f) DamageActorValue(avOwner, RE::ActorValue::kHealth, damage);
        }

        void FinishDisenchant(Pending& a_p, const Minigame::Result& a_r) {
            const auto& cfg = a_p.cfg;
            const auto  tier = Logic::DisenchantTierFromScore(a_r.score, cfg.DisenchantMins());
            const auto& tierName = Logic::kDisenchantTierNames[static_cast<std::size_t>(tier)];
            Debug(std::format("disenchant score {:.3f} -> {}, lucky={}", a_r.score, tierName.id, a_r.lucky));

            KnownSnapshot known;
            const bool    mayUnlearn = (tier == Logic::DisenchantTier::Backlash && !cfg.backlashLearns);
            if (mayUnlearn) known = SnapshotKnown();

            RunOriginal(a_p);  // vanilla: destroys the item and teaches the enchantment

            const auto player = RE::PlayerCharacter::GetSingleton();
            switch (tier) {
                case Logic::DisenchantTier::Backlash: {
                    int reverted = 0;
                    if (mayUnlearn) reverted = RestoreKnown(known);
                    ApplyBacklashDamage(cfg.backlashDamagePct);
                    Debug(std::format("backlash: un-learned {} enchantment(s)", reverted));
                    Notify(mayUnlearn ? "Backlash! The magic lashes out and the enchantment is lost."
                                      : "Backlash! The magic lashes out, but you still learn the enchantment.");
                    break;
                }
                case Logic::DisenchantTier::Partial:
                    Notify("The enchantment is unwoven. The item is destroyed.");
                    break;
                case Logic::DisenchantTier::Clean:
                    if (player && cfg.cleanXP > 0) player->AddSkillExperience(RE::ActorValue::kEnchanting, static_cast<float>(cfg.cleanXP));
                    Notify("Clean unweave! You gain extra Enchanting experience.");
                    break;
                case Logic::DisenchantTier::Perfect: {
                    if (player && cfg.perfectXP > 0) {
                        player->AddSkillExperience(RE::ActorValue::kEnchanting, static_cast<float>(cfg.perfectXP));
                    }
                    std::string message = "Perfect unweave!";
                    if (cfg.perfectReturnsGem && player) {
                        const int level = Logic::GemLevelForStrength(a_p.strength, cfg.maxGemLevel);
                        if (const auto gem = FindEmptyGem(level)) {
                            player->AddObjectToContainer(gem, nullptr, 1, nullptr);
                            message += std::format(" You recover an empty {}.", gem->GetName());
                        }
                    }
                    if (a_r.lucky) {
                        const bool intact = (cfg.keepMode == 1);
                        if (intact || a_p.item.canKeepStripped) {
                            ReturnItem(a_p.item, intact);
                            message += intact ? " The item survived intact!" : " The item survived, its magic stripped.";
                        }
                    }
                    Notify(message);
                    break;
                }
            }
        }

        // ------------------------------------------------------------ mini game result
        void OnResult(const Minigame::Result& a_r) {
            if (!g_pending) return;
            Pending p = std::move(*g_pending);
            g_pending.reset();

            if (a_r.cancelled) {
                Debug("mini game cancelled, nothing consumed");
                return;
            }
            if (!CraftingMenuOpen()) {
                logger::warn("Mini game finished after the crafting menu closed; result ignored.");
                return;
            }
            if (p.mode == Mode::Enchant) {
                FinishEnchant(p, a_r);
            } else {
                FinishDisenchant(p, a_r);
            }
        }

        // ------------------------------------------------------------- menu watcher
        class MenuWatcher : public RE::BSTEventSink<RE::MenuOpenCloseEvent> {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event,
                                                  RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override {
                if (a_event && !a_event->opening && std::string_view{a_event->menuName.c_str()} == RE::CraftingMenu::MENU_NAME) {
                    Reset();
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
        MenuWatcher g_watcher;

        // Common gate for both actions. Returns true when the confirmation must be swallowed.
        enum class Gate { PassThrough, Swallow, Proceed };

        Gate CheckGate(bool a_featureEnabled) {
            if (g_bypass) return Gate::PassThrough;
            const auto& cfg = Settings::Get();
            if (!cfg.enabled || !a_featureEnabled) return Gate::PassThrough;
            if (g_pending) {
                if (CraftingMenuOpen() && Minigame::IsRunning()) return Gate::Swallow;  // double click while playing
                Reset();                                                                 // stale state
            }
            if (!Minigame::IsReady()) return Gate::PassThrough;  // Magelight missing: vanilla behaviour
            return Gate::Proceed;
        }

        bool Launch(Pending&& a_pending, const Minigame::Request& a_req) {
            g_pending.emplace(std::move(a_pending));
            if (!Minigame::Start(a_req, &OnResult)) {
                g_pending.reset();
                return false;
            }
            return true;
        }
    }  // namespace

    // ----------------------------------------------------------------- public API
    void Init() {
        if (const auto ui = RE::UI::GetSingleton()) {
            ui->AddEventSink<RE::MenuOpenCloseEvent>(&g_watcher);
        }
    }

    void Reset() {
        if (g_pending) {
            Minigame::Cancel();
            g_pending.reset();
        }
        g_bypass = false;
    }

    bool OnCraftConfirmed(RE::IMessageBoxCallback* a_callback) {
        const auto cfgPtr = &Settings::Get();
        switch (CheckGate(cfgPtr->enchantGame)) {
            case Gate::PassThrough: return false;
            case Gate::Swallow: return true;
            case Gate::Proceed: break;
        }
        const auto menu = static_cast<MenuCallback*>(a_callback)->subMenu;
        if (!menu) return false;
        auto& sel = menu->selected;
        if (!sel.item || !sel.item->data || !sel.soulGem || !sel.soulGem->data) return false;

        const auto& cfg = *cfgPtr;
        Minigame::Request req;
        req.mode = "enchant";
        req.itemName = sel.item->data->GetDisplayName() ? sel.item->data->GetDisplayName() : "Item";
        req.previewItem = sel.item->data;

        float magSum = 0.0f;
        int   effectCount = 0;
        for (const auto& e : sel.effects) {
            if (!e || !e->data) continue;
            ++effectCount;
            if (e->maxMagnitude > 0.0f) magSum += std::clamp(e->magnitude / e->maxMagnitude, 0.0f, 1.0f);
            if (!req.effectName.empty()) req.effectName += ", ";
            req.effectName += e->data->GetName();
        }
        const float magFrac = effectCount > 0 ? magSum / static_cast<float>(effectCount) : 0.0f;
        const int   gemLevel = static_cast<int>(sel.soulGem->data->GetSoulLevel());
        const float skill = PlayerEnchantingSkill();

        req.difficulty = Logic::EnchantDifficulty(magFrac, effectCount, gemLevel, skill, cfg.difficultyOffset);
        req.timeScale = cfg.gameSpeed;
        req.showHints = cfg.showHints;
        req.tiers = {
            {"failed", "Failed", 0.0f},
            {"flawed", "Flawed", cfg.flawedMin},
            {"standard", "Standard", cfg.standardMin},
            {"fine", "Fine", cfg.fineMin},
            {"superior", "Superior", cfg.superiorMin},
            {"masterwork", "Masterwork", cfg.masterworkMin},
        };

        Pending p;
        p.mode = Mode::Enchant;
        p.callback = RE::BSTSmartPointer<RE::IMessageBoxCallback>(a_callback);
        p.menu = menu;
        p.cfg = cfg;
        p.soulGem = sel.soulGem->data->object;
        p.itemObject = sel.item->data->object;
        if (sel.item->data->extraLists) {
            for (const auto xList : *sel.item->data->extraLists) {
                p.itemExtra = xList;
                break;
            }
        }

        Debug(std::format("enchant: magFrac {:.2f}, effects {}, gem {}, skill {:.0f} -> difficulty {:.2f}", magFrac, effectCount,
                          gemLevel, skill, req.difficulty));
        return Launch(std::move(p), req);
    }

    bool OnDisenchantConfirmed(RE::IMessageBoxCallback* a_callback) {
        const auto cfgPtr = &Settings::Get();
        switch (CheckGate(cfgPtr->disenchantGame)) {
            case Gate::PassThrough: return false;
            case Gate::Swallow: return true;
            case Gate::Proceed: break;
        }
        const auto menu = static_cast<MenuCallback*>(a_callback)->subMenu;
        if (!menu) return false;

        const auto target = FindDisenchantTarget(menu);
        if (!target) {
            logger::warn("Disenchant confirmed but the target item could not be identified; using vanilla behaviour.");
            return false;
        }

        const auto& cfg = *cfgPtr;
        Pending p;
        p.mode = Mode::Disenchant;
        p.callback = RE::BSTSmartPointer<RE::IMessageBoxCallback>(a_callback);
        p.menu = menu;
        p.cfg = cfg;
        p.item = Capture(target);
        p.strength = Logic::StrengthFromCost(p.item.totalCost);

        const bool canKeep = (cfg.keepMode == 1) || p.item.canKeepStripped;

        Minigame::Request req;
        req.mode = "disenchant";
        req.previewItem = target;
        req.itemName = p.item.name.empty() ? "Item" : p.item.name;
        req.effectName = (p.item.enchantment && p.item.enchantment->GetName()) ? p.item.enchantment->GetName() : "Enchantment";
        req.difficulty = Logic::DisenchantDifficulty(p.strength, PlayerEnchantingSkill(), cfg.difficultyOffset);
        req.luckyChance = canKeep ? cfg.keepChance : 0.0f;
        req.timeScale = cfg.gameSpeed;
        req.showHints = cfg.showHints;
        req.tiers = {
            {"backlash", "Backlash", 0.0f},
            {"partial", "Partial", cfg.partialMin},
            {"clean", "Clean", cfg.cleanMin},
            {"perfect", "Perfect", cfg.perfectMin},
        };

        Debug(std::format("disenchant: '{}' strength {:.2f} -> difficulty {:.2f}, canKeep {}", req.itemName, p.strength,
                          req.difficulty, canKeep));
        return Launch(std::move(p), req);
    }

}  // namespace Flow
