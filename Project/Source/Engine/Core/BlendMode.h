#pragma once

namespace Engine {

/// <summary>
/// ブレンドモード（描画時の合成方法）の種類
/// </summary>
enum class BlendMode {
    kNone,             // ブレンドなし
    kNormal,           // 通常のブレンド（アルファブレンド）
    kAdd,              // 加算
    kSubtract,         // 減算
    kMultiply,         // 乗算
    kScreen,           // スクリーン
    kCountOfBlendMode, // ブレンドモードの数
};

/// <summary>
/// BlendModeの表示名一覧（ImGui等での表示用、BlendModeの並び順と対応）
/// </summary>
static constexpr const char* kBlendModeNames[] = {
    "None", "Normal", "Add", "Subtract", "Multiply", "Screen",
};

} // namespace Engine
