#pragma once
#include <string>

#include "core/setup.h"
#include "core/sim.h"

namespace tdos {

// セーブ 1 枠ぶんの内容（対戦の状態・出撃前設定・画面の状態）。
struct SaveData {
    SetupConfig setup;
    BattleSnapshot battle;
    int selectedFleetId = -1;
    int lastSquadronId = -1;
    Vec2 cameraCenter = {0.0, 0.0};
    bool cameraLocked = false;
};

// 値の検証はしない（不正な値もそのまま書く）。同じ入力からは同じ文字列。
std::string serializeSave(const SaveData& d);

// 成功で true（out を置き換え）。失敗は false で out は変えず、error（非 null のとき）に理由を入れる。
bool parseSave(const std::string& text, SaveData& out, std::string* error);

}  // namespace tdos
