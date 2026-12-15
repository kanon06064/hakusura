#include "DebugMenu.h"
#include "Game.h"
#include "Player.h"
#include "Enemy.h"
#include "Dungeon.h"
#include "DataManager.h"
#include "EffectManager.h"
#include "imgui.h"
#include <string>

// =============================================================================
// デバッグメニュー用：完全英数字変換ヘルパー（文字化け完全防止）
// =============================================================================

static std::string GetEngModifierName(int modId) {
    switch (modId) {
    case 1: return "Broken";
    case 2: return "Crude";
    case 3: return "Dull";
    case 4: return "Sharp";
    case 5: return "Strong";
    case 6: return "Master";
    case 7: return "Legendary";
    case 10: return "Hard";
    case 11: return "Guarded";
    case 12: return "Swift";
    case 13: return "Heavy";
    case 14: return "Godspeed";
    case 15: return "Arcana";
    case 16: return "Fireproof";
    case 17: return "Pure";
    case 18: return "Warm";
    case 19: return "Cursebreak";
    case 20: return "Innocent";
    default: return "";
    }
}

static std::string GetEngElementName(int elem) {
    switch (elem) {
    case 1: return "Hellfire";
    case 2: return "Rot";
    case 3: return "Soul";
    case 4: return "Abyss";
    default: return "None";
    }
}

static std::string GetEngItemBaseName(const ItemData& item) {
    if (item.id == -1) return "Empty";
    if (!item.modelName.empty()) return item.modelName;

    if (item.type == "EQUIP") {
        const char* wTypes[] = { "Sword", "Spear", "Axe", "Wand" };
        if (item.weaponSubtype >= 0 && item.weaponSubtype <= 3)
            return std::string(wTypes[item.weaponSubtype]) + "_" + std::to_string(item.id);
        return "Weapon_" + std::to_string(item.id);
    }
    else if (item.type == "ARMOR") {
        const char* aTypes[] = { "Helm", "Armor", "Gauntlet", "Legs", "Boots" };
        if (item.weaponSubtype >= 0 && item.weaponSubtype <= 4)
            return std::string(aTypes[item.weaponSubtype]) + "_" + std::to_string(item.id);
        return "Armor_" + std::to_string(item.id);
    }
    else if (item.type == "CONSUMABLE") {
        return "Consumable_" + std::to_string(item.id);
    }
    return "Material_" + std::to_string(item.id);
}

static std::string GetEngFullItemName(const ItemData& item) {
    if (item.id == -1) return "(Empty Slot)";
    std::string fullName = "";

    std::string modStr = GetEngModifierName(item.modifierId);
    if (!modStr.empty()) fullName += "[" + modStr + "] ";
    if (item.element != 0) fullName += "<" + GetEngElementName(item.element) + "> ";
    fullName += GetEngItemBaseName(item);
    return fullName;
}

// =============================================================================
// デバッグメニュー本体
// =============================================================================
void DebugMenu::Draw(Game* game) {
    if (!game) return;

    ImGui::SetNextWindowSize(ImVec2(720, 620), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Developer Tools (F1 to toggle)")) {
        ImGui::Text("FPS: %d  |  State: %d", GetFPS(), (int)game->state);
        ImGui::Separator();

        if (ImGui::BeginTabBar("DebugTabs")) {

            // =================================================================
            // タブ1: プレイヤー・基本ステータス ＆ 詳細戦闘インスペクター
            // =================================================================
            if (ImGui::BeginTabItem("Player / Stats")) {
                Player* p = game->player;
                if (p) {
                    // --- 基本情報 ---
                    ImGui::TextColored(ImVec4(1, 0.8f, 0, 1), "[Core Attributes]");
                    ImGui::Text("Level: %d  |  EXP: %d / %d  |  SP: %d", p->level, p->exp, p->expToNext, p->skillPoints);
                    ImGui::Text("HP: %.0f / %.0f  |  ATK: %.1f  |  DEF: %.1f", p->hp, p->maxHp, p->attackPower, p->defense);
                    ImGui::Text("Speed: %.3f  |  Gold: %d G", p->speed, p->gold);
                    ImGui::Separator();

                    // --- 操作ボタン群 ---
                    if (ImGui::Button("Heal Full HP", ImVec2(120, 28))) {
                        p->hp = p->maxHp;
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("Gold +100,000", ImVec2(130, 28))) {
                        p->gold += 100000;
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("Unlock All Skills", ImVec2(150, 28))) {
                        for (auto& node : p->skillTree) node.unlocked = true;
                        p->RecalculateStats();
                    }

                    ImGui::Spacing();
                    ImGui::TextColored(ImVec4(0.4f, 0.8f, 1, 1), "Level Control:");
                    if (ImGui::Button("Lv +1")) { p->level += 1;  p->skillPoints += 3; p->RecalculateStats(); p->hp = p->maxHp; }
                    ImGui::SameLine();
                    if (ImGui::Button("Lv +10")) { p->level += 10; p->skillPoints += 30; p->RecalculateStats(); p->hp = p->maxHp; }
                    ImGui::SameLine();
                    if (ImGui::Button("Lv +99")) { p->level += 99; p->skillPoints += 297; p->RecalculateStats(); p->hp = p->maxHp; }
                    ImGui::SameLine();
                    if (ImGui::Button("Lv -1")) {
                        if (p->level > 1) {
                            p->level -= 1;
                            if (p->skillPoints >= 3) p->skillPoints -= 3;
                            p->RecalculateStats();
                            p->hp = p->maxHp;
                        }
                    }

                    ImGui::Spacing();
                    ImGui::Separator();

                    // =========================================================
                    // ★ ここを追加：現在の詳細ステータス・インスペクター
                    // =========================================================
                    if (ImGui::CollapsingHeader("Detailed Combat Formula Inspector", ImGuiTreeNodeFlags_DefaultOpen)) {

                        // 1. 攻撃・オフェンス詳細
                        if (ImGui::TreeNode("Offense & Damage Multipliers")) {
                            ImGui::BulletText("Critical Hit Rate:       %.1f %%", p->critRate * 100.0f);
                            ImGui::BulletText("Critical Multiplier:     %.2f x", p->critMultiplier);
                            ImGui::BulletText("Armor Penetration:       %.1f %%", p->armorPenetration * 100.0f);
                            ImGui::BulletText("Status Punish Bonus:     +%.1f %%", p->statusDamageBonus * 100.0f);
                            ImGui::BulletText("Lifesteal Rate:          %.1f %%", p->lifestealRate * 100.0f);
                            ImGui::BulletText("Elemental Bonus Potency: +%.1f %%", p->elemPotencyBonus * 100.0f);

                            ImGui::Spacing();
                            ImGui::TextColored(ImVec4(1, 0.8f, 0.4f, 1), "Weapon Sweet Spot Bonuses:");
                            ImGui::BulletText("Spear Tip Bonus:   +%.1f %% (Base 1.40x)", p->spearSweetBonus * 100.0f);
                            ImGui::BulletText("Axe Close-up Bonus: +%.1f %% (Base 1.25x)", p->axeSweetBonus * 100.0f);
                            ImGui::BulletText("Wand Sniper Bonus:  +%.1f %% (Base 1.20x)", p->wandSweetBonus * 100.0f);

                            ImGui::Spacing();
                            ImGui::TextColored(ImVec4(0.4f, 1, 0.4f, 1), "Combo & Attack State:");
                            ImGui::BulletText("Active Combo Step: %d / 3", p->activeComboStep + 1);
                            ImGui::BulletText("Combo Buffer Window: %.2f s", fmaxf(0.0f, p->comboResetTimer));
                            ImGui::BulletText("Attack Lock Timer:   %.2f s", fmaxf(0.0f, p->attackTimer));

                            ImGui::TreePop();
                        }

                        // 2. 防御・4属性耐性詳細
                        if (ImGui::TreeNode("Defense, Resistances & Thorns")) {
                            float defMitigation = (p->defense > 0.0f) ? (p->defense / (p->defense + 100.0f + (float)p->level * 5.0f)) : 0.0f;
                            ImGui::BulletText("Armor Damage Reduction:  %.1f %% (vs Level %d)", defMitigation * 100.0f, p->level);
                            ImGui::BulletText("Damage Reflection:       %.1f %%", p->reflectRate * 100.0f);

                            ImGui::Spacing();
                            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1, 1), "4-Element Resistances (Armor Total):");
                            ImGui::BulletText("Hellfire Resistance: %.1f %%", p->GetPlayerElementResistance(ELEM_HELLFIRE) * 100.0f);
                            ImGui::BulletText("Rot Resistance:      %.1f %%", p->GetPlayerElementResistance(ELEM_ROT) * 100.0f);
                            ImGui::BulletText("Soul Resistance:     %.1f %%", p->GetPlayerElementResistance(ELEM_SOUL) * 100.0f);
                            ImGui::BulletText("Abyss Resistance:    %.1f %%", p->GetPlayerElementResistance(ELEM_ABYSS) * 100.0f);

                            ImGui::Spacing();
                            ImGui::TextColored(ImVec4(1, 0.5f, 0.8f, 1), "Status Immunity Modifiers:");
                            ImGui::BulletText("Burn Immune:   %s", p->HasStatusImmunity(ELEM_HELLFIRE) ? "YES" : "NO");
                            ImGui::BulletText("Rot Immune:    %s", p->HasStatusImmunity(ELEM_ROT) ? "YES" : "NO");
                            ImGui::BulletText("Chill Immune:  %s", p->HasStatusImmunity(ELEM_SOUL) ? "YES" : "NO");
                            ImGui::BulletText("Curse Immune:  %s", p->HasStatusImmunity(ELEM_ABYSS) ? "YES" : "NO");

                            ImGui::TreePop();
                        }

                        // 3. バフ・タイマー・状態異常
                        if (ImGui::TreeNode("Active Buffs, Cooldowns & Debuffs")) {
                            ImGui::BulletText("Cooldown Reduction: %.1f %%", p->cooldownReduction * 100.0f);
                            ImGui::BulletText("Active Heal Bonus:  +%.0f HP", p->healBonus);

                            ImGui::Spacing();
                            ImGui::TextColored(ImVec4(1, 1, 0, 1), "Temporary Buff Timers:");
                            ImGui::BulletText("Kongo (DEF +20):        %.2f s", fmaxf(0.0f, p->kongoTimer));
                            ImGui::BulletText("Zoukyou (ATK x1.5):     %.2f s", fmaxf(0.0f, p->zoukyouTimer));
                            ImGui::BulletText("Stealth:                %.2f s", fmaxf(0.0f, p->stealthTimer));
                            ImGui::BulletText("Shadowstep Crit Buff:   %.2f s", fmaxf(0.0f, p->shadowstepCritBuffTimer));
                            ImGui::BulletText("Undying Invincible:     %.2f s (Used: %s)", fmaxf(0.0f, p->undyingTimer), p->undyingUsed ? "YES" : "NO");

                            ImGui::Spacing();
                            ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "Current Player Debuffs:");
                            ImGui::BulletText("Burn  (Hellfire DoT): %.2f s", fmaxf(0.0f, p->status.burn.timer));
                            ImGui::BulletText("Rot   (DEF -30%%):    %.2f s", fmaxf(0.0f, p->status.rot.timer));
                            ImGui::BulletText("Chill (Speed -50%%):  %.2f s", fmaxf(0.0f, p->status.chill.timer));
                            ImGui::BulletText("Curse (ATK -25%%):    %.2f s", fmaxf(0.0f, p->status.curse.timer));

                            ImGui::TreePop();
                        }

                        // 4. キーストーン（6大特化パッシブ）の有効化状況
                        if (ImGui::TreeNode("Active Keystones (Major Passives)")) {
                            ImGui::BulletText("1. Glass Cannon (DMG +40%% / MaxHP -35%%):     %s", p->hasGlassCannon ? "ACTIVE" : "OFF");
                            ImGui::BulletText("2. Unstoppable Colossus (DEF +50%% / SPD -20%%): %s", p->hasUnstoppableColossus ? "ACTIVE" : "OFF");
                            ImGui::BulletText("3. Mastery Master (Sweet Spot +25%%):         %s", p->hasMasteryMaster ? "ACTIVE" : "OFF");
                            ImGui::BulletText("4. Blood Pact (Lifesteal +6%% / MaxHP -20%%):   %s", p->hasBloodPact ? "ACTIVE" : "OFF");
                            ImGui::BulletText("5. Elemental Overload (Weakness 2.0x / -25%%):  %s", p->hasElementalOverload ? "ACTIVE" : "OFF");
                            ImGui::BulletText("6. Undying Will (Survive with 1 HP + 3s Inv):  %s", p->hasUndyingWill ? "ACTIVE" : "OFF");

                            ImGui::TreePop();
                        }
                    }
                }
                ImGui::EndTabItem();
            }

            // =================================================================
            // タブ2: ダンジョン進行・フロア操作
            // =================================================================
            if (ImGui::BeginTabItem("Dungeon / Floor")) {
                ImGui::Text("Current Dungeon: %d  |  Current Floor: %d", game->currentDungeonId, game->floor);
                ImGui::Text("Boss Defeated: %s", game->bossDefeated ? "YES" : "NO");
                ImGui::Separator();

                if (ImGui::Button("Next Floor >>", ImVec2(150, 35))) {
                    game->NextFloor();
                }
                ImGui::SameLine();
                if (ImGui::Button("Return Home", ImVec2(150, 35))) {
                    game->ReturnHome();
                }

                ImGui::Spacing();
                ImGui::Text("Warp to Floor:");
                for (int f = 1; f <= 50; f += 5) {
                    if (ImGui::Button(TextFormat("B%dF", f), ImVec2(50, 25))) {
                        game->WarpToFloor(game->currentDungeonId, f);
                    }
                    if (f % 25 != 0) ImGui::SameLine();
                }
                ImGui::EndTabItem();
            }

            // =================================================================
            // タブ3: 戦闘・敵の操作（完全英名表示）
            // =================================================================
            if (ImGui::BeginTabItem("Enemies / Combat")) {
                ImGui::Text("Enemies Count: %d", (int)game->enemies.size());

                if (ImGui::Button("Kill All Enemies (Instant)", ImVec2(200, 35))) {
                    for (auto& e : game->enemies) e.hp = 0;
                }
                ImGui::SameLine();
                if (ImGui::Button("Spawn +5 Enemies")) {
                    game->SpawnEnemies((int)game->enemies.size() + 5);
                }

                ImGui::Separator();
                ImGui::Text("Enemy List in current floor:");
                ImGui::BeginChild("EnemyListChild", ImVec2(0, 200), true);
                for (size_t i = 0; i < game->enemies.size(); i++) {
                    auto& e = game->enemies[i];
                    std::string eName = e.data.modelName;
                    if (eName.empty()) eName = "Enemy_" + std::to_string(e.data.id);

                    std::string eElem = GetEngElementName(e.data.element);

                    ImGui::Text("[%d] %s (Lv.%d) - HP: %.0f/%.0f [%s]",
                        (int)i, eName.c_str(), e.level, e.hp, e.maxHp, eElem.c_str());

                    ImGui::SameLine();
                    if (ImGui::Button(TextFormat("Kill##%d", (int)i))) { e.hp = 0; }
                    ImGui::SameLine();
                    if (ImGui::Button(TextFormat("Burn##%d", (int)i))) { e.status.ApplyStatus(ELEM_HELLFIRE, 4.0f, 30.0f); }
                    ImGui::SameLine();
                    if (ImGui::Button(TextFormat("Freeze##%d", (int)i))) { e.status.ApplyStatus(ELEM_SOUL, 4.0f, 0.0f); }
                }
                ImGui::EndChild();
                ImGui::EndTabItem();
            }

            // =================================================================
            // タブ4: アイテム生成（完全英名表示）
            // =================================================================
            if (ImGui::BeginTabItem("Item Spawner")) {
                static int selectElem = 0;
                const char* elemNames[] = { "None", "Hellfire", "Rot", "Soul", "Abyss" };
                const char* modOptions[] = {
                    "None(0)", "Broken(1)", "Crude(2)", "Dull(3)", "Sharp(4)", "Strong(5)",
                    "Master(6)", "Legendary(7)", "Hard(10)", "Guarded(11)", "Swift(12)",
                    "Heavy(13)", "Godspeed(14)", "Arcana(15)", "Fireproof(16)", "Pure(17)",
                    "Warm(18)", "Cursebreak(19)", "Innocent(20)"
                };
                static int modValues[] = { 0, 1, 2, 3, 4, 5, 6, 7, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20 };
                static int modComboIdx = 0;

                ImGui::TextColored(ImVec4(1, 1, 0, 1), "Spawn Config for Equipments:");
                ImGui::Combo("Element", &selectElem, elemNames, 5);
                ImGui::Combo("Modifier", &modComboIdx, modOptions, 19);
                int selectMod = modValues[modComboIdx];

                ImGui::Separator();
                ImGui::BeginChild("ItemSpawnList", ImVec2(0, 300), true);
                for (auto& cfg : DataManager::itemConfigs) {
                    ImGui::PushID(cfg.id);
                    std::string engItemName = GetEngItemBaseName(cfg);
                    ImGui::Text("[%s] ID:%d %s", cfg.type.c_str(), cfg.id, engItemName.c_str());

                    ImGui::SameLine(ImGui::GetWindowWidth() - 70);
                    if (ImGui::Button("Get")) {
                        if (game->player) {
                            ItemData item = cfg;
                            if (item.type == "EQUIP" || item.type == "ARMOR") {
                                item.modifierId = selectMod;
                                item.element = selectElem;
                            }
                            game->player->AddToInventory(item);
                        }
                    }
                    ImGui::PopID();
                }
                ImGui::EndChild();
                ImGui::EndTabItem();
            }

            // =================================================================
            // タブ5: 鍛冶・エンチャント・リフォージ（完全英名表示）
            // =================================================================
            if (ImGui::BeginTabItem("Reforge & Enchant")) {
                Player* p = game->player;
                if (p) {
                    ItemData& curWpn = p->equippedData[p->activeSlot];
                    std::string curWpnName = GetEngFullItemName(curWpn);
                    ImGui::TextColored(ImVec4(1, 0.8f, 0, 1), "Active Weapon Slot: %d", p->activeSlot + 1);
                    ImGui::Text("Name: %s", curWpnName.c_str());

                    if (curWpn.id != -1) {
                        std::string curMod = GetEngModifierName(curWpn.modifierId);
                        if (curMod.empty()) curMod = "None";
                        ImGui::Text("Current Modifier: %s (ID: %d)", curMod.c_str(), curWpn.modifierId);
                        ImGui::Text("Current Element:  %s", GetEngElementName(curWpn.element).c_str());

                        ImGui::Spacing();
                        ImGui::Separator();

                        if (ImGui::Button("Random Reforge (Modifier)", ImVec2(220, 32))) {
                            curWpn.modifierId = DataManager::GetRandomModifierId();
                            p->RecalculateStats();
                        }

                        ImGui::Spacing();
                        ImGui::TextColored(ImVec4(0.4f, 0.8f, 1, 1), "Instant Element Enchant:");
                        if (ImGui::Button("Enchant: Hellfire")) { curWpn.element = ELEM_HELLFIRE; p->RecalculateStats(); }
                        ImGui::SameLine();
                        if (ImGui::Button("Enchant: Rot")) { curWpn.element = ELEM_ROT; p->RecalculateStats(); }

                        if (ImGui::Button("Enchant: Soul")) { curWpn.element = ELEM_SOUL; p->RecalculateStats(); }
                        ImGui::SameLine();
                        if (ImGui::Button("Enchant: Abyss")) { curWpn.element = ELEM_ABYSS; p->RecalculateStats(); }
                        ImGui::SameLine();
                        if (ImGui::Button("Clear Element")) { curWpn.element = ELEM_NONE; p->RecalculateStats(); }
                    }
                    else {
                        ImGui::TextColored(ImVec4(1, 0.2f, 0.2f, 1), "No Weapon Equipped in active slot!");
                    }
                }
                ImGui::EndTabItem();
            }

            // =================================================================
            // タブ6: 武器オフセット微調整 (Tweaker)
            // =================================================================
            if (ImGui::BeginTabItem("Weapon Tweaker")) {
                ImGui::TextColored(ImVec4(1, 0.5f, 0, 1), "Adjust in-hand weapon transform:");
                ImGui::DragFloat("Scale (Size)", &Player::customWeaponScale, 0.01f, 0.01f, 100.0f);
                ImGui::DragFloat3("Position", &Player::customWeaponOffsetPos.x, 0.01f);
                ImGui::DragFloat3("Rotation", &Player::customWeaponOffsetRot.x, 1.0f);
                ImGui::EndTabItem();
            }

            ImGui::EndTabBar();
        }
    }
    ImGui::End();
}