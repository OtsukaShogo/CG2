#include "AudioTable.h"
#include <algorithm>

namespace Shooter {

namespace {

// 音量は、ファイルごとの大きさの違いをならしたうえで、何度も鳴る音（射撃・跳ね返り）を小さめにしてある

struct SeEntry {
	const char* path;
	float volume;
	float minInterval;
};

constexpr SeEntry kSeTable[static_cast<size_t>(SeId::kCount)] = {
	{ "", 0.0f, 0.0f },                                         // kNone
	{ "Resource/Audio/SE/player/shot.mp3", 0.35f, 0.06f },        // kShot（何度も撃つので、小さめ・間引く）
	{ "Resource/Audio/SE/player/damage.mp3", 0.80f, 0.10f },      // kPlayerHit（倒れたときも、この音）
	{ "Resource/Audio/SE/enemy/damage.mp3", 0.70f, 0.05f },       // kEnemyHit
	{ "Resource/Audio/SE/enemy/death.mp3", 0.70f, 0.08f },        // kEnemyKill
	{ "Resource/Audio/SE/confirm.mp3", 0.55f, 0.10f },            // kConfirm
	{ "Resource/Audio/SE/player/bound.mp3", 0.50f, 0.05f },       // kBounce（次々に跳ね返るので、間引く）
	{ "Resource/Audio/SE/phase_clear.mp3", 0.70f, 0.30f },        // kPhaseClear（チュートリアルの「OK!」も、この音）
	{ "Resource/Audio/SE/cursor.mp3", 0.70f, 0.04f },             // kCursor
	{ "Resource/Audio/SE/player/absorption.mp3", 0.45f, 0.05f },  // kRecall（呼び戻しの音がないので、受け止めと同じ音を、小さめに）
	{ "Resource/Audio/SE/player/absorption.mp3", 0.60f, 0.05f },  // kCatch
	{ "Resource/Audio/SE/player/bullet_stop.mp3", 0.50f, 0.05f }, // kBulletStop
	{ "Resource/Audio/SE/enemy/shot.mp3", 0.90f, 0.08f },         // kEnemyShot（元の音が小さいので、大きめ。砲台が何台も撃つので、間引く）
	{ "Resource/Audio/SE/enemy/bound.mp3", 0.35f, 0.06f },        // kEnemyShotBounce
	{ "Resource/Audio/SE/enemy/audiostock_14456.mp3", 0.50f, 0.10f }, // kTurretCharge
};

struct BgmEntry {
	const char* path;
	float volume;
};

constexpr BgmEntry kBgmTable[static_cast<size_t>(BgmId::kCount)] = {
	{ "Resource/Audio/BGM/title.mp3", 0.35f },    // kTitle
	{ "Resource/Audio/BGM/tutorial.mp3", 0.28f }, // kTutorial
	{ "Resource/Audio/BGM/game.mp3", 0.38f },     // kGame
	{ "Resource/Audio/BGM/claer.mp3", 0.28f },    // kClear（ファイル名は claer.mp3 のまま）
	{ "Resource/Audio/BGM/over.mp3", 0.30f },     // kGameOver
};

const SeEntry& SeEntryOf(SeId id) {
	const size_t index = static_cast<size_t>(id);
	return kSeTable[index < static_cast<size_t>(SeId::kCount) ? index : 0];
}

} // namespace

const char* GetSePath(SeId id) { return SeEntryOf(id).path; }
float GetSeVolume(SeId id) { return SeEntryOf(id).volume; }
float GetSeMinInterval(SeId id) { return SeEntryOf(id).minInterval; }

const char* GetBgmPath(BgmId id) {
	const size_t index = static_cast<size_t>(id);
	return index < static_cast<size_t>(BgmId::kCount) ? kBgmTable[index].path : "";
}

float GetBgmVolume(BgmId id) {
	const size_t index = static_cast<size_t>(id);
	return index < static_cast<size_t>(BgmId::kCount) ? kBgmTable[index].volume : 0.0f;
}

void SoundThrottle::Update(float deltaTime) {
	for (float& remaining : cooldown_) {
		remaining = (std::max)(0.0f, remaining - deltaTime);
	}
}

bool SoundThrottle::TryPlay(SeId id) {
	const size_t index = static_cast<size_t>(id);
	if (id == SeId::kNone || index >= cooldown_.size()) {
		return false;
	}
	if (cooldown_[index] > 0.0f) {
		return false;
	}
	cooldown_[index] = GetSeMinInterval(id);
	return true;
}

void SoundThrottle::Reset() {
	cooldown_.fill(0.0f);
}

BgmTransition DecideBgmTransition(const std::string& currentPath, bool currentIsPlaying, const std::string& nextPath, bool restart) {
	if (!restart && currentIsPlaying && !currentPath.empty() && currentPath == nextPath) {
		return BgmTransition::kKeep;
	}
	return BgmTransition::kSwitch;
}

} // namespace Shooter
