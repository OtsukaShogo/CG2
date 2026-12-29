#include "GameAudio.h"
#include <string>

using namespace Engine;

namespace Shooter {

void GameAudio::Initialize(AudioManager* audio, SoundLoader* loader) {
	player_.Initialize(audio, loader);

	// 表にあるすべてのファイルを読み込む
	for (int i = static_cast<int>(SeId::kShot); i < static_cast<int>(SeId::kCount); ++i) {
		player_.Preload(GetSePath(static_cast<SeId>(i)));
	}
	for (int i = 0; i < static_cast<int>(BgmId::kCount); ++i) {
		player_.Preload(GetBgmPath(static_cast<BgmId>(i)));
	}
}

void GameAudio::Shutdown() {
	player_.Shutdown();
}

void GameAudio::Update(float deltaTime) {
	player_.Update(deltaTime);
}

void GameAudio::PlaySe(SeId id) {
	if (id == SeId::kNone || id == SeId::kCount) {
		return;
	}
	// 間引きは、効果音の種類ごと（同じファイルを使う種類どうしでも、別々に間引く）
	player_.PlaySe(GetSePath(id), GetSeVolume(id), GetSeMinInterval(id), "se" + std::to_string(static_cast<int>(id)));
}

void GameAudio::PlayBgm(BgmId id, bool restart) {
	player_.PlayBgm(GetBgmPath(id), GetBgmVolume(id), restart);
}

void GameAudio::StopBgm() {
	player_.StopBgm();
}

void GameAudio::BeginSceneChange() {
	player_.BeginSceneChange();
}

void GameAudio::EndSceneChange() {
	player_.EndSceneChange();
}

} // namespace Shooter
