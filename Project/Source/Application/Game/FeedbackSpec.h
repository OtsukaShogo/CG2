#pragma once
#include "AudioTable.h"
#include "FeedbackEvent.h"
#include "EffectTemplates.h"

namespace Shooter {

/// <summary>
/// 出来事1件に対して、鳴らす効果音と、出す演出
/// </summary>
struct FeedbackSpec {
	SeId se = SeId::kNone;
	EffectId effect = EffectId::kNone;
};

/// <summary>
/// 出来事の種類から、効果音と演出を決める（対応表）
/// </summary>
[[nodiscard]] FeedbackSpec GetFeedbackSpec(FeedbackType type);

/// <summary>
/// 跳弾の段階ごとの色（弾の見た目と、軌跡・火花の色に使う）。
/// 0回: 黄、1回: 橙、2回: 赤、3回: 紅紫、4回以上: 紫。負の値は 0 として扱う
/// </summary>
[[nodiscard]] Engine::Vector4 GetRicochetColor(int bounces);

} // namespace Shooter
