#include "SoundPlayer.h"
#include "BgmTransition.h"
#include "SoundLoader.h"

namespace Engine {

void SoundPlayer::Initialize(AudioManager* audio, SoundLoader* loader) {
	audio_ = audio;
	loader_ = loader;
	throttle_.Reset();
	bgmVoice_ = kInvalidVoiceId;
	bgmPath_.clear();
}

void SoundPlayer::Shutdown() {
	StopBgm();
	audio_ = nullptr;
	loader_ = nullptr;
}

void SoundPlayer::Update(float deltaTime) {
	throttle_.Update(deltaTime);
}

void SoundPlayer::Preload(const std::string& path) {
	if (loader_) {
		(void)loader_->Load(path);
	}
}

void SoundPlayer::PlaySe(const std::string& path, float volume, float minInterval, const std::string& throttleKey) {
	if (!audio_ || !loader_ || path.empty() || !throttle_.TryPlay(throttleKey.empty() ? path : throttleKey, minInterval)) {
		return;
	}
	const Sound sound = loader_->Load(path);
	if (!sound) {
		return;
	}
	PlayParams params;
	params.volume = volume;
	(void)audio_->Play(sound, params);
}

void SoundPlayer::PlayBgm(const std::string& path, float volume, bool restart) {
	if (!audio_ || !loader_) {
		return;
	}
	bgmRequested_ = true;
	const bool playing = audio_->IsPlaying(bgmVoice_);
	if (DecideBgmTransition(bgmPath_, playing, path, restart) == BgmTransition::kKeep) {
		audio_->SetVolume(bgmVoice_, volume); // 曲は続けたまま、音量だけ、新しい指定に合わせる
		return;
	}
	StopBgm();
	const Sound sound = loader_->Load(path);
	if (!sound) {
		return;
	}
	PlayParams params;
	params.volume = volume;
	params.loop = true;
	bgmVoice_ = audio_->Play(sound, params);
	bgmPath_ = path;
}

void SoundPlayer::EndSceneChange() {
	if (!bgmRequested_) {
		StopBgm();
	}
}

void SoundPlayer::StopBgm() {
	if (audio_ && bgmVoice_ != kInvalidVoiceId) {
		audio_->Stop(bgmVoice_);
	}
	bgmVoice_ = kInvalidVoiceId;
	bgmPath_.clear();
}

} // namespace Engine
