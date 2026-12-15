#include "Game.h"
#include "DataManager.h"
#include "AudioManager.h"
#include "ResultScreen.h"
#include "raymath.h"
#include "rlgl.h"
#include <iostream>
#include <time.h>
#include <algorithm>
#include <unordered_set>

static std::string T(const std::string& key, const std::string& def) {
    if (DataManager::uiStrings.count(key)) return DataManager::uiStrings[key];
    return def;
}

Game::Game()
    : screenWidth(1280), screenHeight(720), player(nullptr), camera({ 0 }), state(STATE_TITLE),
    floor(0), currentDungeonId(0), unlockedDungeonId(0), currentSlot(0), hoveredEntranceIndex(-1),
    debugMode(false), showMenu(false), showStorage(false), showReforgeMenu(false), showWarpMenu(false),
    showCraftMenu(false), showQuestMenu(false),
    showPrompt(false), currentTab(EQUIP), sceneTimer(0.0f), bossDefeated(false), isPortfolioMode(false)
{
    InitWindow(screenWidth, screenHeight, "3D Hack and Slash RPG Refactored");

    rlImGuiSetup(true);

    AudioManager::Init();
    SetTargetFPS(60);
    DataManager::LoadAllData();
    maxFloors = { 0, 0, 0 };

    if (DataManager::keyConfig.isFullscreen && !IsWindowFullscreen()) {
        int monitor = GetCurrentMonitor();
        SetWindowSize(GetMonitorWidth(monitor), GetMonitorHeight(monitor));
        ToggleFullscreen();
    }

    std::unordered_set<int> uniqueCodepoints;
    for (int i = 32; i < 127; i++) uniqueCodepoints.insert(i);
    for (int i = 0xFF00; i <= 0xFFEF; i++) uniqueCodepoints.insert(i);

    auto addString = [&](const std::string& str) {
        int i = 0;
        while (i < (int)str.length()) {
            int bytes = 0;
            int codepoint = GetCodepoint(str.c_str() + i, &bytes);
            if (codepoint != 0) uniqueCodepoints.insert(codepoint);
            i += bytes;
        }
        };

    for (const auto& pair : DataManager::uiStrings) addString(pair.second);
    for (const auto& item : DataManager::itemConfigs) addString(item.name);
    for (const auto& enemy : DataManager::allEnemyData) addString(enemy.name);
    for (const auto& mod : DataManager::modifiers) addString(mod.name);
    for (const auto& q : DataManager::quests) { addString(q.title); addString(q.description); }

    for (const auto& sn : DataManager::masterSkills) {
        addString(sn.name);
        addString(sn.desc);
    }

    std::vector<int> cps;
    for (int cp : uniqueCodepoints) cps.push_back(cp);

    font = LoadFontEx("jp_font.ttf", 32, cps.data(), (int)cps.size());
    if (font.texture.id == 0) font = LoadFontEx("C:/Windows/Fonts/msgothic.ttc", 32, cps.data(), (int)cps.size());
    if (font.texture.id == 0) font = GetFontDefault(); else SetTextureFilter(font.texture, TEXTURE_FILTER_BILINEAR);

    AudioManager::PlayBGM(BGM_TITLE);
}

Game::~Game() {
    if (player) delete player;
    UnloadFont(font);
    DataManager::UnloadAllData();
    AudioManager::Close();

    rlImGuiShutdown();
    CloseWindow();
}

void Game::InitGame() {
    floor = 0; currentDungeonId = 0; unlockedDungeonId = 0;
    maxFloors = { 0, 0, 0 }; hoveredEntranceIndex = -1;

    state = STATE_HOME; bossDefeated = false;
    dungeon.Generate(true, 0, currentDungeonId, unlockedDungeonId);

    isPortfolioMode = false;
    if (player) delete player;
    Vector3 startPos = dungeon.GetStartPosition(); startPos.y = 0.5f;
    player = new Player(startPos);

    player->undyingUsed = false;
    player->undyingTimer = 0.0f;
    player->RecalculateStats();

    camera = { {player->position.x + 10.0f, 15.0f, player->position.z + 10.0f}, player->position, {0.0f, 1.0f, 0.0f}, 45.0f, 0 };

    fxManager.projectiles.clear(); fxManager.effects.clear(); fxManager.damageTexts.clear();
    enemies.clear(); droppedItems.clear(); storageItems.clear(); storageEquip.clear();
    debugMode = false; showMenu = false; showStorage = false; showReforgeMenu = false;
    showWarpMenu = false; showCraftMenu = false; showQuestMenu = false; showPrompt = false;
    currentTab = EQUIP; sceneTimer = 0;

    AudioManager::PlayBGM(BGM_HOME);
}

void Game::StartPortfolioMode() {
    InitGame();
    isPortfolioMode = true;
    currentSlot = 3;

    player->level = 99; player->gold = 999999; player->skillPoints = 9999;
    for (auto& node : player->skillTree) node.unlocked = true;

    for (const auto& item : DataManager::itemConfigs) {
        ItemData i = item;
        if (i.type == "EQUIP" || i.type == "ARMOR") { i.modifierId = 7; player->inventoryEquip.push_back(i); }
        else { i.count = 99; player->inventoryItems.push_back(i); }
    }

    for (auto& eq : player->inventoryEquip) {
        if (eq.id == 403) { player->equippedData[0] = eq; player->equippedWeapons[0] = AXE; }
        if (eq.id == 405) { player->equippedData[1] = eq; player->equippedWeapons[1] = WAND; }
        if (eq.id == 540) player->equippedArmor[0] = eq;
        if (eq.id == 541) player->equippedArmor[1] = eq;
        if (eq.id == 542) player->equippedArmor[2] = eq;
        if (eq.id == 543) player->equippedArmor[3] = eq;
        if (eq.id == 544) player->equippedArmor[4] = eq;
    }
    player->currentWeapon = player->equippedWeapons[0];
    player->RecalculateStats(); player->hp = player->maxHp;

    unlockedDungeonId = 2; maxFloors = { 30, 50, 100 };
    SaveCurrentSlot();
    logs.insert(logs.begin(), { T("LOG_RUSH_START", "RUSH MODE STARTED!"), 5.0f, ORANGE });
}

void Game::InitDebugRoom() {
    floor = -1; state = STATE_DEBUG_ROOM; enemies.clear();
    camera.position = { 10.0f, 10.0f, 20.0f }; camera.target = { 10.0f, 0.0f, 0.0f }; camera.up = { 0.0f, 1.0f, 0.0f }; camera.fovy = 45.0f; camera.projection = CAMERA_PERSPECTIVE;
    int x = 0;
    for (const auto& data : DataManager::allEnemyData) {
        for (int i = 0; i < 4; i++) {
            Vector3 pos = { (float)x * 2.5f, 0.5f, (float)i * 2.5f };
            Enemy e(pos, data, 1);
            if (i == 0) e.state = STATE_PATROL; if (i == 1) e.state = STATE_CHASE; if (i == 2) e.state = STATE_ATTACK; if (i == 3) e.StartDeath();
            enemies.push_back(e);
        }
        x++;
    }
}
void Game::StartDebugRoom() { if (player) delete player; player = new Player({ 0,0,0 }); InitDebugRoom(); }

void Game::LoadAndStart(int slot) {
    currentSlot = slot; InitGame();
    if (DataManager::LoadGame(slot, player, floor, currentDungeonId, unlockedDungeonId, maxFloors, storageItems, storageEquip, isPortfolioMode)) {
        player->RecalculateStats();
        player->undyingUsed = false;

        if (floor == 0) { state = STATE_HOME; dungeon.Generate(true, 0, currentDungeonId, unlockedDungeonId); AudioManager::PlayBGM(BGM_HOME); }
        else {
            state = STATE_DUNGEON;
            dungeon.Generate(false, floor, currentDungeonId, unlockedDungeonId);

            int maxF = (currentDungeonId == 0) ? 30 : (currentDungeonId == 1) ? 50 : 100;
            if (isPortfolioMode) maxF = 3;
            if (floor == maxF) {
                dungeon.portalPos = dungeon.stairsDownPos;
                dungeon.stairsDownPos = { -999, -999, -999 };
            }

            SpawnEnemies(10 + floor);
            AudioManager::PlayBGM(BGM_DUNGEON);
        }
        Vector3 startPos = dungeon.GetStartPosition(); player->position = { startPos.x, 0.5f, startPos.z };
    }
    else { InitGame(); }
}

void Game::NewGameAndStart(int slot) { currentSlot = slot; InitGame(); }

void Game::SaveCurrentSlot() {
    if (player) {
        DataManager::SaveGame(currentSlot, player, floor, currentDungeonId, unlockedDungeonId, maxFloors, storageItems, storageEquip, isPortfolioMode);
        AudioManager::PlaySE(SE_SAVE);
    }
}

void Game::SpawnEnemies(int count) {
    if (state == STATE_HOME) return;
    enemies.clear();

    int spawnCount = count;
    if (spawnCount > 25) spawnCount = 25;
    int pLevel = player ? player->level : 1;

    if (isPortfolioMode) {
        if (floor == 1) {
            int eLv = fmaxf(30, (30 + pLevel) / 2);
            for (int i = 0; i < spawnCount; i++) {
                enemies.push_back(Enemy(dungeon.GetRandomFloorPos(), DataManager::GetRandomEnemyForFloor(30, 0), eLv));
            }
        }
        else if (floor == 2) {
            if (dungeon.bossSpawnPos.x != -999) {
                int bossLv = 50;
                if (pLevel > 50) bossLv = 50 + (int)((pLevel - 50) * 0.6f);

                Enemy boss(dungeon.bossSpawnPos, DataManager::GetBossEnemy(30, 0), bossLv);
                boss.maxHp *= 3.0f; boss.hp = boss.maxHp; boss.delayedHp = boss.maxHp;
                boss.radius = 1.5f; boss.isBoss = true;
                enemies.push_back(boss);
            }
            bossDefeated = false;
        }
        else if (floor == 3) {
            if (dungeon.bossSpawnPos.x != -999) {
                int bossLv = 100;
                if (pLevel > 100) bossLv = 100 + (int)((pLevel - 100) * 0.7f);

                Enemy boss(dungeon.bossSpawnPos, DataManager::GetBossEnemy(100, 2), bossLv);
                boss.maxHp *= 3.0f; boss.hp = boss.maxHp; boss.delayedHp = boss.maxHp;
                boss.radius = 1.5f; boss.isBoss = true;
                enemies.push_back(boss);
            }
            bossDefeated = false;
        }
        return;
    }

    if (floor > 0 && floor % 10 == 5) return;

    int baseFloorLevel = floor;
    if (currentDungeonId == 1) baseFloorLevel += 30;
    if (currentDungeonId == 2) baseFloorLevel += 60;

    if (floor > 0 && floor % 10 == 0) {
        if (dungeon.bossSpawnPos.x != -999) {
            int baseBossLevel = baseFloorLevel + 5;
            int bossLevel = baseBossLevel;
            if (pLevel > baseBossLevel) {
                bossLevel = baseBossLevel + (int)((pLevel - baseBossLevel) * 0.6f);
            }

            Enemy boss(dungeon.bossSpawnPos, DataManager::GetBossEnemy(floor, currentDungeonId), bossLevel);
            boss.maxHp *= 3.0f; boss.hp = boss.maxHp; boss.delayedHp = boss.maxHp;
            boss.radius = 1.5f; boss.isBoss = true;
            enemies.push_back(boss);
        }
        bossDefeated = false;
        return;
    }

    for (int i = 0; i < spawnCount; i++) {
        EnemyData eData = DataManager::GetRandomEnemyForFloor(floor, currentDungeonId);

        int enemyLevel = baseFloorLevel;
        if (eData.minFloor >= 10 || currentDungeonId >= 1) {
            if (pLevel > baseFloorLevel) {
                enemyLevel = baseFloorLevel + (int)((pLevel - baseFloorLevel) * 0.5f);
            }
        }
        else {
            if (pLevel > baseFloorLevel + 3) {
                enemyLevel = baseFloorLevel + (int)((pLevel - baseFloorLevel) * 0.4f);
            }
        }
        enemyLevel += GetRandomValue(-1, 1);
        if (enemyLevel < 1) enemyLevel = 1;

        enemies.push_back(Enemy(dungeon.GetRandomFloorPos(), eData, enemyLevel));
    }
}

void Game::Run() { while (!WindowShouldClose()) { Update(); Draw(); } }

void Game::UpdateDebugRoom() {
    AudioManager::Update(); UpdateCamera(&camera, CAMERA_FREE);
    for (auto& e : enemies) e.animFrameCounter++;
    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_TAB) || IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_RIGHT)) { state = STATE_TITLE; enemies.clear(); AudioManager::PlayBGM(BGM_TITLE); }
}

void Game::Update() {
    screenWidth = GetScreenWidth();
    screenHeight = GetScreenHeight();

    AudioManager::Update();

    float dt = GetFrameTime();
    ResultScreen::Update(dt);

    bool stopPlayer = showMenu || showPrompt || showStorage || showReforgeMenu || showWarpMenu || showCraftMenu || showQuestMenu || state == STATE_TITLE || ResultScreen::isShowing;
    if (UI::showDetail) stopPlayer = true;

    if (stopPlayer) { UI::UpdatePadNavigation(); }
    UI::ClearInteractables();

    bool cancelInput = false;
    if (IsGamepadAvailable(0)) {
        if (stopPlayer || state == STATE_TITLE) {
            if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT)) cancelInput = true;
        }
    }

    if (IsKeyPressed(KEY_ESCAPE)) { cancelInput = true; }

    if (stopPlayer && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
        if (UI::showDetail) { UI::showDetail = false; AudioManager::PlaySE(SE_CLICK); }
        else if (UI::deleteConfirmSlot > 0) { UI::deleteConfirmSlot = 0; AudioManager::PlaySE(SE_CLICK); }
        else if (showPrompt) { showPrompt = false; sceneTimer = 1.0f; AudioManager::PlaySE(SE_CLICK); }
    }

    if (cancelInput) {
        AudioManager::PlaySE(SE_CLICK);
        if (ResultScreen::isShowing) ResultScreen::Close();
        else if (UI::showDetail) UI::showDetail = false;
        else if (UI::deleteConfirmSlot > 0) UI::deleteConfirmSlot = 0;
        else if (showPrompt) { showPrompt = false; sceneTimer = 1.0f; }
        else if (showMenu) showMenu = false;
        else if (showStorage) showStorage = false;
        else if (showReforgeMenu) showReforgeMenu = false;
        else if (showWarpMenu) showWarpMenu = false;
        else if (showCraftMenu) showCraftMenu = false;
        else if (showQuestMenu) showQuestMenu = false;
    }

    if (state == STATE_TITLE) return;
    if (state == STATE_DEBUG_ROOM) { UpdateDebugRoom(); return; }

    float gameDt = dt * fxManager.slowMotionFactor;

    if (state == STATE_GAMEOVER || state == STATE_GAMECLEAR) {
        if (IsMouseButtonPressed(0) || IsKeyPressed(KEY_SPACE) || IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN)) {
            ApplyDeathPenalty();
        }
        return;
    }

    if (IsKeyPressed(KEY_F1)) debugMode = !debugMode;
    if (IsKeyPressed(KEY_TAB) || IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_RIGHT)) {
        if (!UI::showDetail && !ResultScreen::isShowing) { showMenu = !showMenu; AudioManager::PlaySE(SE_CLICK); }
    }
    if (debugMode) { if (IsKeyPressed(KEY_N)) NextFloor(); if (IsKeyPressed(KEY_R)) ReturnHome(); }

    if (IsGamepadAvailable(0) && stopPlayer) {
        float mx = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X);
        float my = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_Y);
        if (fabs(mx) > 0.1f || fabs(my) > 0.1f) {
            Vector2 mousePos = GetMousePosition();
            mousePos.x += mx * 12.0f; mousePos.y += my * 12.0f;
            SetMousePosition((int)mousePos.x, (int)mousePos.y);
        }
    }

    Vector3 camOffset = Vector3Subtract(camera.position, camera.target);
    float dist = Vector3Length(camOffset);
    float horizontalDist = sqrtf(camOffset.x * camOffset.x + camOffset.z * camOffset.z);
    float pitch = atan2f(camOffset.y, horizontalDist);
    float yaw = atan2f(camOffset.x, camOffset.z);

    if (!stopPlayer) {
        if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
            Vector2 delta = GetMouseDelta();
            yaw -= delta.x * 0.01f * DataManager::keyConfig.mouseSensitivity;
            pitch += delta.y * 0.01f * DataManager::keyConfig.mouseSensitivity;
        }
        if (IsGamepadAvailable(0)) {
            float rx = GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_X);
            float ry = GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_Y);
            if (fabs(rx) > 0.2f || fabs(ry) > 0.2f) {
                yaw -= rx * 0.05f * DataManager::keyConfig.padSensitivity;
                pitch -= ry * 0.05f * DataManager::keyConfig.padSensitivity;
            }
        }
        float wheel = GetMouseWheelMove();
        if (wheel != 0) { dist -= wheel * 2.0f; }
    }

    float minPitch = 10.0f * DEG2RAD; float maxPitch = 80.0f * DEG2RAD;
    if (pitch < minPitch) pitch = minPitch; if (pitch > maxPitch) pitch = maxPitch;
    float minDist = 5.0f; float maxDist = 30.0f;
    if (dist < minDist) dist = minDist; if (dist > maxDist) dist = maxDist;

    camera.target = player->position;
    float newHorizontal = dist * cosf(pitch);
    camOffset.y = dist * sinf(pitch);
    camOffset.x = newHorizontal * sinf(yaw);
    camOffset.z = newHorizontal * cosf(yaw);
    camera.position = Vector3Add(camera.target, camOffset);

    Vector3 shake = fxManager.GetShakeOffset();
    camera.target = Vector3Add(camera.target, shake);
    camera.position = Vector3Add(camera.position, shake);

    bool isHitStop = false;
    if (fxManager.hitStopTimer > 0.0f) {
        fxManager.hitStopTimer -= dt;
        isHitStop = true;
    }

    if (!isHitStop) {
        player->Update(camera, dungeon, enemies, fxManager, stopPlayer);
    }

    fxManager.Update(dt, dungeon);
    fxManager.UpdateHazards(dt, *player);
    fxManager.CheckProjectileCollisions(enemies, *player, dungeon);
    dungeon.UpdateVisibility(player->position);

    if (!stopPlayer) {
        if (player->hp <= 0 && player->undyingTimer <= 0.0f && state != STATE_HOME) {
            state = STATE_GAMEOVER;
            AudioManager::PlayBGM(BGM_NONE);
        }

        // 破壊された樽（Barrel）の破片・SE・アイテム＆ゴールド物理ドロップ
        for (auto& b : dungeon.barrels) {
            if (b.destroyed && !b.lootSpawned) {
                b.lootSpawned = true;

                Vector3 bCenter = Vector3Add(b.pos, { 0, 0.45f, 0 });
                fxManager.SpawnEffect(bCenter, { 0, 1, 0 }, FX_SMASH, Color{ 160, 110, 60, 255 }, 1.3f);
                fxManager.SpawnEffect(bCenter, { 0, 1, 0 }, FX_HIT, Color{ 110, 75, 35, 255 }, 1.6f);
                fxManager.ShakeScreen(0.08f, 0.18f);
                AudioManager::PlaySE(SE_REFORGE);

                int roll = GetRandomValue(1, 100);

                if (roll <= 55) {
                    int goldGain = GetRandomValue(15, 60);
                    player->gold += goldGain;
                    ResultScreen::RecordGold(goldGain);
                    fxManager.SpawnDamageText(Vector3Add(b.pos, { 0, 0.6f, 0 }), goldGain, false);
                    UI::AddSystemLog(TextFormat("+%d G", goldGain), YELLOW);
                }
                else if (roll <= 80) {
                    ItemData cfg = DataManager::GetItemConfigCopy(2);
                    if (cfg.id != -1) {
                        DroppedItem di;
                        di.pos = Vector3Add(b.pos, { 0, 0.5f, 0 });
                        di.data = cfg;
                        di.vel = {
                            (float)GetRandomValue(-15, 15) * 0.01f,
                            (float)GetRandomValue(25, 35) * 0.01f,
                            (float)GetRandomValue(-15, 15) * 0.01f
                        };
                        di.rotation = (float)GetRandomValue(0, 360);
                        droppedItems.push_back(di);
                    }
                }
                else {
                    int dropMatId = (GetRandomValue(1, 100) <= 60) ? 17 : GetRandomValue(10, 16);
                    ItemData cfg = DataManager::GetItemConfigCopy(dropMatId);
                    if (cfg.id != -1) {
                        DroppedItem di;
                        di.pos = Vector3Add(b.pos, { 0, 0.5f, 0 });
                        di.data = cfg;
                        di.vel = {
                            (float)GetRandomValue(-15, 15) * 0.01f,
                            (float)GetRandomValue(30, 40) * 0.01f,
                            (float)GetRandomValue(-15, 15) * 0.01f
                        };
                        di.rotation = (float)GetRandomValue(0, 360);
                        droppedItems.push_back(di);
                    }
                }
            }
        }

        for (int i = (int)enemies.size() - 1; i >= 0; i--) {
            if (!isHitStop) {
                enemies[i].Update(*player, dungeon, fxManager);
            }

            if (enemies[i].hp <= 0 && !enemies[i].isDying) {
                player->AddExp(enemies[i].expValue, fxManager);
                player->gold += enemies[i].data.gold;
                player->UpdateHuntQuest(enemies[i].data.id);

                ResultScreen::RecordKill(enemies[i].isBoss);
                ResultScreen::RecordGold(enemies[i].data.gold);

                if (enemies[i].isBoss) {
                    bossDefeated = true;
                    fxManager.TriggerBossDefeated();

                    Vector3 bPos = enemies[i].position;
                    fxManager.SpawnEffect(bPos, { 0, 1, 0 }, FX_EXPLOSION, GOLD, 5.5f);
                    for (int k = 0; k < 6; k++) {
                        float angle = k * 60.0f * DEG2RAD;
                        Vector3 subPos = Vector3Add(bPos, { cosf(angle) * 1.8f, 0.4f, sinf(angle) * 1.8f });
                        fxManager.SpawnEffect(subPos, { 0, 1, 0 }, FX_SMASH, PURPLE, 2.5f);
                    }

                    // ★ ボス撃破時のSEを鳴らし、バナーとログを表示（セーブは拠点帰還時に実行）
                    AudioManager::PlaySE(SE_SAVE);

                    bool isFinalBoss = isPortfolioMode ? (floor == 3) : (currentDungeonId == 2 && floor == 100);
                    std::string logMsg = isFinalBoss ? T("BOSS_BANNER_SUB_FINAL", "DEMON LORD SLAIN!") : T("BOSS_BANNER_TITLE", "BOSS DEFEATED!");
                    logs.insert(logs.begin(), { logMsg, 5.0f, GOLD });

                    int maxF = (currentDungeonId == 0) ? 30 : (currentDungeonId == 1) ? 50 : 100;
                    if (isPortfolioMode) {
                        if (floor == 3) {
                            state = STATE_GAMECLEAR;
                            AudioManager::PlayBGM(BGM_NONE);
                            ResultScreen::FinishSession(floor, true);
                        }
                    }
                    else if (floor == maxF) {
                        if (currentDungeonId == unlockedDungeonId && unlockedDungeonId < 2) {
                            unlockedDungeonId++; UI::AddSystemLog(T("LOG_NEXT_DUNGEON", "NEXT DUNGEON UNLOCKED!"), LIME);
                        }
                        if (currentDungeonId == 2) {
                            state = STATE_GAMECLEAR;
                            AudioManager::PlayBGM(BGM_NONE);
                            ResultScreen::FinishSession(floor, true);
                        }
                        else {
                            UI::AddSystemLog(T("LOG_DUNGEON_CLEAR", "DUNGEON CLEARED!"), GOLD);
                        }
                    }
                }

                for (int id : enemies[i].data.drops) {
                    ItemData cfg = DataManager::GetItemConfigCopy(id);
                    if (cfg.id != -1) {
                        float chance = cfg.dropChance;
                        if ((float)GetRandomValue(0, 10000) / 10000.0f <= chance) {
                            if (cfg.type == "EQUIP" || cfg.type == "ARMOR") {
                                cfg.modifierId = DataManager::GetRandomModifierId();
                                if (GetRandomValue(1, 100) <= 35) {
                                    cfg.element = GetRandomValue(ELEM_HELLFIRE, ELEM_ABYSS);
                                }
                                else {
                                    cfg.element = ELEM_NONE;
                                }
                            }

                            DroppedItem di;
                            di.pos = enemies[i].position;
                            di.pos.y += 0.5f;
                            di.data = cfg;
                            di.vel = {
                                (float)GetRandomValue(-15, 15) * 0.01f,
                                (float)GetRandomValue(30, 40) * 0.01f,
                                (float)GetRandomValue(-15, 15) * 0.01f
                            };
                            di.rotation = (float)GetRandomValue(0, 360);
                            droppedItems.push_back(di);

                            int dropTier = Player::GetItemTier(cfg);
                            if (dropTier >= 4) {
                                AudioManager::PlaySE(SE_REFORGE);
                                fxManager.ShakeScreen(0.15f, 0.25f);
                                UI::AddSystemLog("★ LEGENDARY ITEM DROPPED! ★", GOLD);
                            }
                        }
                    }
                }
                enemies[i].StartDeath();
            }
            if (enemies[i].isDead) { enemies.erase(enemies.begin() + i); }
        }

        if (!isHitStop) {
            Vector3 playerChest = Vector3Add(player->position, { 0, 0.6f, 0 });

            for (int i = (int)droppedItems.size() - 1; i >= 0; i--) {
                auto& item = droppedItems[i];
                float dist = Vector3Distance(player->position, item.pos);

                if (dist < 3.5f && item.pos.y <= 0.4f) {
                    Vector3 toPlayer = Vector3Subtract(playerChest, item.pos);
                    Vector3 pullDir = Vector3Normalize(toPlayer);
                    float pullSpeed = 10.0f + (3.5f - dist) * 4.0f;
                    item.pos = Vector3Add(item.pos, Vector3Scale(pullDir, pullSpeed * gameDt));
                    item.rotation += 400.0f * gameDt;
                }
                else {
                    Vector3 nextX = item.pos; nextX.x += item.vel.x;
                    if (!dungeon.CheckCollisionRadius(nextX, 0.2f)) { item.pos.x = nextX.x; }
                    else { item.vel.x *= -0.8f; }

                    Vector3 nextZ = item.pos; nextZ.z += item.vel.z;
                    if (!dungeon.CheckCollisionRadius(nextZ, 0.2f)) { item.pos.z = nextZ.z; }
                    else { item.vel.z *= -0.8f; }

                    item.pos.y += item.vel.y;
                    item.vel.y -= 2.0f * gameDt;

                    if (item.pos.y <= 0.2f) {
                        item.pos.y = 0.2f;
                        item.vel.y *= -0.5f;
                        item.vel.x *= 0.8f;
                        item.vel.z *= 0.8f;
                        if (fabsf(item.vel.y) < 0.05f) item.vel.y = 0;
                    }
                    item.rotation += 100.0f * gameDt * (fabsf(item.vel.x) + fabsf(item.vel.z));
                }

                if (dist < 0.7f) {
                    ItemData itemToPick = item.data;
                    if (player->AddToInventory(itemToPick)) {
                        UI::AddSystemLog(TextFormat(T("LOG_ITEM_FOUND", "Found: %s").c_str(), Player::GetFullItemName(itemToPick).c_str()), Player::GetItemRarityColor(itemToPick));
                        fxManager.SpawnEffect(item.pos, { 0, 1, 0 }, FX_HIT, Player::GetItemRarityColor(itemToPick));

                        ResultScreen::RecordItem();

                        int tier = Player::GetItemTier(itemToPick);
                        if (tier >= 4) {
                            AudioManager::PlaySE(SE_SAVE);
                        }
                        else {
                            AudioManager::PlaySE(SE_CLICK);
                        }

                        droppedItems.erase(droppedItems.begin() + i);
                    }
                }
            }
        }

        auto dist2D = [](Vector3 a, Vector3 b) { return Vector2Distance({ a.x, a.z }, { b.x, b.z }); };
        bool clickAction = IsMouseButtonPressed(0) || IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);

        if (state == STATE_DUNGEON && clickAction && player) {
            for (auto& spot : dungeon.gatherSpots) {
                if (!spot.gathered) {
                    float dist = Vector3Distance(player->position, spot.pos);
                    if (dist < 2.0f) {
                        spot.gathered = true;

                        ItemData mat = DataManager::GetItemConfigCopy(spot.materialItemId);
                        mat.count = spot.count;
                        player->AddToInventory(mat);

                        ResultScreen::RecordItem();

                        fxManager.SpawnEffect(spot.pos, { 0, 1, 0 }, FX_SMASH, spot.color, 1.5f);
                        AudioManager::PlaySE(SE_SAVE);

                        std::string gFmt = T("LOG_GATHER", "Gathered: %s x%d!");
                        UI::AddSystemLog(TextFormat(gFmt.c_str(), mat.name.c_str(), spot.count), spot.color);
                        break;
                    }
                }
            }
        }

        if (sceneTimer > 0) sceneTimer -= dt;
        else {
            if (state == STATE_HOME) {
                hoveredEntranceIndex = -1;
                for (int i = 0; i < 3; i++) {
                    if (dungeon.dungeonEntrances[i].x != -999 && dist2D(player->position, dungeon.dungeonEntrances[i]) < 2.0f) {
                        hoveredEntranceIndex = i; showPrompt = true;
                    }
                }
            }
            if (state == STATE_DUNGEON) {
                bool isBossFloor = (!isPortfolioMode && floor > 0 && floor % 10 == 0) || (isPortfolioMode && (floor == 2 || floor == 3));
                bool canUseExit = !isBossFloor || bossDefeated;
                bool isBossCenterPortal = (dungeon.bossSpawnPos.x != -999 && Vector3Distance(dungeon.portalPos, dungeon.bossSpawnPos) < 5.0f);

                if (canUseExit && dungeon.stairsDownPos.x != -999 && dist2D(player->position, dungeon.stairsDownPos) < 2.0f) {
                    showPrompt = true;
                }
                else if (isBossCenterPortal && canUseExit && dist2D(player->position, dungeon.portalPos) < 2.0f) {
                    showPrompt = true;
                }
                else if (!isBossCenterPortal && dungeon.portalPos.x != -999 && dist2D(player->position, dungeon.portalPos) < 2.0f) {
                    showPrompt = true;
                }
                else if (dungeon.stairsUpPos.x != -999 && dist2D(player->position, dungeon.stairsUpPos) < 2.0f) {
                    showPrompt = true;
                }
            }
        }

        // 回復部屋（回復の泉）: 触れた瞬間に即時全回復
        if (dungeon.healStationPos.x != -999 && dist2D(player->position, dungeon.healStationPos) < 2.2f) {
            if (player->hp < player->maxHp) {
                player->hp = player->maxHp;
                AudioManager::PlaySE(SE_HEAL);
                fxManager.SpawnEffect(Vector3Add(player->position, { 0, 0.8f, 0 }), { 0, 1, 0 }, FX_HIT, GREEN, 2.5f);
                fxManager.SpawnDamageText(Vector3Add(player->position, { 0, 0.5f, 0 }), 999);
                UI::AddSystemLog(T("LOG_HEAL_FULL", "Fountain of Life: HP fully restored!"), GREEN);
            }
        }

        if (state == STATE_HOME) {
            if (dungeon.storageBoxPos.x != -999 && dist2D(player->position, dungeon.storageBoxPos) < 2.0f && clickAction) { showStorage = true; AudioManager::PlaySE(SE_CLICK); }
            if (dungeon.reforgeStationPos.x != -999 && dist2D(player->position, dungeon.reforgeStationPos) < 2.0f && clickAction) { showReforgeMenu = true; AudioManager::PlaySE(SE_CLICK); }
            if (dungeon.portalPos.x != -999 && dist2D(player->position, dungeon.portalPos) < 2.0f && clickAction) { showWarpMenu = true; AudioManager::PlaySE(SE_CLICK); }
            if (dungeon.craftStationPos.x != -999 && dist2D(player->position, dungeon.craftStationPos) < 2.0f && clickAction) { showCraftMenu = true; AudioManager::PlaySE(SE_CLICK); }
            if (dungeon.questBoardPos.x != -999 && dist2D(player->position, dungeon.questBoardPos) < 2.0f && clickAction) { showQuestMenu = true; AudioManager::PlaySE(SE_CLICK); }
        }
    }

    for (int i = (int)logs.size() - 1; i >= 0; i--) { logs[i].life -= dt; if (logs[i].life <= 0) logs.erase(logs.begin() + i); }
}

void Game::ApplyDeathPenalty() {
    if (isPortfolioMode) {
        state = STATE_TITLE; isPortfolioMode = false; AudioManager::PlayBGM(BGM_TITLE); return;
    }
    if (state == STATE_GAMEOVER) {
        player->inventoryItems.clear(); logs.clear();
        UI::AddSystemLog(T("LOG_RETURN_HOME", "Returned to home..."), WHITE);
        UI::AddSystemLog(T("LOG_LOST_MATS", "Lost materials."), RED);
    }
    else {
        logs.clear();
        UI::AddSystemLog(T("LOG_CONGRATS", "CONGRATULATIONS!"), GOLD);
        UI::AddSystemLog(T("LOG_RETURN_HOME", "Returned to home."), WHITE);
    }
    player->hp = player->maxHp; ReturnHome();
}

void Game::NextFloor() {
    bool wasHome = (state == STATE_HOME);

    if (isPortfolioMode) {
        floor++; state = STATE_DUNGEON; bossDefeated = false;
        if (floor == 1) { dungeon.Generate(false, 1, currentDungeonId, unlockedDungeonId); SpawnEnemies(15); }
        else if (floor == 2) { dungeon.Generate(false, 10, currentDungeonId, unlockedDungeonId); SpawnEnemies(0); }
        else if (floor == 3) {
            dungeon.Generate(false, 100, currentDungeonId, unlockedDungeonId);
            dungeon.portalPos = dungeon.stairsDownPos;
            dungeon.stairsDownPos = { -999, -999, -999 };
            SpawnEnemies(0);
        }
        Vector3 startPos = dungeon.GetStartPosition(); player->position = { startPos.x, 0.5f, startPos.z };
        droppedItems.clear(); fxManager.projectiles.clear(); fxManager.effects.clear(); fxManager.damageTexts.clear();

        player->undyingUsed = false;
        player->undyingTimer = 0.0f;
        player->RecalculateStats();

        if (wasHome) ResultScreen::StartSession(currentDungeonId, floor);

        AudioManager::PlayBGM(BGM_DUNGEON); return;
    }

    floor++; if (floor > maxFloors[currentDungeonId]) maxFloors[currentDungeonId] = floor;
    state = STATE_DUNGEON; bossDefeated = false;
    dungeon.Generate(false, floor, currentDungeonId, unlockedDungeonId);

    int maxF = (currentDungeonId == 0) ? 30 : (currentDungeonId == 1) ? 50 : 100;
    if (floor == maxF) {
        dungeon.portalPos = dungeon.stairsDownPos;
        dungeon.stairsDownPos = { -999, -999, -999 };
    }

    Vector3 startPos = dungeon.GetStartPosition(); player->position = { startPos.x, 0.5f, startPos.z };
    droppedItems.clear(); fxManager.projectiles.clear(); fxManager.effects.clear(); fxManager.damageTexts.clear();

    player->undyingUsed = false;
    player->undyingTimer = 0.0f;
    player->RecalculateStats();

    if (wasHome) ResultScreen::StartSession(currentDungeonId, floor);

    SpawnEnemies(10 + floor);
    AudioManager::PlayBGM(BGM_DUNGEON);

    if (floor % 10 != 0 && floor % 10 != 5) {
        std::vector<int> candidateItemIds;
        int enemyLevel = floor;
        if (currentDungeonId == 1) enemyLevel += 30;
        if (currentDungeonId == 2) enemyLevel += 60;

        EnemyData currentEnemy = DataManager::GetRandomEnemyForFloor(enemyLevel, currentDungeonId); for (int id : currentEnemy.drops) candidateItemIds.push_back(id);
        EnemyData nextEnemy = DataManager::GetRandomEnemyForFloor(enemyLevel + 1, currentDungeonId); for (int id : nextEnemy.drops) candidateItemIds.push_back(id);
        for (const auto& pos : dungeon.treasureSpots) {
            ItemData item;
            if (!candidateItemIds.empty()) { int rndIdx = GetRandomValue(0, (int)candidateItemIds.size() - 1); item = DataManager::GetItemConfigCopy(candidateItemIds[rndIdx]); }
            if (item.id == -1 && !DataManager::itemConfigs.empty()) { int rndId = GetRandomValue(0, (int)DataManager::itemConfigs.size() - 1); item = DataManager::itemConfigs[rndId]; }

            if (item.id != -1) {
                if (item.type == "EQUIP" || item.type == "ARMOR") {
                    item.modifierId = DataManager::GetRandomModifierId();
                    if (GetRandomValue(1, 100) <= 35) {
                        item.element = GetRandomValue(ELEM_HELLFIRE, ELEM_ABYSS);
                    }
                    else {
                        item.element = ELEM_NONE;
                    }
                }
                DroppedItem di; di.pos = pos; di.pos.y = 0.2f; di.vel = { 0,0,0 }; di.rotation = (float)GetRandomValue(0, 360); di.data = item;
                droppedItems.push_back(di);
            }
        }
    }
}

void Game::WarpToFloor(int targetDungeon, int targetFloor) {
    currentDungeonId = targetDungeon; floor = targetFloor; state = STATE_DUNGEON; bossDefeated = false;
    dungeon.Generate(false, floor, currentDungeonId, unlockedDungeonId);

    int maxF = (currentDungeonId == 0) ? 30 : (currentDungeonId == 1) ? 50 : 100;
    if (isPortfolioMode) maxF = 3;
    if (floor == maxF) {
        dungeon.portalPos = dungeon.stairsDownPos;
        dungeon.stairsDownPos = { -999, -999, -999 };
    }

    Vector3 startPos = dungeon.GetStartPosition(); player->position = { startPos.x, 0.5f, startPos.z };
    droppedItems.clear(); fxManager.projectiles.clear(); fxManager.effects.clear(); fxManager.damageTexts.clear();

    player->undyingUsed = false;
    player->undyingTimer = 0.0f;
    player->RecalculateStats();

    ResultScreen::StartSession(currentDungeonId, floor);

    SpawnEnemies(10 + floor);
    showWarpMenu = false;
    AudioManager::PlayBGM(BGM_DUNGEON);
    AudioManager::PlaySE(SE_STAIRS);
}

// =============================================================================
// 拠点への帰還処理（★ ボスを倒してホームに戻った瞬間にセーブ実行）
// =============================================================================
void Game::ReturnHome() {
    int finishedFloor = floor;
    bool hadActiveSession = ResultScreen::isSessionActive;
    bool wasBossDefeated = bossDefeated; // 帰還前のボス討伐状態を保持

    floor = 0; state = STATE_HOME; bossDefeated = false;
    dungeon.Generate(true, 0, currentDungeonId, unlockedDungeonId);
    Vector3 startPos = dungeon.GetStartPosition(); player->position = { startPos.x, 0.5f, startPos.z };
    enemies.clear(); droppedItems.clear(); fxManager.projectiles.clear(); fxManager.effects.clear(); fxManager.damageTexts.clear();

    player->undyingUsed = false;
    player->undyingTimer = 0.0f;
    player->RecalculateStats();

    // ★ ボスを倒してホームに戻った瞬間にセーブを実行！
    if (wasBossDefeated) {
        SaveCurrentSlot();
        UI::AddSystemLog(T("LOG_AUTOSAVE", "GAME AUTOSAVED!"), GREEN);
    }

    if (hadActiveSession && finishedFloor > 0) {
        ResultScreen::FinishSession(finishedFloor, wasBossDefeated);
    }

    AudioManager::PlayBGM(BGM_HOME);
    AudioManager::PlaySE(SE_STAIRS);
}