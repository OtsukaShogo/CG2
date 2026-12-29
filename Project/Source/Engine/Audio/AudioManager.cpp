#include "AudioManager.h"

#include <cassert>
#include <utility>

#include "Core/DebugUtil.h"

#pragma comment(lib,"xaudio2.lib")

namespace Engine {

void AudioManager::Initialize() {

	HRESULT result;

	// XAudioエンジンのインスタンスを生成
	result = XAudio2Create(&xAudio2_, 0, XAUDIO2_DEFAULT_PROCESSOR);
	assert(SUCCEEDED(result));

	// マスターボイスを生成
	IXAudio2MasteringVoice* masterVoice = nullptr;
	result = xAudio2_->CreateMasteringVoice(&masterVoice);
	assert(SUCCEEDED(result));
	masterVoice_.reset(masterVoice);

	nextVoiceId_ = 1;
}

void AudioManager::Finalize() {
	// SourceVoice → マスターボイス → エンジンの順に破棄する（マスターボイスは、送っているボイスが残っていると破棄できない）
	StopAll();
	masterVoice_.reset();
	xAudio2_.Reset();
}

void AudioManager::Update() {
	ReapFinishedVoices();
}

void AudioManager::ReapFinishedVoices() {
	// 再生キューが空になっていれば再生完了とみなして破棄する（ループ再生中は空にならない）
	std::erase_if(activeVoices_, [](const auto& entry) {
		XAUDIO2_VOICE_STATE state{};
		entry.second.voice->GetState(&state);
		return state.BuffersQueued == 0;
	});
}

const AudioManager::ActiveVoice* AudioManager::Find(VoiceId id) const {
	auto it = activeVoices_.find(id);
	return it == activeVoices_.end() ? nullptr : &it->second;
}

VoiceId AudioManager::Play(const Sound& sound, const PlayParams& params) {
	if (!sound || sound->buffer.empty() || !xAudio2_) {
		return kInvalidVoiceId;
	}

	// 再生が終わった過去のSourceVoiceを破棄してからリソースを積み増す
	ReapFinishedVoices();

	// 波形フォーマットを元にSourceVoiceの生成
	IXAudio2SourceVoice* rawVoice = nullptr;
	HRESULT result = xAudio2_->CreateSourceVoice(&rawVoice, &sound->wfex);
	if (FAILED(result)) {
		DebugUtil::Log("[AudioManager] SourceVoiceの生成に失敗しました\n");
		return kInvalidVoiceId;
	}
	SourceVoicePtr sourceVoice(rawVoice); // 途中で抜けても、自動で破棄される

	// 再生する波形データの設定
	XAUDIO2_BUFFER buf{};
	buf.pAudioData = sound->buffer.data();
	buf.AudioBytes = static_cast<UINT32>(sound->buffer.size());
	buf.Flags = XAUDIO2_END_OF_STREAM;
	buf.LoopCount = params.loop ? XAUDIO2_LOOP_INFINITE : 0;

	result = sourceVoice->SubmitSourceBuffer(&buf);
	if (FAILED(result)) {
		DebugUtil::Log("[AudioManager] 音声バッファの登録に失敗しました\n");
		return kInvalidVoiceId;
	}

	sourceVoice->SetVolume(params.volume);
	if (!paused_ || params.playWhilePaused) {
		sourceVoice->Start(); // 一時停止中なら、再開したとき（SetPaused(false)）に鳴らし始める
	}

	// 再生完了後に破棄できるよう保持しておく。音声データもここで共有して、再生中は解放されないようにする
	const VoiceId id = nextVoiceId_++;
	activeVoices_.emplace(id, ActiveVoice{ sound, std::move(sourceVoice), params.playWhilePaused });
	return id;
}

void AudioManager::Stop(VoiceId id) {
	activeVoices_.erase(id); // ボイスは、自動で止めて破棄される
}

void AudioManager::StopAll() {
	activeVoices_.clear();
}

void AudioManager::StopGameVoices() {
	std::erase_if(activeVoices_, [](const auto& entry) { return !entry.second.playWhilePaused; });
}

void AudioManager::SetPaused(bool paused) {
	if (paused_ == paused) {
		return;
	}
	paused_ = paused;
	for (auto& [id, active] : activeVoices_) {
		if (active.playWhilePaused) {
			continue;
		}
		if (paused) {
			active.voice->Stop(); // 再生の位置とバッファは残るので、Start で続きから鳴る
		} else {
			active.voice->Start();
		}
	}
}

void AudioManager::SetVolume(VoiceId id, float volume) {
	if (const ActiveVoice* active = Find(id)) {
		active->voice->SetVolume(volume);
	}
}

bool AudioManager::IsPlaying(VoiceId id) const {
	const ActiveVoice* active = Find(id);
	if (!active) {
		return false;
	}
	XAUDIO2_VOICE_STATE state{};
	active->voice->GetState(&state);
	return state.BuffersQueued > 0;
}

void AudioManager::SetMasterVolume(float volume) {
	if (masterVoice_) {
		masterVoice_->SetVolume(volume);
	}
}

} // namespace Engine
