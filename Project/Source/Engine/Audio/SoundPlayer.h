#pragma once
#include <string>
#include <unordered_map>
#include "AudioManager.h"
#include "SoundThrottle.h"

namespace Engine {

/// <summary>
/// 効果音と BGM を、ファイルのパスで鳴らす（ゲームごとの「音の表」から使う）。
/// ・同じファイルは1度だけ読み込んで使い回す（Preload で、あらかじめ読んでおける）
/// ・効果音は、同じ音を続けて鳴らす間隔を、間引ける（SoundThrottle）
/// ・BGM は1曲だけ。同じ曲が再生中なら、切り替えの指示があっても、途切れずに続ける
/// シーンをまたいで残る場所（アプリのクラスなど）に1つ持つ。
/// 使い方: 開始時に Initialize()、毎フレーム Update()、終了時（オーディオの終了より前）に Shutdown()
/// </summary>
class SoundPlayer {
public:
	SoundPlayer() = default;
	~SoundPlayer() = default;

	SoundPlayer(const SoundPlayer&) = delete;
	SoundPlayer& operator=(const SoundPlayer&) = delete;

	void Initialize(AudioManager* audio);

	/// <summary>
	/// BGM を止めて、読み込んだ音を、すべて手放す
	/// </summary>
	void Shutdown();

	/// <summary>
	/// 時間を進める（効果音の間引きに使う）。毎フレーム呼ぶ
	/// </summary>
	void Update(float deltaTime);

	/// <summary>
	/// ファイルを、あらかじめ読み込む（鳴らす瞬間に、読み込みで止まらないように）。
	/// 読み込めなかったファイルは、鳴らさないだけで、ゲームは続く
	/// </summary>
	void Preload(const std::string& path);

	/// <summary>
	/// 効果音を1回鳴らす。直前に鳴らした同じ音から minInterval 秒たっていなければ、鳴らさない
	/// </summary>
	/// <param name="throttleKey">間引きで「同じ音」とみなす名前（空なら、ファイルのパス。同じファイルを別の音として扱いたいときに指定する）</param>
	void PlaySe(const std::string& path, float volume = 1.0f, float minInterval = 0.0f, const std::string& throttleKey = {});

	/// <summary>
	/// BGM を切り替える。すでに同じファイルが再生中なら、そのまま続ける（音量だけ合わせる）。
	/// 違うファイルなら、いまの曲を止めて、新しい曲を、最初からループ再生する
	/// </summary>
	/// <param name="restart">true なら、同じ曲が再生中でも、止めて最初から始め直す</param>
	void PlayBgm(const std::string& path, float volume = 1.0f, bool restart = false);

	/// <summary>
	/// BGM を止める
	/// </summary>
	void StopBgm();

	/// <summary>
	/// 再生中の BGM のファイル（なければ空）
	/// </summary>
	[[nodiscard]] const std::string& GetBgmPath() const { return bgmPath_; }

private:
	/// <summary>
	/// ファイルを読み込む（同じファイルは、1度だけ読んで、使い回す。読めなかったことも覚える）
	/// </summary>
	[[nodiscard]] Sound GetSound(const std::string& path);

private:
	AudioManager* audio_ = nullptr;
	std::unordered_map<std::string, Sound> sounds_;
	SoundThrottle throttle_;
	VoiceId bgmVoice_ = kInvalidVoiceId;
	std::string bgmPath_;
};

} // namespace Engine
