#include "SoundPlayer.h"

namespace Engine {

Sound SoundPlayer::GetSound(const std::string& path) {
	if (path.empty()) {
		return nullptr;
	}
	auto it = sounds_.find(path);
	if (it != sounds_.end()) {
		return it->second;
	}
	Sound sound = audio_ ? audio_->Load(path) : nullptr;
	sounds_[path] = sound; // 失敗（nullptr）も覚えておく（毎回、読み込みを試さないように）
	return sound;
}

void SoundPlayer::Initialize(AudioManager* audio) {
	audio_ = audio;
	sounds_.clear();
	throttle_.Reset();
	bgmVoice_ = kInvalidVoiceId;
	bgmPath_.clear();
}

void SoundPlayer::Shutdown() {
	StopBgm();
	sounds_.clear();
	audio_ = nullptr;
}

void SoundPlayer::Update(float deltaTime) {
	throttle_.Update(deltaTime);
}

void SoundPlayer::Preload(const std::string& path) {
	(void)GetSound(path);
}

void SoundPlayer::PlaySe(const std::string& path, float volume, float minInterval, const std::string& throttleKey) {
	if (!audio_ || path.empty() || !throttle_.TryPlay(throttleKey.empty() ? path : throttleKey, minInterval)) {
		return;
	}
	const Sound sound = GetSound(path);
	if (!sound) {
		return;
	}
	PlayParams params;
	params.volume = volume;
	(void)audio_->Play(sound, params);
}

void SoundPlayer::PlayBgm(const std::string& path, float volume, bool restart) {
	if (!audio_) {
		return;
	}
	const bool playing = audio_->IsPlaying(bgmVoice_);
	if (DecideBgmTransition(bgmPath_, playing, path, restart) == BgmTransition::kKeep) {
		audio_->SetVolume(bgmVoice_, volume); // 曲は続けたまま、音量だけ、新しい指定に合わせる
		return;
	}
	StopBgm();
	const Sound sound = GetSound(path);
	if (!sound) {
		return;
	}
	PlayParams params;
	params.volume = volume;
	params.loop = true;
	bgmVoice_ = audio_->Play(sound, params);
	bgmPath_ = path;
}

void SoundPlayer::StopBgm() {
	if (audio_ && bgmVoice_ != kInvalidVoiceId) {
		audio_->Stop(bgmVoice_);
	}
	bgmVoice_ = kInvalidVoiceId;
	bgmPath_.clear();
}

} // namespace Engine
