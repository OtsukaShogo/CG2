#pragma once
#include <wrl/client.h>
#include <xaudio2.h>
#include <cstdint>
#include <memory>
#include <unordered_map>

#include "SoundData.h"

namespace Engine {

/// <summary>
/// 再生中の音声を指す識別子。0 は無効。再生が終わったあとに使っても、何も起きずに安全に無視される
/// </summary>
using VoiceId = uint32_t;
constexpr VoiceId kInvalidVoiceId = 0;

/// <summary>
/// 再生時のオプション
/// </summary>
struct PlayParams {
	float volume = 1.0f; // 音量（1.0で原音、0で無音）
	bool loop = false;   // trueで Stop() されるまでループ再生する
	bool playWhilePaused = false; // trueで SetPaused(true) の間も鳴らす（エディタの試し聞きなど、ゲームの外の音）
};

/// <summary>
/// XAudio2 のボイスを DestroyVoice で破棄する（COM ではないので、ComPtr は使えない）。
/// DestroyVoice は、XAudio2 の処理スレッドがボイスを使い終えるまで待つ
/// </summary>
struct VoiceDeleter {
	void operator()(IXAudio2Voice* voice) const noexcept { voice->DestroyVoice(); }
};
using SourceVoicePtr = std::unique_ptr<IXAudio2SourceVoice, VoiceDeleter>;
using MasteringVoicePtr = std::unique_ptr<IXAudio2MasteringVoice, VoiceDeleter>;

/// <summary>
/// XAudio2を使った音声の再生・停止を管理するクラス（ファイルの読み込みは SoundLoader が行う）
/// </summary>
class AudioManager {
public:
	AudioManager() = default;
	~AudioManager() = default;

	AudioManager(const AudioManager&) = delete;
	AudioManager& operator=(const AudioManager&) = delete;

	/// <summary>
	/// XAudio2エンジンを初期化する
	/// </summary>
	void Initialize();

	/// <summary>
	/// 終了処理を行う（再生中の音声はすべて停止する）
	/// </summary>
	void Finalize();

	/// <summary>
	/// 毎フレーム呼び、再生が終わったボイスを破棄する
	/// </summary>
	void Update();

	/// <summary>
	/// 音声データを再生する。sound が nullptr の場合は何もしない
	/// </summary>
	/// <param name="sound">再生する音声データ</param>
	/// <param name="params">音量・ループなどの再生オプション</param>
	/// <returns>再生を操作するための識別子（再生できなかった場合は kInvalidVoiceId）</returns>
	VoiceId Play(const Sound& sound, const PlayParams& params = {});

	/// <summary>
	/// 指定の再生を停止する。すでに終了している・無効な識別子の場合は何もしない
	/// </summary>
	void Stop(VoiceId id);

	/// <summary>
	/// 再生中の音声をすべて停止する（シーン切り替え時などに使う）
	/// </summary>
	void StopAll();

	/// <summary>
	/// ゲームの音（playWhilePaused でないもの）だけを、すべて停止する
	/// </summary>
	void StopGameVoices();

	/// <summary>
	/// ゲームの音（playWhilePaused でないもの）を、すべて一時停止・再開する（再開すると、続きから鳴る）。
	/// 一時停止中に Play() した音は、再開したときに鳴り始める
	/// </summary>
	void SetPaused(bool paused);

	/// <summary>
	/// 指定の再生の音量を変更する
	/// </summary>
	/// <param name="id">Play() が返した識別子</param>
	/// <param name="volume">音量（1.0で原音、0で無音）</param>
	void SetVolume(VoiceId id, float volume);

	/// <summary>
	/// 指定の音声がまだ再生中かを取得する
	/// </summary>
	[[nodiscard]] bool IsPlaying(VoiceId id) const;

	/// <summary>
	/// 全体の音量を変更する
	/// </summary>
	/// <param name="volume">音量（1.0で原音、0で無音）</param>
	void SetMasterVolume(float volume);

private:
	// 再生中のボイス1つ分の情報。
	// メンバーは宣言と逆の順に破棄されるので、voice を後に宣言し、必ず「ボイス → 音声データ」の順に破棄する
	struct ActiveVoice {
		Sound sound; // 再生中は音声データを生かしておく（バッファをXAudio2が直接読むため）
		SourceVoicePtr voice;
		bool playWhilePaused = false;
	};

	/// <summary>
	/// 再生が完了したSourceVoiceを破棄・除去する
	/// </summary>
	void ReapFinishedVoices();

	/// <summary>
	/// 識別子に対応するボイスを探す（見つからなければ nullptr）
	/// </summary>
	[[nodiscard]] const ActiveVoice* Find(VoiceId id) const;

private:
	// 破棄は宣言と逆の順（再生中のボイス → マスターボイス → エンジン）に行う必要があるので、この順に宣言する
	Microsoft::WRL::ComPtr<IXAudio2> xAudio2_;
	MasteringVoicePtr masterVoice_;
	std::unordered_map<VoiceId, ActiveVoice> activeVoices_; // 要素を消しても、ほかの要素は移動しない（vector だと、詰めるときの代入で破棄の順が変わる）
	VoiceId nextVoiceId_ = 1;
	bool paused_ = false; // ゲームの音を一時停止しているか
};

} // namespace Engine
