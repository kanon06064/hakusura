#pragma once
#include "Definitions.h"
#include "raylib.h"
#include <string>

// ダンジョン潜入セッションの戦績データ
struct DungeonResultData {
    int dungeonId = 0;
    int startFloor = 1;
    int endFloor = 1;
    float sessionTimer = 0.0f;
    int enemiesKilled = 0;
    int bossesKilled = 0;
    int maxDamageDealt = 0;
    int goldEarned = 0;
    int itemsPicked = 0;
    bool isVictory = false;

    std::string rankStr = "B";
    Color rankColor = Color{ 100, 200, 255, 255 };
};

class ResultScreen {
public:
    static DungeonResultData sessionData;
    static bool isSessionActive;
    static bool isShowing;
    static float openTimer;

    // セッション計測管理
    static void StartSession(int dungeonId, int floor);
    static void Update(float dt);
    static void RecordKill(bool isBoss);
    static void RecordDamage(int dmg);
    static void RecordGold(int amount);
    static void RecordItem();
    static void FinishSession(int finalFloor, bool isVictory);

    // リザルト画面の描画（閉じられたら true を返す）
    static bool Draw(Font font);
    static void Close();

private:
    static void CalculateRank();
};