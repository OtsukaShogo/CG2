#include "TestFramework.h"
#include "Audio/BgmTransition.h"
#include "Audio/SoundThrottle.h"
#include "Game/AudioTable.h"
#include "Game/FeedbackEvent.h"
#include "Game/FeedbackSpec.h"
#include "Math/MathUtil.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <set>
#include <string>

using namespace Engine;
using namespace Shooter;

namespace {

Vector3 V3(float x, float y, float z) { return Vector3{ x, y, z }; }

const FeedbackType kAllTypes[] = {
	FeedbackType::kBulletFired, FeedbackType::kBulletTrail, FeedbackType::kBulletGlow, FeedbackType::kBulletHitWall, FeedbackType::kBulletBounced,
	FeedbackType::kEnemyHit, FeedbackType::kEnemyKilled, FeedbackType::kPlayerHit, FeedbackType::kPlayerDied,
	FeedbackType::kPhaseCleared, FeedbackType::kBulletRecalled, FeedbackType::kBulletCaught, FeedbackType::kBulletStopped,
	FeedbackType::kEnemyFired, FeedbackType::kEnemyShotBounced, FeedbackType::kEnemyShotVanished, FeedbackType::kEnemyCharging,
};

const EffectId kAllEffects[] = {
	EffectId::kMuzzleFlash, EffectId::kBulletTrail, EffectId::kBulletGlow, EffectId::kBulletImpact, EffectId::kBounceSpark, EffectId::kEnemyHit,
	EffectId::kEnemyKill, EffectId::kPlayerHit, EffectId::kPlayerDeath, EffectId::kPhaseClear,
	EffectId::kRecallSpark, EffectId::kCatchFlash, EffectId::kStopPuff,
	EffectId::kEnemyMuzzle, EffectId::kEnemyShotSpark, EffectId::kEnemyShotPuff,
};

} // namespace

// ---- 出来事の入れ物 ----

TEST_CASE(FeedbackQueue_PushAndClear) {
	FeedbackQueue queue;
	CHECK(queue.GetEvents().empty());
	CHECK(queue.Push(FeedbackType::kEnemyHit, V3(1, 2, 3), V3(0, 0, 1)));
	CHECK(queue.Push(FeedbackType::kEnemyKilled, V3(4, 5, 6)));
	CHECK(queue.GetEvents().size() == 2);
	CHECK(queue.GetEvents()[0].type == FeedbackType::kEnemyHit);
	CHECK(NearlyEqual(queue.GetEvents()[0].position, V3(1, 2, 3)));
	CHECK(NearlyEqual(queue.GetEvents()[0].direction, V3(0, 0, 1)));
	CHECK(NearlyEqual(queue.GetEvents()[1].direction, V3(0, 0, 0))); // 向きを指定しなければ、0
	CHECK(queue.GetEvents()[0].level == 0);                          // 段階を指定しなければ、0
	CHECK(queue.Push(FeedbackType::kBulletBounced, V3(0, 1, 0), V3(-1, 0, 0), 2));
	CHECK(queue.GetEvents()[2].level == 2);
	CHECK(queue.GetEvents()[2].scale == 1.0f);                       // 大きさの倍率を指定しなければ、1
	CHECK(queue.Push(FeedbackType::kBulletGlow, V3(0, 1, 0), V3(0, 0, 0), 1, 0.25f));
	CHECK(queue.GetEvents()[3].scale == 0.25f);
	queue.Clear();
	CHECK(queue.GetEvents().empty());
}

TEST_CASE(FeedbackQueue_DropsBeyondLimit) {
	FeedbackQueue queue;
	int accepted = 0;
	for (size_t i = 0; i < FeedbackQueue::kMaxEventsPerFrame + 50; ++i) {
		accepted += queue.Push(FeedbackType::kBulletTrail, V3(0, 0, 0)) ? 1 : 0;
	}
	CHECK(static_cast<size_t>(accepted) == FeedbackQueue::kMaxEventsPerFrame); // 上限を超えた分は捨てる
	CHECK(queue.GetEvents().size() == FeedbackQueue::kMaxEventsPerFrame);
	queue.Clear();
	CHECK(queue.Push(FeedbackType::kBulletTrail, V3(0, 0, 0))); // 空にすれば、また入る
}

// ---- 出来事 → 効果音と演出 ----

TEST_CASE(FeedbackSpec_RequestedEventsHaveSounds) {
	// ご要望の効果音: 弾を撃つ・被弾（自機と敵）・撃破
	CHECK(GetFeedbackSpec(FeedbackType::kBulletFired).se == SeId::kShot);
	CHECK(GetFeedbackSpec(FeedbackType::kPlayerHit).se == SeId::kPlayerHit);
	CHECK(GetFeedbackSpec(FeedbackType::kEnemyHit).se == SeId::kEnemyHit);
	CHECK(GetFeedbackSpec(FeedbackType::kEnemyKilled).se == SeId::kEnemyKill);
}

TEST_CASE(FeedbackSpec_RequestedEventsHaveEffects) {
	// ご要望のパーティクル: 弾（銃口・軌跡・着弾）・敵の被弾・自機の被弾
	CHECK(GetFeedbackSpec(FeedbackType::kBulletFired).effect == EffectId::kMuzzleFlash);
	CHECK(GetFeedbackSpec(FeedbackType::kBulletTrail).effect == EffectId::kBulletTrail);
	CHECK(GetFeedbackSpec(FeedbackType::kBulletHitWall).effect == EffectId::kBulletImpact);
	CHECK(GetFeedbackSpec(FeedbackType::kEnemyHit).effect == EffectId::kEnemyHit);
	CHECK(GetFeedbackSpec(FeedbackType::kPlayerHit).effect == EffectId::kPlayerHit);
	CHECK(GetFeedbackSpec(FeedbackType::kEnemyKilled).effect == EffectId::kEnemyKill);
}

TEST_CASE(FeedbackSpec_EveryEventDoesSomething) {
	for (FeedbackType type : kAllTypes) {
		const FeedbackSpec spec = GetFeedbackSpec(type);
		CHECK(spec.se != SeId::kNone || spec.effect != EffectId::kNone); // 何も起きない出来事は、ない
	}
	// 毎フレーム出る軌跡と、壁の着弾は、鳴らさない（うるさくならないように）
	CHECK(GetFeedbackSpec(FeedbackType::kBulletTrail).se == SeId::kNone);
	CHECK(GetFeedbackSpec(FeedbackType::kBulletGlow).se == SeId::kNone);
	CHECK(GetFeedbackSpec(FeedbackType::kBulletHitWall).se == SeId::kNone);
}

// ---- 演出の設定 ----

TEST_CASE(FeedbackSpec_BurstsAreValid) {
	for (EffectId id : kAllEffects) {
		for (int level = 0; level <= 3; ++level) { // 跳弾の段階が上がっても、正しい設定のまま
			const EmitSettings b = MakeBurst(id, V3(0, 0, 1), level);
			CHECK(b.count > 0);
			CHECK(b.speedMin >= 0.0f && b.speedMin <= b.speedMax);
			CHECK(b.lifetimeMin > 0.0f && b.lifetimeMin <= b.lifetimeMax);
			CHECK(b.lifetimeMax < 2.0f);                   // 長く残りすぎない
			CHECK(b.sizeMin > 0.0f && b.sizeMin <= b.sizeMax);
			CHECK(b.endSizeRatio >= 0.0f && b.endSizeRatio <= 1.0f);
			CHECK(b.spreadAngle >= 0.0f && b.spreadAngle <= kPi + 1e-5f);
			CHECK(b.startColor.w > 0.0f);                  // 最初は見える
			CHECK(b.endColor.w <= b.startColor.w);         // 終わりに向けて、消えていく
		}
	}
}

TEST_CASE(FeedbackSpec_PhaseClearIsBigAndAudible) {
	const FeedbackSpec spec = GetFeedbackSpec(FeedbackType::kPhaseCleared);
	CHECK(spec.se == SeId::kPhaseClear);
	CHECK(spec.effect == EffectId::kPhaseClear);
	CHECK(std::strlen(GetSePath(SeId::kPhaseClear)) > 0);
	// フェーズを越えた演出は、敵の撃破より、派手
	CHECK(MakeBurst(EffectId::kPhaseClear, V3(0, 0, 1)).count > MakeBurst(EffectId::kEnemyKill, V3(0, 0, 1)).count);
}

TEST_CASE(FeedbackSpec_RecallHasSoundsAndEffects) {
	CHECK(GetFeedbackSpec(FeedbackType::kBulletRecalled).se == SeId::kRecall);
	CHECK(GetFeedbackSpec(FeedbackType::kBulletRecalled).effect == EffectId::kRecallSpark);
	CHECK(GetFeedbackSpec(FeedbackType::kBulletCaught).se == SeId::kCatch);
	CHECK(GetFeedbackSpec(FeedbackType::kBulletCaught).effect == EffectId::kCatchFlash);
	CHECK(GetFeedbackSpec(FeedbackType::kBulletStopped).se == SeId::kBulletStop);
	CHECK(GetFeedbackSpec(FeedbackType::kBulletStopped).effect == EffectId::kStopPuff);
	// 止まった光は、跳弾の色（段階で変わる）
	CHECK(MakeBurst(EffectId::kStopPuff, V3(0, 0, 0), 4).startColor.z == GetRicochetColor(4).z);
	// 呼び戻した瞬間の光は、自機へ向かう向きに飛ぶ
	const EmitSettings spark = MakeBurst(EffectId::kRecallSpark, V3(1, 0, 0), 2);
	CHECK(NearlyEqual(spark.direction, V3(1, 0, 0)));
	CHECK(spark.spreadAngle < kPi * 0.5f);
}

TEST_CASE(FeedbackSpec_BounceHasSoundAndSpark) {
	const FeedbackSpec spec = GetFeedbackSpec(FeedbackType::kBulletBounced);
	CHECK(spec.se == SeId::kBounce);
	CHECK(spec.effect == EffectId::kBounceSpark);
	CHECK(std::strlen(GetSePath(SeId::kBounce)) > 0);
	// 跳ね返りの火花は、壁の面の向きへ飛ぶ
	const EmitSettings spark = MakeBurst(EffectId::kBounceSpark, V3(-1, 0, 0), 1);
	CHECK(NearlyEqual(spark.direction, V3(-1, 0, 0)));
	CHECK(spark.spreadAngle < kPi * 0.5f);
}

TEST_CASE(FeedbackSpec_BulletGlowStaysCloseToTheBullet) {
	// 弾の周りの光は、半径1の弾に対する大きさ。弾の直径（2）の 1.7 倍以内に収め、球の輪郭を隠さない
	for (int level = 0; level <= 4; ++level) {
		const EmitSettings glow = MakeBurst(EffectId::kBulletGlow, V3(0, 0, 0), level);
		CHECK(glow.sizeMax <= 2.0f * 1.7f);
		CHECK(glow.sizeMin >= 2.0f);          // 弾より小さいと、光が見えない
		CHECK(glow.startColor.w <= 0.3f);     // 薄く重ねる
	}
}

TEST_CASE(FeedbackSpec_RicochetLevelMakesEffectsBigger) {
	// 跳ね返るほど、火花は多く・大きく、軌跡は太く、敵の火花は派手になる
	const Vector3 d = V3(0, 0, 1);
	for (int level = 0; level < 3; ++level) {
		CHECK(MakeBurst(EffectId::kBounceSpark, d, level + 1).count > MakeBurst(EffectId::kBounceSpark, d, level).count);
		CHECK(MakeBurst(EffectId::kBounceSpark, d, level + 1).sizeMax > MakeBurst(EffectId::kBounceSpark, d, level).sizeMax);
		CHECK(MakeBurst(EffectId::kBulletTrail, d, level + 1).sizeMax > MakeBurst(EffectId::kBulletTrail, d, level).sizeMax);
		CHECK(MakeBurst(EffectId::kEnemyHit, d, level + 1).count > MakeBurst(EffectId::kEnemyHit, d, level).count);
	}
	// 段階を使わない演出は、変わらない
	CHECK(MakeBurst(EffectId::kEnemyKill, d, 2).count == MakeBurst(EffectId::kEnemyKill, d, 0).count);
	CHECK(MakeBurst(EffectId::kMuzzleFlash, d, 2).sizeMax == MakeBurst(EffectId::kMuzzleFlash, d, 0).sizeMax);
	// 負の段階は、0 と同じ
	CHECK(MakeBurst(EffectId::kBounceSpark, d, -1).count == MakeBurst(EffectId::kBounceSpark, d, 0).count);
}

TEST_CASE(FeedbackSpec_RicochetColorsAreBlueAndGetBrighter) {
	// 青 → 空色 → 水色（緑の成分が増える）→ 明るい水色 → 白に近い青（赤の成分が増える）
	CHECK(GetRicochetColor(1).y > GetRicochetColor(0).y);
	CHECK(GetRicochetColor(2).y > GetRicochetColor(1).y);
	CHECK(GetRicochetColor(3).x > GetRicochetColor(2).x);
	CHECK(GetRicochetColor(4).x > GetRicochetColor(3).x);
	for (int level = 0; level <= 4; ++level) {
		const Vector4 color = GetRicochetColor(level);
		CHECK(color.w == 1.0f); // 弾の色は、透けない
		CHECK(color.z >= color.x && color.z >= color.y); // どの段階も、青が一番強い（敵の橙・赤の弾と、見分けられる）
		for (int other = 0; other < level; ++other) {
			const Vector4 a = GetRicochetColor(level);
			const Vector4 b = GetRicochetColor(other);
			CHECK(a.x != b.x || a.y != b.y || a.z != b.z); // 段階ごとに、見分けられる
		}
	}
	// 範囲外は、端の色
	CHECK(GetRicochetColor(9).x == GetRicochetColor(4).x);
	CHECK(GetRicochetColor(-1).y == GetRicochetColor(0).y);
}

TEST_CASE(FeedbackSpec_NoneProducesNothing) {
	CHECK(MakeBurst(EffectId::kNone, V3(0, 0, 1)).count == 0);
}

TEST_CASE(FeedbackSpec_DirectionalBurstsFollowDirection) {
	// 銃口の閃光: 撃つ向きへ。壁の火花: 壁の面の向きへ
	const Vector3 forward = V3(1, 0, 0);
	const EmitSettings muzzle = MakeBurst(EffectId::kMuzzleFlash, forward);
	CHECK(NearlyEqual(muzzle.direction, forward));
	CHECK(muzzle.spreadAngle < kPi * 0.5f);            // 前方に絞られている
	const EmitSettings impact = MakeBurst(EffectId::kBulletImpact, V3(0, 0, -1));
	CHECK(NearlyEqual(impact.direction, V3(0, 0, -1)));
	CHECK(impact.spreadAngle < kPi * 0.5f);
	// 敵の火花: 弾の進む向きと、反対（弾が来た側へ跳ね返る）
	const EmitSettings enemyHit = MakeBurst(EffectId::kEnemyHit, V3(0, 0, 1));
	CHECK(NearlyEqual(enemyHit.direction, V3(0, 0, -1)));
}

TEST_CASE(FeedbackSpec_NonDirectionalBurstsSpreadEverywhere) {
	for (EffectId id : { EffectId::kEnemyKill, EffectId::kPlayerHit, EffectId::kPlayerDeath, EffectId::kPhaseClear }) {
		const EmitSettings b = MakeBurst(id, V3(0, 0, 1));
		CHECK(b.spreadAngle >= kPi - 1e-4f);           // 全方向
	}
	// 向きの指定は、結果に影響しない
	CHECK(NearlyEqual(MakeBurst(EffectId::kEnemyKill, V3(0, 0, 1)).direction, MakeBurst(EffectId::kEnemyKill, V3(5, 0, 0)).direction));
}

TEST_CASE(FeedbackSpec_ImportantEventsAreBigger) {
	// 撃破や自機の死は、通常の被弾より、派手
	CHECK(MakeBurst(EffectId::kEnemyKill, V3(0, 0, 1)).count > MakeBurst(EffectId::kEnemyHit, V3(0, 0, 1)).count);
	CHECK(MakeBurst(EffectId::kPlayerDeath, V3(0, 0, 1)).count > MakeBurst(EffectId::kPlayerHit, V3(0, 0, 1)).count);
}

// ---- 音の表 ----

TEST_CASE(AudioTable_AllSoundsHavePathsAndValidVolumes) {
	for (int i = static_cast<int>(SeId::kShot); i < static_cast<int>(SeId::kCount); ++i) {
		const SeId id = static_cast<SeId>(i);
		CHECK(std::strlen(GetSePath(id)) > 0);
		CHECK(GetSeVolume(id) > 0.0f && GetSeVolume(id) <= 1.0f);
		CHECK(GetSeMinInterval(id) >= 0.0f);
	}
	for (int i = 0; i < static_cast<int>(BgmId::kCount); ++i) {
		const BgmId id = static_cast<BgmId>(i);
		CHECK(std::strlen(GetBgmPath(id)) > 0);
		CHECK(GetBgmVolume(id) > 0.0f && GetBgmVolume(id) <= 1.0f);
	}
}

TEST_CASE(AudioTable_NoneAndOutOfRangeAreSafe) {
	CHECK(std::strlen(GetSePath(SeId::kNone)) == 0);
	CHECK(GetSeVolume(SeId::kNone) == 0.0f);
	CHECK(std::strlen(GetSePath(SeId::kCount)) == 0);        // 範囲外でも、壊れない
	CHECK(std::strlen(GetBgmPath(BgmId::kCount)) == 0);
	CHECK(GetBgmVolume(BgmId::kCount) == 0.0f);
}

TEST_CASE(AudioTable_AllFilesExist) {
	// 表に書いた音のファイルが、すべてある（このテストのソースの1つ上（Project）が、ゲームの作業フォルダ）
	const std::filesystem::path projectDir = std::filesystem::path(__FILE__).parent_path().parent_path();
	for (int i = static_cast<int>(SeId::kShot); i < static_cast<int>(SeId::kCount); ++i) {
		const std::filesystem::path path = projectDir / GetSePath(static_cast<SeId>(i));
		const bool exists = std::filesystem::exists(path);
		CHECK(exists);
		if (!exists) {
			std::printf("    missing: %s\n", path.string().c_str());
		}
	}
	for (int i = 0; i < static_cast<int>(BgmId::kCount); ++i) {
		const std::filesystem::path path = projectDir / GetBgmPath(static_cast<BgmId>(i));
		const bool exists = std::filesystem::exists(path);
		CHECK(exists);
		if (!exists) {
			std::printf("    missing: %s\n", path.string().c_str());
		}
	}
}

TEST_CASE(AudioTable_EachBgmHasItsOwnFile) {
	// 画面ごとの BGM は、それぞれ別の曲
	std::set<std::string> paths;
	for (int i = 0; i < static_cast<int>(BgmId::kCount); ++i) {
		paths.insert(GetBgmPath(static_cast<BgmId>(i)));
	}
	CHECK(paths.size() == static_cast<size_t>(BgmId::kCount));
}

TEST_CASE(AudioTable_EveryRequestedSoundExists) {
	// 被弾（自機・敵）・弾を撃つ・撃破・決定
	std::set<int> ids;
	for (SeId id : { SeId::kShot, SeId::kPlayerHit, SeId::kEnemyHit, SeId::kEnemyKill, SeId::kConfirm }) {
		ids.insert(static_cast<int>(id));
		CHECK(std::strlen(GetSePath(id)) > 0);
	}
	CHECK(ids.size() == 5);
}

// ---- 鳴らす間隔の間引き ----

namespace {

// ゲームの音の表（パスと間隔）で、エンジンの間引き（SoundThrottle）を試す
bool TryPlaySe(SoundThrottle& throttle, SeId id) {
	return throttle.TryPlay(GetSePath(id), GetSeMinInterval(id));
}

} // namespace

TEST_CASE(SoundThrottle_FirstPlayIsAllowedThenBlocked) {
	SoundThrottle throttle;
	CHECK(TryPlaySe(throttle, SeId::kShot));      // 最初は鳴らせる
	CHECK(!TryPlaySe(throttle, SeId::kShot));     // 直後は、間引く
	CHECK(TryPlaySe(throttle, SeId::kEnemyKill)); // 別の音は、独立
}

TEST_CASE(SoundThrottle_AllowsAgainAfterInterval) {
	SoundThrottle throttle;
	CHECK(TryPlaySe(throttle, SeId::kShot));
	throttle.Update(GetSeMinInterval(SeId::kShot) * 0.5f);
	CHECK(!TryPlaySe(throttle, SeId::kShot));     // 間隔の途中
	throttle.Update(GetSeMinInterval(SeId::kShot) * 0.6f);
	CHECK(TryPlaySe(throttle, SeId::kShot));      // 間隔が過ぎた
}

TEST_CASE(SoundThrottle_LimitsRapidEventsToIntervalRate) {
	// 60fps で、毎フレーム鳴らそうとしても、間隔ぶんしか鳴らない（10秒で、約 10 / 間隔 回）
	SoundThrottle throttle;
	int played = 0;
	for (int i = 0; i < 600; ++i) {
		throttle.Update(1.0f / 60.0f);
		played += TryPlaySe(throttle, SeId::kShot) ? 1 : 0;
	}
	const float expected = 10.0f / GetSeMinInterval(SeId::kShot);
	CHECK(played >= expected * 0.8f && played <= expected + 1.0f);
	CHECK(played < 600);
}

TEST_CASE(SoundThrottle_EmptyKeyAndResetAndZeroInterval) {
	SoundThrottle throttle;
	CHECK(!TryPlaySe(throttle, SeId::kNone));    // 鳴らさない指定（パスが空）は、常に false
	CHECK(!TryPlaySe(throttle, SeId::kCount));
	CHECK(TryPlaySe(throttle, SeId::kConfirm));
	throttle.Reset();
	CHECK(TryPlaySe(throttle, SeId::kConfirm));  // リセットすれば、すぐ鳴らせる
	throttle.Update(100.0f);                     // 長い時間が過ぎても、おかしくならない
	CHECK(TryPlaySe(throttle, SeId::kConfirm));
	CHECK(throttle.TryPlay("a", 0.0f));          // 間隔 0 なら、間引かない
	CHECK(throttle.TryPlay("a", 0.0f));
}

// ---- BGM の切り替え ----

TEST_CASE(BgmTransition_SameTrackKeepsPlaying) {
	CHECK(DecideBgmTransition("a.mp3", true, "a.mp3") == BgmTransition::kKeep);   // 同じ曲が再生中: 続ける
}

TEST_CASE(BgmTransition_DifferentTrackSwitches) {
	CHECK(DecideBgmTransition("a.mp3", true, "b.mp3") == BgmTransition::kSwitch);
}

TEST_CASE(BgmTransition_NotPlayingOrNothingSwitches) {
	CHECK(DecideBgmTransition("a.mp3", false, "a.mp3") == BgmTransition::kSwitch); // 同じ曲でも、止まっていれば、始める
	CHECK(DecideBgmTransition("", false, "a.mp3") == BgmTransition::kSwitch);
	CHECK(DecideBgmTransition("", true, "a.mp3") == BgmTransition::kSwitch);
}

TEST_CASE(BgmTransition_ScenesSwitchToTheirOwnTracks) {
	// タイトル → チュートリアル → ゲーム → クリア・ゲームオーバーで、曲が切り替わる。
	// 始め直しの指定がなければ、同じ曲は、そのまま続く
	const std::string game = GetBgmPath(BgmId::kGame);
	CHECK(DecideBgmTransition(GetBgmPath(BgmId::kTitle), true, GetBgmPath(BgmId::kTutorial)) == BgmTransition::kSwitch);
	CHECK(DecideBgmTransition(GetBgmPath(BgmId::kTutorial), true, game) == BgmTransition::kSwitch);
	CHECK(DecideBgmTransition(game, true, GetBgmPath(BgmId::kClear)) == BgmTransition::kSwitch);
	CHECK(DecideBgmTransition(game, true, GetBgmPath(BgmId::kGameOver)) == BgmTransition::kSwitch);
	CHECK(DecideBgmTransition(game, true, game) == BgmTransition::kKeep);
}

TEST_CASE(BgmTransition_RestartStartsSameTrackOver) {
	// やり直したとき: 同じ曲が再生中でも、最初から始め直す
	const std::string game = GetBgmPath(BgmId::kGame);
	CHECK(DecideBgmTransition(game, true, game, true) == BgmTransition::kSwitch);
	CHECK(DecideBgmTransition(game, true, game, false) == BgmTransition::kKeep);
}
