#include "FeedbackSpec.h"
#include <algorithm>
#include <cstdint>

using namespace Engine;

namespace Shooter {

namespace {

// 跳弾の段階ごとの色。敵の弾（橙・赤）と見分けやすいよう、すべて青系にし、
// 段階が上がるほど、明るく（青 → 空色 → 水色 → 明るい水色 → 白に近い青）なる
constexpr Vector4 kRicochetColors[] = {
	{ 0.25f, 0.45f, 1.0f, 1.0f }, // 0回: 青（撃ったばかり）
	{ 0.2f, 0.65f, 1.0f, 1.0f },  // 1回: 空色
	{ 0.2f, 0.88f, 1.0f, 1.0f },  // 2回: 水色
	{ 0.5f, 0.95f, 1.0f, 1.0f },  // 3回: 明るい水色
	{ 0.8f, 0.95f, 1.0f, 1.0f },  // 4回以上: 白に近い青
};
constexpr int kRicochetColorCount = static_cast<int>(sizeof(kRicochetColors) / sizeof(kRicochetColors[0]));

} // namespace

Vector4 GetRicochetColor(int bounces) {
	const int index = (std::min)((std::max)(bounces, 0), kRicochetColorCount - 1);
	return kRicochetColors[index];
}

FeedbackSpec GetFeedbackSpec(FeedbackType type) {
	switch (type) {
	case FeedbackType::kBulletFired:   return { SeId::kShot, EffectId::kMuzzleFlash };
	case FeedbackType::kBulletTrail:   return { SeId::kNone, EffectId::kBulletTrail };
	case FeedbackType::kBulletGlow:    return { SeId::kNone, EffectId::kBulletGlow };
	case FeedbackType::kBulletHitWall: return { SeId::kNone, EffectId::kBulletImpact };
	case FeedbackType::kBulletBounced: return { SeId::kBounce, EffectId::kBounceSpark };
	case FeedbackType::kBulletRecalled: return { SeId::kRecall, EffectId::kRecallSpark };
	case FeedbackType::kBulletCaught:  return { SeId::kCatch, EffectId::kCatchFlash };
	case FeedbackType::kBulletStopped: return { SeId::kBulletStop, EffectId::kStopPuff };
	case FeedbackType::kEnemyHit:      return { SeId::kEnemyHit, EffectId::kEnemyHit };
	case FeedbackType::kEnemyKilled:   return { SeId::kEnemyKill, EffectId::kEnemyKill };
	case FeedbackType::kPlayerHit:     return { SeId::kPlayerHit, EffectId::kPlayerHit };
	case FeedbackType::kPlayerDied:    return { SeId::kPlayerHit, EffectId::kPlayerDeath };
	case FeedbackType::kPhaseCleared:  return { SeId::kPhaseClear, EffectId::kPhaseClear };
	case FeedbackType::kEnemyFired:    return { SeId::kEnemyShot, EffectId::kEnemyMuzzle };
	case FeedbackType::kEnemyShotBounced: return { SeId::kEnemyShotBounce, EffectId::kEnemyShotSpark };
	case FeedbackType::kEnemyShotVanished: return { SeId::kNone, EffectId::kEnemyShotPuff };
	case FeedbackType::kEnemyCharging: return { SeId::kTurretCharge, EffectId::kNone }; // 見た目は、砲台の核と砲身が光る
	}
	return {};
}

} // namespace Shooter
