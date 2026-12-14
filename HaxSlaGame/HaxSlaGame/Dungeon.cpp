#include "Dungeon.h"
#include "DataManager.h" 
#include "raymath.h"
#include <math.h>
#include <algorithm>
#include <vector>

bool Room::Contains(int gx, int gy) { return (gx >= x && gx < x + width && gy >= y && gy < y + height); }
Vector3 Room::GetCenter() const { return { (float)x * TILE_SIZE + (float)width * TILE_SIZE / 2.0f, 0.5f, (float)y * TILE_SIZE + (float)height * TILE_SIZE / 2.0f }; }

Dungeon::Dungeon() {
    map.resize(MAX_MAP_WIDTH, std::vector<int>(MAX_MAP_HEIGHT, 2));
    discovered.resize(MAX_MAP_WIDTH, std::vector<bool>(MAX_MAP_HEIGHT, false));
    lastVisGridX = -9999;
    lastVisGridZ = -9999;
    Generate(true, 0, 0, 0);
}

void Dungeon::SnapToTile(Vector3& pos) {
    if (pos.x != -999) {
        pos.x = roundf(pos.x / TILE_SIZE) * TILE_SIZE;
        pos.z = roundf(pos.z / TILE_SIZE) * TILE_SIZE;
    }
}

void Dungeon::Generate(bool homeMode, int floor, int dungeonId, int unlockedDungeonId) {
    currentDungeonId = dungeonId;
    isHome = homeMode;
    rooms.clear();
    treasureSpots.clear();
    gatherSpots.clear();
    barrels.clear();
    lastVisGridX = -9999;
    lastVisGridZ = -9999;

    stairsDownPos = { -999,-999,-999 }; stairsUpPos = { -999,-999,-999 };
    storageBoxPos = { -999,-999,-999 }; portalPos = { -999,-999,-999 };
    healStationPos = { -999,-999,-999 }; reforgeStationPos = { -999,-999,-999 };
    craftStationPos = { -999,-999,-999 }; bossSpawnPos = { -999,-999,-999 };
    questBoardPos = { -999,-999,-999 };

    for (int i = 0; i < 3; i++) dungeonEntrances[i] = { -999,-999,-999 };

    if (homeMode) { currentWidth = 60; currentHeight = 60; }
    else {
        currentWidth = 40 + floor; currentHeight = 40 + floor;
        if (currentWidth > MAX_MAP_WIDTH) currentWidth = MAX_MAP_WIDTH;
        if (currentHeight > MAX_MAP_HEIGHT) currentHeight = MAX_MAP_HEIGHT;
    }

    for (int x = 0; x < MAX_MAP_WIDTH; x++) for (int y = 0; y < MAX_MAP_HEIGHT; y++) { map[x][y] = 2; discovered[x][y] = homeMode; }

    if (homeMode) {
        int cx = 30, cy = 30;

        Room centerRoom = { cx - 5, cy - 5, 10, 10, RT_NORMAL };
        rooms.push_back(centerRoom);
        for (int ry = centerRoom.y; ry < centerRoom.y + centerRoom.height; ry++)
            for (int rx = centerRoom.x; rx < centerRoom.x + centerRoom.width; rx++) map[rx][ry] = 0;

        Room topRoom = { cx - 4, cy - 18, 8, 8, RT_NORMAL };
        rooms.push_back(topRoom);
        for (int ry = topRoom.y; ry < topRoom.y + topRoom.height; ry++)
            for (int rx = topRoom.x; rx < topRoom.x + topRoom.width; rx++) map[rx][ry] = 0;
        DigCorridor(cx, cy, cx, cy - 14);

        Room bottomRoom = { cx - 4, cy + 10, 8, 8, RT_NORMAL };
        rooms.push_back(bottomRoom);
        for (int ry = bottomRoom.y; ry < bottomRoom.y + bottomRoom.height; ry++)
            for (int rx = bottomRoom.x; rx < bottomRoom.x + bottomRoom.width; rx++) map[rx][ry] = 0;
        DigCorridor(cx, cy, cx, cy + 14);

        Room leftRoom = { cx - 18, cy - 4, 8, 8, RT_NORMAL };
        rooms.push_back(leftRoom);
        for (int ry = leftRoom.y; ry < leftRoom.y + leftRoom.height; ry++)
            for (int rx = leftRoom.x; rx < leftRoom.x + leftRoom.width; rx++) map[rx][ry] = 0;
        DigCorridor(cx, cy, cx - 14, cy);

        Room rightRoom = { cx + 10, cy - 4, 8, 8, RT_NORMAL };
        rooms.push_back(rightRoom);
        for (int ry = rightRoom.y; ry < rightRoom.y + rightRoom.height; ry++)
            for (int rx = rightRoom.x; rx < rightRoom.x + rightRoom.width; rx++) map[rx][ry] = 0;
        DigCorridor(cx, cy, cx + 14, cy);

        portalPos = centerRoom.GetCenter(); portalPos.z -= 4.0f;
        storageBoxPos = centerRoom.GetCenter(); storageBoxPos.x -= 4.0f;
        craftStationPos = topRoom.GetCenter();
        healStationPos = bottomRoom.GetCenter();
        reforgeStationPos = leftRoom.GetCenter();
        questBoardPos = rightRoom.GetCenter();

        if (unlockedDungeonId >= 0) { dungeonEntrances[0] = centerRoom.GetCenter(); dungeonEntrances[0].x += 4.0f; dungeonEntrances[0].z -= 4.0f; dungeonEntrances[0].y = 0.0f; }
        if (unlockedDungeonId >= 1) { dungeonEntrances[1] = centerRoom.GetCenter(); dungeonEntrances[1].x += 4.0f; dungeonEntrances[1].z += 0.0f; dungeonEntrances[1].y = 0.0f; }
        if (unlockedDungeonId >= 2) { dungeonEntrances[2] = centerRoom.GetCenter(); dungeonEntrances[2].x += 4.0f; dungeonEntrances[2].z += 4.0f; dungeonEntrances[2].y = 0.0f; }

        OptimizeMap();
    }
    else {
        if (floor > 0 && floor % 10 == 0) GenerateBossFloor();
        else if (floor > 0 && floor % 10 == 5) GenerateRestFloor();
        else GenerateNormalFloor(floor);
        OptimizeMap();
    }

    SnapToTile(stairsDownPos); SnapToTile(stairsUpPos); SnapToTile(storageBoxPos);
    SnapToTile(portalPos); SnapToTile(healStationPos); SnapToTile(reforgeStationPos);
    SnapToTile(craftStationPos); SnapToTile(bossSpawnPos); SnapToTile(questBoardPos);
    for (int i = 0; i < 3; i++) SnapToTile(dungeonEntrances[i]);
}

void Dungeon::OptimizeMap() {
    for (int y = 0; y < currentHeight; y++) for (int x = 0; x < currentWidth; x++) {
        if (map[x][y] == 2) {
            bool nF = false; for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
                int nx = x + dx; int ny = y + dy; if (nx >= 0 && nx < currentWidth && ny >= 0 && ny < currentHeight && map[nx][ny] == 0) nF = true;
            }
            if (nF) map[x][y] = 1;
        }
    }
}

void Dungeon::GenerateRestFloor() {
    int cx = currentWidth / 2; int cy = currentHeight / 2;
    Room r1 = { cx - 5,cy + 5,10,10,RT_NORMAL }; Room r2 = { cx - 5,cy - 5,10,8,RT_HEAL }; Room r3 = { cx - 5,cy - 15,10,8,RT_NORMAL };
    rooms.push_back(r1); rooms.push_back(r2); rooms.push_back(r3);
    for (auto& r : rooms) for (int ry = r.y; ry < r.y + r.height; ry++) for (int rx = r.x; rx < r.x + r.width; rx++) map[rx][ry] = 0;
    DigCorridor(r1.GetCenter().x / TILE_SIZE, r1.GetCenter().z / TILE_SIZE, r2.GetCenter().x / TILE_SIZE, r2.GetCenter().z / TILE_SIZE);
    DigCorridor(r2.GetCenter().x / TILE_SIZE, r2.GetCenter().z / TILE_SIZE, r3.GetCenter().x / TILE_SIZE, r3.GetCenter().z / TILE_SIZE);
    stairsUpPos = r1.GetCenter(); stairsUpPos.y = 0.0f; portalPos = Vector3Add(stairsUpPos, { 3,0,0 });
    healStationPos = r2.GetCenter(); stairsDownPos = r3.GetCenter(); stairsDownPos.y = 0.0f;

    GatherSpot gs;
    gs.pos = Vector3Add(healStationPos, { 3.0f, 0.0f, 0.0f });
    gs.materialItemId = 17;
    gs.count = GetRandomValue(2, 3);
    gs.color = PURPLE;
    gs.gathered = false;
    gatherSpots.push_back(gs);
}

void Dungeon::GenerateBossFloor() {
    int cx = currentWidth / 2; int cy = currentHeight / 2;
    Room r1 = { cx - 6,cy + 10,12,8,RT_HEAL }; Room r2 = { cx - 15,cy - 15,30,20,RT_BOSS };
    rooms.push_back(r1); rooms.push_back(r2);
    for (auto& r : rooms) for (int ry = r.y; ry < r.y + r.height; ry++) for (int rx = r.x; rx < r.x + r.width; rx++) map[rx][ry] = 0;
    DigCorridor(r1.GetCenter().x / TILE_SIZE, r1.GetCenter().z / TILE_SIZE, r2.GetCenter().x / TILE_SIZE, r2.GetCenter().z / TILE_SIZE);
    stairsUpPos = r1.GetCenter(); stairsUpPos.y = 0.0f; healStationPos = Vector3Add(stairsUpPos, { -3,0,0 }); portalPos = Vector3Add(stairsUpPos, { 3,0,0 });
    bossSpawnPos = r2.GetCenter(); stairsDownPos = r2.GetCenter(); stairsDownPos.y = 0.0f;
}

void Dungeon::GenerateNormalFloor(int floor) {
    std::vector<RoomType> typeQueue = { RT_SMALL, RT_NORMAL, RT_LARGE, RT_TREASURE };
    int ex = 0; if (floor % 10 >= 1 && floor % 10 <= 4) ex = GetRandomValue(2, 3); else ex = GetRandomValue(3, 5);
    if (floor > 10) ex += (floor - 10) / 5;

    int tR = 4 + ex; if (tR > 20) tR = 20;
    while ((int)typeQueue.size() < tR) {
        int r = GetRandomValue(0, 100);
        if (r < 30) typeQueue.push_back(RT_SMALL);
        else if (r < 60) typeQueue.push_back(RT_NORMAL);
        else if (r < 80) typeQueue.push_back(RT_LARGE);
        else typeQueue.push_back(RT_TREASURE);
    }

    for (auto t : typeQueue) {
        int w, h;
        switch (t) {
        case RT_SMALL: w = GetRandomValue(4, 6); h = w; break;
        case RT_NORMAL: w = GetRandomValue(7, 9); h = w; break;
        case RT_LARGE: w = GetRandomValue(12, 16); h = w; break;
        case RT_TREASURE: w = 4; h = 4; break;
        default: w = 5; h = 5; break;
        }

        for (int k = 0; k < 50; k++) {
            int x = GetRandomValue(1, currentWidth - w - 1);
            int y = GetRandomValue(1, currentHeight - h - 1);
            bool ov = false;
            for (auto& r : rooms) {
                if (x < r.x + r.width + 2 && x + w + 2 > r.x && y < r.y + r.height + 2 && y + h + 2 > r.y) {
                    ov = true;
                    break;
                }
            }
            if (!ov) {
                rooms.push_back({ x,y,w,h,t });
                for (int ry = y; ry < y + h; ry++) {
                    for (int rx = x; rx < x + w; rx++) map[rx][ry] = 0;
                }
                if (rooms.size() > 1) {
                    Room& p = rooms[rooms.size() - 2];
                    DigCorridor(p.x + p.width / 2, p.y + p.height / 2, x + w / 2, y + h / 2);
                }
                if (t == RT_TREASURE) {
                    treasureSpots.push_back({ (float)(x * TILE_SIZE + w * TILE_SIZE / 2), 0.5f, (float)(y * TILE_SIZE + h * TILE_SIZE / 2) });
                }
                break;
            }
        }
    }

    std::vector<int> v;
    for (int i = 0; i < (int)rooms.size(); i++) if (rooms[i].type != RT_TREASURE) v.push_back(i);
    if (v.size() < 2) {
        v.clear();
        for (int i = 0; i < (int)rooms.size(); i++) v.push_back(i);
    }
    if (v.size() >= 1) {
        stairsUpPos = rooms[v[0]].GetCenter(); stairsUpPos.y = 0.0f;
        stairsDownPos = rooms[v.size() > 1 ? v.back() : v[0]].GetCenter(); stairsDownPos.y = 0.0f;
    }

    // 採取スポットの生成
    int gatherCount = GetRandomValue(2, 4);
    for (int i = 0; i < gatherCount && i < (int)rooms.size(); i++) {
        Room& r = rooms[i];
        if (r.type == RT_TREASURE) continue;

        int gx = GetRandomValue(r.x + 1, r.x + r.width - 2);
        int gy = GetRandomValue(r.y + 1, r.y + r.height - 2);
        Vector3 gPos = { (float)gx * TILE_SIZE, 0.0f, (float)gy * TILE_SIZE };

        if (Vector3Distance(gPos, stairsUpPos) < 4.0f) continue;
        if (stairsDownPos.x != -999 && Vector3Distance(gPos, stairsDownPos) < 4.0f) continue;

        GatherSpot spot;
        spot.pos = gPos;
        spot.gathered = false;

        if (GetRandomValue(1, 100) <= 50) {
            spot.materialItemId = 17;
            spot.count = GetRandomValue(1, 2);
            spot.color = PURPLE;
        }
        else {
            spot.materialItemId = GetRandomValue(10, 16);
            spot.count = GetRandomValue(2, 4);
            spot.color = (spot.materialItemId % 2 == 0) ? SKYBLUE : LIME;
        }
        gatherSpots.push_back(spot);
    }

    // 樽のプロシージャル生成
    for (const auto& r : rooms) {
        if (r.type == RT_BOSS) continue;

        int barrelCountInRoom = GetRandomValue(2, 4);
        for (int b = 0; b < barrelCountInRoom; b++) {
            int bx = (b % 2 == 0) ? (r.x + 1) : (r.x + r.width - 2);
            int by = (b / 2 == 0) ? (r.y + 1) : (r.y + r.height - 2);

            Vector3 bPos = { (float)bx * TILE_SIZE, 0.0f, (float)by * TILE_SIZE };

            if (stairsUpPos.x != -999 && Vector3Distance(bPos, stairsUpPos) < 3.5f) continue;
            if (stairsDownPos.x != -999 && Vector3Distance(bPos, stairsDownPos) < 3.5f) continue;

            BarrelProp bp;
            bp.pos = bPos;
            bp.radius = 0.45f;
            bp.hp = 1.0f;
            bp.destroyed = false;
            bp.rotation = (float)GetRandomValue(0, 360);

            barrels.push_back(bp);
        }
    }
}

void Dungeon::DigCorridor(int x1, int y1, int x2, int y2) {
    x1 = (int)fmaxf(0, fminf((float)x1, (float)currentWidth - 1)); x2 = (int)fmaxf(0, fminf((float)x2, (float)currentWidth - 1));
    y1 = (int)fmaxf(0, fminf((float)y1, (float)currentHeight - 1)); y2 = (int)fmaxf(0, fminf((float)y2, (float)currentHeight - 1));
    for (int x = (int)fminf(x1, x2); x <= (int)fmaxf(x1, x2); x++) map[x][y1] = 0;
    for (int y = (int)fminf(y1, y2); y <= (int)fmaxf(y1, y2); y++) map[x2][y] = 0;
}

void Dungeon::CastVisibilityRay(int x0, int y0, int x1, int y1) {
    int dx = abs(x1 - x0);
    int dy = abs(y1 - y0);
    int sx = (x0 < x1) ? 1 : -1;
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx - dy;

    int x = x0;
    int y = y0;

    while (true) {
        if (x >= 0 && x < currentWidth && y >= 0 && y < currentHeight) {
            discovered[x][y] = true;
            if (map[x][y] != 0 && !(x == x0 && y == y0)) {
                break;
            }
        }
        else {
            break;
        }

        if (x == x1 && y == y1) break;

        int e2 = 2 * err;
        if (e2 > -dy) {
            err -= dy;
            x += sx;
        }
        if (e2 < dx) {
            err += dx;
            y += sy;
        }
    }
}

void Dungeon::UpdateVisibility(Vector3 p, bool forceUpdate) {
    if (isHome) return;

    int gx = (int)floorf((p.x + TILE_SIZE / 2.0f) / TILE_SIZE);
    int gz = (int)floorf((p.z + TILE_SIZE / 2.0f) / TILE_SIZE);

    if (!forceUpdate && gx == lastVisGridX && gz == lastVisGridZ) {
        return;
    }

    lastVisGridX = gx;
    lastVisGridZ = gz;

    const int R = 6;

    for (int x = gx - R; x <= gx + R; x++) {
        CastVisibilityRay(gx, gz, x, gz - R);
        CastVisibilityRay(gx, gz, x, gz + R);
    }
    for (int y = gz - R; y <= gz + R; y++) {
        CastVisibilityRay(gx, gz, gx - R, y);
        CastVisibilityRay(gx, gz, gx + R, y);
    }
}

bool Dungeon::CheckBarrelCollision(Vector3 p, float r) {
    for (const auto& b : barrels) {
        if (b.destroyed) continue;
        float dSq = (p.x - b.pos.x) * (p.x - b.pos.x) + (p.z - b.pos.z) * (p.z - b.pos.z);
        float totalR = r + b.radius;
        if (dSq < totalR * totalR) return true;
    }
    return false;
}

// =============================================================================
// ダンジョン描画（採取クリスタル：回転停止＆1.5倍特大スケール対応）
// =============================================================================
void Dungeon::Draw(bool showExit) {
    bool hasWallModel = (DataManager::loadedModels.count("Dungeon_Wall") > 0);
    bool hasFloorModel = (DataManager::loadedModels.count("Dungeon_Floor") > 0);

    const float halfTile = TILE_SIZE * 0.5f;
    const float wallY = 0.92f;
    const float wallInset = 0.15f;
    const Vector3 wallScale = { 1.15f, 1.0f, 1.0f };

    Color floorTintCol = Color{ 220, 225, 235, 255 };
    Color wallTintCol = Color{ 230, 230, 235, 255 };

    if (isHome) {
        floorTintCol = Color{ 225, 235, 250, 255 };
        wallTintCol = Color{ 235, 240, 250, 255 };
    }
    else if (currentDungeonId == 1) {
        floorTintCol = Color{ 240, 200, 195, 255 };
        wallTintCol = Color{ 245, 190, 180, 255 };
    }
    else if (currentDungeonId == 2) {
        floorTintCol = Color{ 210, 190, 240, 255 };
        wallTintCol = Color{ 215, 185, 245, 255 };
    }

    for (int y = 0; y < currentHeight; y++) {
        for (int x = 0; x < currentWidth; x++) {
            if (!discovered[x][y]) continue;
            if (map[x][y] == 2) continue;
            Vector3 pos = { (float)x * TILE_SIZE, 0.0f, (float)y * TILE_SIZE };

            // 1. 床板（Floor）の描画
            if (map[x][y] == 0) {
                bool drawFloor = true;
                if (showExit && stairsDownPos.x != -999 && fabs(pos.x - stairsDownPos.x) < 0.1f && fabs(pos.z - stairsDownPos.z) < 0.1f) drawFloor = false;
                if (isHome) {
                    for (int i = 0; i < 3; i++) {
                        if (dungeonEntrances[i].x != -999 && fabs(pos.x - dungeonEntrances[i].x) < 0.1f && fabs(pos.z - dungeonEntrances[i].z) < 0.1f) {
                            drawFloor = false;
                        }
                    }
                }

                if (drawFloor) {
                    if (hasFloorModel) {
                        DrawModel(DataManager::loadedModels["Dungeon_Floor"].model, pos, 1.0f, floorTintCol);
                    }
                    else {
                        Color floorCol = isHome ? DARKBLUE : (currentDungeonId == 1 ? MAROON : (currentDungeonId == 2 ? DARKPURPLE : DARKGREEN));
                        DrawPlane(pos, { TILE_SIZE, TILE_SIZE }, floorCol);
                    }
                }
            }

            // 2. 壁マス（map == 1）の描画
            if (map[x][y] == 1) {
                if (hasWallModel) {
                    bool floorSouth = (y + 1 < currentHeight && map[x][y + 1] == 0);
                    bool floorNorth = (y - 1 >= 0 && map[x][y - 1] == 0);
                    bool floorEast = (x + 1 < currentWidth && map[x + 1][y] == 0);
                    bool floorWest = (x - 1 >= 0 && map[x - 1][y] == 0);

                    if (floorSouth) {
                        Vector3 wallPos = { pos.x, wallY, pos.z + halfTile + wallInset };
                        DrawModelEx(DataManager::loadedModels["Dungeon_Wall"].model, wallPos, { 0, 1, 0 }, 0.0f, wallScale, wallTintCol);
                    }
                    if (floorNorth) {
                        Vector3 wallPos = { pos.x, wallY, pos.z - halfTile - wallInset };
                        DrawModelEx(DataManager::loadedModels["Dungeon_Wall"].model, wallPos, { 0, 1, 0 }, 180.0f, wallScale, wallTintCol);
                    }
                    if (floorEast) {
                        Vector3 wallPos = { pos.x + halfTile + wallInset, wallY, pos.z };
                        DrawModelEx(DataManager::loadedModels["Dungeon_Wall"].model, wallPos, { 0, 1, 0 }, 90.0f, wallScale, wallTintCol);
                    }
                    if (floorWest) {
                        Vector3 wallPos = { pos.x - halfTile - wallInset, wallY, pos.z };
                        DrawModelEx(DataManager::loadedModels["Dungeon_Wall"].model, wallPos, { 0, 1, 0 }, 270.0f, wallScale, wallTintCol);
                    }
                }
                else {
                    DrawCube(pos, TILE_SIZE, 2.0f, TILE_SIZE, GRAY);
                }
            }
        }
    }

    // 樽の描画
    for (const auto& b : barrels) {
        if (b.destroyed) continue;
        if (!IsDiscovered(b.pos.x, b.pos.z)) continue;

        if (DataManager::loadedModels.count("Barrel") > 0) {
            DrawModelEx(DataManager::loadedModels["Barrel"].model, b.pos, { 0, 1, 0 }, b.rotation, { 1.0f, 1.0f, 1.0f }, WHITE);
        }
        else {
            DrawCylinder(b.pos, b.radius, b.radius, 0.9f, 12, BROWN);
            DrawCylinderWires(b.pos, b.radius, b.radius, 0.9f, 12, DARKBROWN);
        }
    }

    // 1. 下り階段（ダンジョン内）
    if (showExit && stairsDownPos.x != -999 && IsDiscovered(stairsDownPos.x, stairsDownPos.z)) {
        if (DataManager::loadedModels.count("Obj_StairsDown") > 0) {
            Vector3 sPos = stairsDownPos;
            sPos.y = -0.55f;
            DrawModelEx(DataManager::loadedModels["Obj_StairsDown"].model, sPos, { 0, 1, 0 }, 180.0f, { 1.0f, 1.0f, 1.0f }, WHITE);
        }
        else {
            DrawCube(stairsDownPos, 1.2f, 0.1f, 1.2f, GOLD);
        }
    }

    // 2. 上り階段
    if (stairsUpPos.x != -999 && IsDiscovered(stairsUpPos.x, stairsUpPos.z)) {
        if (DataManager::loadedModels.count("Obj_StairsDown") > 0) {
            Vector3 sPos = stairsUpPos;
            sPos.y = 0.85f;
            DrawModelEx(DataManager::loadedModels["Obj_StairsDown"].model, sPos, { 0, 1, 0 }, 0.0f, { 1.0f, 1.0f, 1.0f }, Color{ 180, 220, 255, 255 });
        }
        else {
            DrawCube(stairsUpPos, 1.2f, 0.1f, 1.2f, SKYBLUE);
        }
    }

    // 3. ホーム拠点の3つのダンジョン入口階段
    if (isHome) {
        for (int i = 0; i < 3; i++) {
            if (dungeonEntrances[i].x != -999 && IsDiscovered(dungeonEntrances[i].x, dungeonEntrances[i].z)) {
                Color tint = Color{ 245, 245, 250, 255 };
                if (i == 1) tint = Color{ 255, 160, 160, 255 };
                if (i == 2) tint = Color{ 210, 160, 255, 255 };

                if (DataManager::loadedModels.count("Obj_StairsDown") > 0) {
                    Vector3 ePos = dungeonEntrances[i];
                    ePos.y = -0.55f;
                    DrawModelEx(DataManager::loadedModels["Obj_StairsDown"].model, ePos, { 0, 1, 0 }, 0.0f, { 1.0f, 1.0f, 1.0f }, tint);
                }
                else {
                    DrawCube(dungeonEntrances[i], 1.2f, 0.1f, 1.2f, tint);
                }
            }
        }
    }

    // 倉庫の宝箱
    if (isHome && storageBoxPos.x != -999) {
        if (DataManager::loadedModels.count("Obj_Storage") > 0) {
            Vector3 cPos = storageBoxPos;
            cPos.y = 0.0f;
            DrawModelEx(DataManager::loadedModels["Obj_Storage"].model, cPos, { 0, 1, 0 }, 0.0f, { 1.2f, 1.2f, 1.2f }, Color{ 200, 160, 110, 255 });
        }
        else {
            DrawCube(storageBoxPos, 1.2f, 1.2f, 1.2f, BROWN);
        }
    }

    auto drawEnvTint = [](const std::string& key, Vector3 pos, Color tint) -> bool {
        if (DataManager::loadedModels.count(key) > 0) {
            DrawModel(DataManager::loadedModels[key].model, pos, 1.0f, tint);
            return true;
        }
        return false;
        };

    if (isHome && reforgeStationPos.x != -999) {
        if (!drawEnvTint("Obj_Reforge", reforgeStationPos, WHITE)) { DrawCube(reforgeStationPos, 1.2f, 1.2f, 1.2f, PURPLE); }
    }
    if (isHome && craftStationPos.x != -999) {
        if (!drawEnvTint("Obj_Craft", craftStationPos, WHITE)) { DrawCube(craftStationPos, 1.2f, 1.2f, 1.2f, ORANGE); }
    }

    bool isBossCenterPortal = (!isHome && bossSpawnPos.x != -999 && Vector3Distance(portalPos, bossSpawnPos) < 5.0f);
    bool canDrawPortal = !isBossCenterPortal || showExit;

    if (canDrawPortal && portalPos.x != -999 && IsDiscovered(portalPos.x, portalPos.z)) {
        double time = GetTime();
        float yOffset = sin(time * 2.0f) * 0.5f;
        Vector3 drawPosition = portalPos; drawPosition.y += yOffset;
        float rotationAngle = time * 90.0f;
        Vector3 rotationAxis = { 0.0f, 1.0f, 0.0f };

        if (DataManager::loadedModels.count("Obj_Portal") > 0) {
            DrawModelEx(DataManager::loadedModels["Obj_Portal"].model, drawPosition, rotationAxis, rotationAngle, { 1.0f, 1.0f, 1.0f }, WHITE);
        }
        else {
            DrawCylinder(drawPosition, 1.0f, 1.0f, 2.5f, 8, Fade(PURPLE, 0.8f));
        }
    }

    if (healStationPos.x != -999 && IsDiscovered(healStationPos.x, healStationPos.z)) {
        if (!drawEnvTint("Obj_Heal", healStationPos, WHITE)) {
            DrawCube(healStationPos, 1.5f, 0.5f, 1.5f, PINK);
            Vector3 crossV = Vector3Add(healStationPos, { 0, 0.5f, 0 });
            DrawCube(crossV, 0.3f, 1.0f, 0.3f, RED); DrawCube(crossV, 1.0f, 0.3f, 0.3f, RED);
        }
    }

    if (isHome && questBoardPos.x != -999) {
        if (!drawEnvTint("Obj_QuestBoard", questBoardPos, WHITE)) { DrawCube(questBoardPos, 2.0f, 2.0f, 0.2f, BEIGE); }
    }

    // =========================================================================
    // ★ 採取場所（GatherSpot）の3Dモデル描画（回転停止＆1.5倍特大サイズ）
    // =========================================================================
    float curTime = (float)GetTime();
    for (const auto& spot : gatherSpots) {
        if (!IsDiscovered(spot.pos.x, spot.pos.z)) continue;

        Vector3 cPos = spot.pos;

        if (!spot.gathered) {
            float pulse = sinf(curTime * 3.5f) * 0.12f;
            // 1.5倍に大型化したため、地面との設置バランスを考慮して高さを 0.55m に設定
            cPos.y = 0.55f + pulse;

            // 水晶・鉱石OBJ（Item_Mineral）: 回転させず固定（0度）、スケールを従来の1.25から1.5倍（1.875）に拡大！
            if (DataManager::loadedModels.count("Item_Mineral") > 0) {
                DrawModelEx(DataManager::loadedModels["Item_Mineral"].model, cPos, { 0, 1, 0 }, 0.0f, { 1.875f, 1.875f, 1.875f }, spot.color);
            }
            else {
                DrawCylinder(cPos, 0.08f, 0.50f, 1.05f, 6, Fade(spot.color, 0.85f));
                DrawCylinderWires(cPos, 0.08f, 0.50f, 1.05f, 6, Fade(WHITE, 0.95f));
            }

            // 足元に広がる光の波紋リング（特大クリスタルに合わせて半径を拡張）
            Vector3 auraBase = { spot.pos.x, 0.06f, spot.pos.z };
            float ringR = 1.15f + pulse * 0.6f;
            DrawCylinderWires(auraBase, ringR, ringR, 0.02f, 16, Fade(spot.color, 0.85f));
            DrawCylinder(auraBase, ringR * 0.7f, ringR * 0.7f, 0.01f, 16, Fade(spot.color, 0.25f));
        }
        else {
            // 採取後：光が消え、地面に埋もれた採掘済みの残骸
            cPos.y = 0.08f;
            if (DataManager::loadedModels.count("Item_Mineral") > 0) {
                DrawModelEx(DataManager::loadedModels["Item_Mineral"].model, cPos, { 0, 1, 0 }, 0.0f, { 0.95f, 0.45f, 0.95f }, Color{ 90, 95, 105, 255 });
            }
            else {
                DrawCube(cPos, 0.5f, 0.15f, 0.5f, DARKGRAY);
                DrawCubeWires(cPos, 0.5f, 0.15f, 0.5f, BLACK);
            }
        }
    }
}

bool Dungeon::IsWall(float x, float z) {
    int gx = (int)floorf((x + TILE_SIZE / 2) / TILE_SIZE);
    int gz = (int)floorf((z + TILE_SIZE / 2) / TILE_SIZE);
    if (gx < 0 || gx >= currentWidth || gz < 0 || gz >= currentHeight) return true;
    return map[gx][gz] != 0;
}

bool Dungeon::CheckCollisionRadius(Vector3 p, float r) {
    int minX = (int)floorf((p.x - r + TILE_SIZE / 2) / TILE_SIZE);
    int maxX = (int)floorf((p.x + r + TILE_SIZE / 2) / TILE_SIZE);
    int minZ = (int)floorf((p.z - r + TILE_SIZE / 2) / TILE_SIZE);
    int maxZ = (int)floorf((p.z + r + TILE_SIZE / 2) / TILE_SIZE);

    float rSq = r * r;

    for (int z = minZ; z <= maxZ; z++) {
        for (int x = minX; x <= maxX; x++) {
            if (x < 0 || x >= currentWidth || z < 0 || z >= currentHeight || map[x][z] != 0) {
                float cx = x * TILE_SIZE; float cz = z * TILE_SIZE; float halfT = TILE_SIZE / 2.0f;
                float closestX = fmaxf(cx - halfT, fminf(p.x, cx + halfT));
                float closestZ = fmaxf(cz - halfT, fminf(p.z, cz + halfT));
                float dx = p.x - closestX; float dz = p.z - closestZ;
                if (dx * dx + dz * dz < rSq) return true;
            }
        }
    }
    return false;
}

bool Dungeon::HasLineOfSight(Vector3 s, Vector3 e) {
    float d = Vector3Distance(s, e);
    Vector3 dir = Vector3Normalize(Vector3Subtract(e, s));
    for (float t = 0.5f; t < d; t += 0.5f) {
        Vector3 p = Vector3Add(s, Vector3Scale(dir, t));
        if (IsWall(p.x, p.z)) return false;
    }
    return true;
}

bool Dungeon::IsDiscovered(float x, float z) {
    int gx = (int)floorf((x + TILE_SIZE / 2) / TILE_SIZE);
    int gz = (int)floorf((z + TILE_SIZE / 2) / TILE_SIZE);
    return (gx >= 0 && gx < currentWidth && gz >= 0 && gz < currentHeight) ? discovered[gx][gz] : false;
}

Vector3 Dungeon::GetStartPosition() {
    if (stairsUpPos.x != -999) return stairsUpPos;
    return rooms.empty() ? Vector3{ 0,0,0 } : rooms[0].GetCenter();
}

Vector3 Dungeon::GetRandomFloorPos() {
    for (int i = 0; i < 50; i++) {
        int r = GetRandomValue(0, (int)rooms.size() - 1);
        if (rooms[r].type == RT_TREASURE || rooms[r].type == RT_HEAL || rooms[r].type == RT_BOSS) continue;

        int tx = GetRandomValue(rooms[r].x + 1, rooms[r].x + rooms[r].width - 2);
        int ty = GetRandomValue(rooms[r].y + 1, rooms[r].y + rooms[r].height - 2);
        Vector3 c = { (float)tx * TILE_SIZE + TILE_SIZE / 2.0f, 0.5f, (float)ty * TILE_SIZE + TILE_SIZE / 2.0f };

        if (stairsUpPos.x != -999 && Vector3Distance(c, stairsUpPos) < 8.0f) continue;
        if (stairsDownPos.x != -999 && Vector3Distance(c, stairsDownPos) < 5.0f) continue;

        if (!IsWall(c.x, c.z)) return c;
    }
    return{ 0,0,0 };
}