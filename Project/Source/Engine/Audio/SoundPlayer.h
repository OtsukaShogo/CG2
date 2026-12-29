#pragma once
#include <string>
#include "AudioManager.h"
#include "SoundThrottle.h"

namespace Engine {

class SoundLoader;

/// <summary>
/// 効果音と BGM を、ファイルのパスで鳴らす（ゲームごとの「音の表」から使う）。
/// ・ファイルの読み込みと保持は SoundLoader に任せる（Preload で、あらかじめ読んでおける）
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

	/// <summary>
	/// 再生に使うもの（audio）と、読み込みに使うもの（loader）を渡す。どちらも借りるだけで、所有はしない
	/// </summary>
	void Initialize(AudioManager* audio, SoundLoader* loader);

	/// <summary>
	/// BGM を止めて、借りているものを手放す（読み込んだ音は SoundLoader が持ち続ける）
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
	/// シーンの切り替えの前（BeginSceneChange）と後（EndSceneChange）に呼ぶ。
	/// 新しいシーンが、始まるとき（Initialize）に PlayBgm を呼ばなければ、前のシーンの BGM を止める。
	/// 同じ曲を PlayBgm すれば、途切れずに続く
	/// </summary>
	void BeginSceneChange() { bgmRequested_ = false; }
	void EndSceneChange();

	/// <summary>
	/// 再生中の BGM のファイル（なければ空）
	/// </summary>
	[[nodiscard]] const std::string& GetBgmPath() const { return bgmPath_; }

private:
	AudioManager* audio_ = nullptr;
	SoundLoader* loader_ = nullptr;
	SoundThrottle throttle_;
	VoiceId bgmVoice_ = kInvalidVoiceId;
	std::string bgmPath_;
	bool bgmRequested_ = false; // シーンの切り替えを始めてから、PlayBgm が呼ばれたか
};

} // namespace Engine
