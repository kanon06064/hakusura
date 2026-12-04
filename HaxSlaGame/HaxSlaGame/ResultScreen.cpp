#include "ResultScreen.h"
#include "DataManager.h"
#include "AudioManager.h"
#include "raymath.h"
#include <math.h>

DungeonResultData ResultScreen::sessionData;
bool ResultScreen::isSessionActive = false;
bool ResultScreen::isShowing = false;
float ResultScreen::openTimer = 0.0f;

static std::string T(const std::string& key, const std::string& def) {
    if (DataManager::uiStrings.count(key)) return DataManager::uiStrings[key];
    return def;
}

void ResultScreen::StartSession(int dungeonId, int floor) {
    sessionData = DungeonResultData();
    sessionData.dungeonId = dungeonId;
    sessionData.startFloor = floor;
    sessionData.endFloor = floor;
    sessionData.sessionTimer = 0.0f;
    sessionData.enemiesKilled = 0;
    sessionData.bossesKilled = 0;
    sessionData.maxDamageDealt = 0;
    sessionData.goldEarned = 0;
    sessionData.itemsPicked = 0;
    sessionData.isVictory = false;

    isSessionActive = true;
    isShowing = false;
    openTimer = 0.0f;
}

void ResultScreen::Update(float dt) {
    if (isSessionActive && !isShowing) {
        sessionData.sessionTimer += dt;
    }
    if (isShowing) {
        openTimer += dt;
    }
}

void ResultScreen::RecordKill(bool isBoss) {
    if (!isSessionActive) return;
    sessionData.enemiesKilled++;
    if (isBoss) sessionData.bossesKilled++;
}

void ResultScreen::RecordDamage(int dmg) {
    if (!isSessionActive) return;
    if (dmg > sessionData.maxDamageDealt) {
        sessionData.maxDamageDealt = dmg;
    }
}

void ResultScreen::RecordGold(int amount) {
    if (!isSessionActive) return;
    sessionData.goldEarned += amount;
}

void ResultScreen::RecordItem() {
    if (!isSessionActive) return;
    sessionData.itemsPicked++;
}

void ResultScreen::CalculateRank() {
    int score = (sessionData.enemiesKilled * 120) +
        (sessionData.bossesKilled * 2500) +
        (sessionData.maxDamageDealt * 3) +
        (sessionData.goldEarned / 2) +
        (sessionData.itemsPicked * 80);

    float timePenalty = sessionData.sessionTimer * 4.0f;
    score -= (int)timePenalty;

    if (sessionData.isVictory) score += 3000;

    if (score >= 8000) {
        sessionData.rankStr = "S";
        sessionData.rankColor = Color{ 255, 215, 0, 255 }; // GOLD
    }
    else if (score >= 5000) {
        sessionData.rankStr = "A";
        sessionData.rankColor = Color{ 255, 80, 80, 255 };  // RED
    }
    else if (score >= 2500) {
        sessionData.rankStr = "B";
        sessionData.rankColor = Color{ 100, 200, 255, 255 }; // SKYBLUE
    }
    else {
        sessionData.rankStr = "C";
        sessionData.rankColor = Color{ 160, 230, 100, 255 }; // LIME
    }
}

void ResultScreen::FinishSession(int finalFloor, bool isVictory) {
    if (!isSessionActive) return;
    sessionData.endFloor = finalFloor;
    sessionData.isVictory = isVictory;
    isSessionActive = false;

    CalculateRank();

    isShowing = true;
    openTimer = 0.0f;
    AudioManager::PlaySE(SE_LEVELUP);
}

void ResultScreen::Close() {
    isShowing = false;
    openTimer = 0.0f;
    AudioManager::PlaySE(SE_CLICK);
}

bool ResultScreen::Draw(Font font) {
    if (!isShowing) return false;

    int sw = GetScreenWidth();
    int sh = GetScreenHeight();

    float bgAlpha = fminf(1.0f, openTimer * 3.0f);
    DrawRectangle(0, 0, sw, sh, Fade(BLACK, 0.85f * bgAlpha));

    int bw = 640;
    int bh = 540;
    int bx = (sw - bw) / 2;
    int by = (sh - bh) / 2;

    DrawRectangle(bx, by, bw, bh, Fade(Color{ 18, 22, 32, 255 }, 0.96f));
    DrawRectangleLinesEx({ (float)bx, (float)by, (float)bw, (float)bh }, 3, GOLD);
    DrawRectangleLinesEx({ (float)bx + 4, (float)by + 4, (float)bw - 8, (float)bh - 8 }, 1, Fade(SKYBLUE, 0.5f));

    // タイトル表示（C++側は完全英字フォールバック）
    std::string titleStr = sessionData.isVictory ? T("RESULT_TITLE_CLEAR", "DUNGEON CLEARED!") : T("RESULT_TITLE_RETURN", "EXPEDITION REPORT");
    Color titleCol = sessionData.isVictory ? GOLD : SKYBLUE;
    Vector2 tSize = MeasureTextEx(font, titleStr.c_str(), 32, 2);
    DrawTextEx(font, titleStr.c_str(), { (float)sw / 2 - tSize.x / 2 + 2, (float)by + 28 }, 32, 2, Fade(BLACK, 0.8f));
    DrawTextEx(font, titleStr.c_str(), { (float)sw / 2 - tSize.x / 2, (float)by + 26 }, 32, 2, titleCol);

    DrawLineEx({ (float)bx + 30, (float)by + 75 }, { (float)bx + bw - 30, (float)by + 75 }, 2, Fade(GRAY, 0.6f));

    int startY = by + 95;
    int lineH = 46;

    // 1. 踏破階層
    std::string floorStr = TextFormat("%s: B%dF -> B%dF", T("RESULT_FLOORS", "Floors").c_str(), sessionData.startFloor, sessionData.endFloor);
    DrawTextEx(font, floorStr.c_str(), { (float)bx + 50, (float)startY }, 22, 1, WHITE);

    // 2. 踏破タイム
    int totalSec = (int)sessionData.sessionTimer;
    int minutes = totalSec / 60;
    int seconds = totalSec % 60;
    std::string timeStr = TextFormat("%s: %02d:%02d", T("RESULT_TIME", "Time").c_str(), minutes, seconds);
    DrawTextEx(font, timeStr.c_str(), { (float)bx + 50, (float)startY + lineH }, 22, 1, WHITE);

    // 3. 総討伐数
    std::string killStr = TextFormat("%s: %d (%s: %d)", T("RESULT_KILLS", "Enemies Defeated").c_str(), sessionData.enemiesKilled, T("BOSS", "Boss").c_str(), sessionData.bossesKilled);
    DrawTextEx(font, killStr.c_str(), { (float)bx + 50, (float)startY + lineH * 2 }, 22, 1, WHITE);

    // 4. 最大瞬間ダメージ
    std::string dmgStr = TextFormat("%s: %d DMG", T("RESULT_MAX_DMG", "Max Damage").c_str(), sessionData.maxDamageDealt);
    DrawTextEx(font, dmgStr.c_str(), { (float)bx + 50, (float)startY + lineH * 3 }, 22, 1, ORANGE);

    // 5. 獲得ゴールド & 獲得アイテム
    std::string lootStr = TextFormat("%s: %d G  |  %s: %d", T("RESULT_GOLD", "Gold").c_str(), sessionData.goldEarned, T("RESULT_ITEMS", "Items").c_str(), sessionData.itemsPicked);
    DrawTextEx(font, lootStr.c_str(), { (float)bx + 50, (float)startY + lineH * 4 }, 22, 1, YELLOW);

    // 総合ランク評価
    int rankBoxX = bx + bw - 180;
    int rankBoxY = by + 120;
    DrawRectangle(rankBoxX, rankBoxY, 130, 150, Fade(BLACK, 0.7f));
    DrawRectangleLinesEx({ (float)rankBoxX, (float)rankBoxY, 130, 150 }, 2, sessionData.rankColor);

    std::string rankTitle = T("RESULT_RANK", "RANK");
    Vector2 rtSize = MeasureTextEx(font, rankTitle.c_str(), 16, 1);
    DrawTextEx(font, rankTitle.c_str(), { (float)rankBoxX + 65 - rtSize.x / 2, (float)rankBoxY + 12 }, 16, 1, LIGHTGRAY);

    Vector2 rSize = MeasureTextEx(font, sessionData.rankStr.c_str(), 72, 2);
    DrawTextEx(font, sessionData.rankStr.c_str(), { (float)rankBoxX + 65 - rSize.x / 2, (float)rankBoxY + 45 }, 72, 2, sessionData.rankColor);

    // 閉じるボタン
    Rectangle closeBtn = { (float)sw / 2 - 120, (float)by + bh - 75, 240, 48 };
    bool hover = CheckCollisionPointRec(GetMousePosition(), closeBtn);
    Color btnCol = hover ? ColorBrightness(MAROON, 0.2f) : MAROON;

    DrawRectangleRec(closeBtn, btnCol);
    DrawRectangleLinesEx(closeBtn, 2, RAYWHITE);

    std::string btnText = T("RESULT_CLOSE", "Return Home");
    Vector2 bSize = MeasureTextEx(font, btnText.c_str(), 18, 1);
    DrawTextEx(font, btnText.c_str(), { (float)closeBtn.x + closeBtn.width / 2 - bSize.x / 2, (float)closeBtn.y + closeBtn.height / 2 - bSize.y / 2 }, 18, 1, WHITE);

    bool confirmInput = (hover && IsMouseButtonPressed(0)) ||
        IsKeyPressed(KEY_ENTER) ||
        IsKeyPressed(KEY_SPACE) ||
        (IsGamepadAvailable(0) && IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN));

    if (confirmInput && openTimer >= 0.3f) {
        Close();
        return true;
    }

    return false;
}