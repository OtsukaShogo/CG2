#include "AudioManager.h"

#include <algorithm>
#include <cassert>

#include "Core/DebugUtil.h"

#pragma comment(lib,"xaudio2.lib")

namespace Engine {

void AudioManager::Initialize() {

	HRESULT result;

	// XAudioエンジンのインスタンスを生成
	result = XAudio2Create(&xAudio2_, 0, XAUDIO2_DEFAULT_PROCESSOR);
	assert(SUCCEEDED(result));

	// マスターボイスを生成
	result = xAudio2_->CreateMasteringVoice(&masterVoice_);
	assert(SUCCEEDED(result));

	nextVoiceId_ = 1;
}

void AudioManager::Finalize() {
	// 再生中・再生済みのSourceVoiceを全て破棄してからエンジンを解放する
	StopAll();

	xAudio2_.Reset();
	masterVoice_ = nullptr;
}

void AudioManager::Update() {
	ReapFinishedVoices();
}

void AudioManager::DestroyVoice(ActiveVoice& active) {
	// DestroyVoice はXAudio2の処理スレッドがボイスを使い終えるまで待つので、その後であればバッファを手放してよい
	active.voice->Stop();
	active.voice->DestroyVoice();
	active.voice = nullptr;
	active.sound.reset();
}

void AudioManager::ReapFinishedVoices() {
	for (auto it = activeVoices_.begin(); it != activeVoices_.end();) {
		XAUDIO2_VOICE_STATE state{};
		it->voice->GetState(&state);

		// 再生キューが空になっていれば再生完了とみなして破棄する（ループ再生中は空にならない）
		if (state.BuffersQueued == 0) {
			DestroyVoice(*it);
			it = activeVoices_.erase(it);
		} else {
			++it;
		}
	}
}

const AudioManager::ActiveVoice* AudioManager::Find(VoiceId id) const {
	if (id == kInvalidVoiceId) {
		return nullptr;
	}
	auto it = std::find_if(activeVoices_.begin(), activeVoices_.end(),
		[id](const ActiveVoice& v) { return v.id == id; });
	return it == activeVoices_.end() ? nullptr : &*it;
}

VoiceId AudioManager::Play(const Sound& sound, const PlayParams& params) {
	if (!sound || sound->buffer.empty() || !xAudio2_) {
		return kInvalidVoiceId;
	}

	// 再生が終わった過去のSourceVoiceを破棄してからリソースを積み増す
	ReapFinishedVoices();

	// 波形フォーマットを元にSourceVoiceの生成
	IXAudio2SourceVoice* sourceVoice = nullptr;
	HRESULT result = xAudio2_->CreateSourceVoice(&sourceVoice, &sound->wfex);
	if (FAILED(result)) {
		DebugUtil::Log("[AudioManager] SourceVoiceの生成に失敗しました\n");
		return kInvalidVoiceId;
	}

	// 再生する波形データの設定
	XAUDIO2_BUFFER buf{};
	buf.pAudioData = sound->buffer.data();
	buf.AudioBytes = static_cast<UINT32>(sound->buffer.size());
	buf.Flags = XAUDIO2_END_OF_STREAM;
	buf.LoopCount = params.loop ? XAUDIO2_LOOP_INFINITE : 0;

	result = sourceVoice->SubmitSourceBuffer(&buf);
	if (FAILED(result)) {
		sourceVoice->DestroyVoice();
		DebugUtil::Log("[AudioManager] 音声バッファの登録に失敗しました\n");
		return kInvalidVoiceId;
	}

	sourceVoice->SetVolume(params.volume);
	sourceVoice->Start();

	// 再生完了後に破棄できるよう保持しておく。音声データもここで共有して、再生中は解放されないようにする
	ActiveVoice active;
	active.id = nextVoiceId_++;
	active.voice = sourceVoice;
	active.sound = sound;
	activeVoices_.push_back(std::move(active));
	return activeVoices_.back().id;
}

void AudioManager::Stop(VoiceId id) {
	auto it = std::find_if(activeVoices_.begin(), activeVoices_.end(),
		[id](const ActiveVoice& v) { return v.id == id; });
	if (id == kInvalidVoiceId || it == activeVoices_.end()) {
		return;
	}
	DestroyVoice(*it);
	activeVoices_.erase(it);
}

void AudioManager::StopAll() {
	for (ActiveVoice& active : activeVoices_) {
		DestroyVoice(active);
	}
	activeVoices_.clear();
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
