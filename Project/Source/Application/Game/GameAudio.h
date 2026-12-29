#pragma once
#include "AudioTable.h"
#include "Audio/AudioManager.h"
#include "Audio/SoundPlayer.h"

namespace Shooter {

/// <summary>
/// ゲームの効果音と BGM を鳴らす。シーンをまたいで残る（BGM が、シーンの切り替えで途切れないように）。
/// どのファイルを、どの音量で鳴らすかは、AudioTable の表で決まる。
/// 使い方: アプリの開始時に Initialize()、毎フレーム Update()、終了時に Shutdown()。
/// 鳴らすときは、PlaySe(SeId::kShot) や PlayBgm(BgmId::kGame) を呼ぶだけ
/// </summary>
class GameAudio {
public:
	GameAudio() = default;
	~GameAudio() = default;

	GameAudio(const GameAudio&) = delete;
	GameAudio& operator=(const GameAudio&) = delete;

	/// <summary>
	/// 表にあるすべての音のファイルを、あらかじめ読み込む（鳴らす瞬間に、読み込みで止まらないように）。
	/// 読み込めなかったファイルは、ログを出して、鳴らさないだけで、ゲームは続く
	/// </summary>
	void Initialize(Engine::AudioManager* audio, Engine::SoundLoader* loader);

	/// <summary>
	/// BGM を止める（オーディオの終了より前に呼ぶ。読み込んだ音は SoundLoader が持ち続ける）
	/// </summary>
	void Shutdown();

	/// <summary>
	/// 時間を進める（鳴らす間隔の間引きに使う）。毎フレーム呼ぶ
	/// </summary>
	void Update(float deltaTime);

	/// <summary>
	/// 効果音を1回鳴らす。直前に鳴らした同じ音から、最小の間隔が空いていなければ、鳴らさない
	/// </summary>
	void PlaySe(SeId id);

	/// <summary>
	/// BGM を切り替える。すでに同じファイルが再生中なら、そのまま続ける（最初に戻さない）。
	/// 違うファイルなら、いまの曲を止めて、新しい曲を、最初からループ再生する
	/// </summary>
	/// <param name="restart">true なら、同じ曲が再生中でも、止めて最初から始め直す（ゲームをやり直したとき）</param>
	void PlayBgm(BgmId id, bool restart = false);

	/// <summary>
	/// BGM を止める
	/// </summary>
	void StopBgm();

	/// <summary>
	/// シーンの切り替えの前（BeginSceneChange）と後（EndSceneChange）に呼ぶ。
	/// 新しいシーンが、始まるとき（Initialize）に PlayBgm を呼ばなければ、前のシーンの BGM を止める。
	/// 同じ曲を PlayBgm すれば、途切れずに続く
	/// </summary>
	void BeginSceneChange();
	void EndSceneChange();

private:
	Engine::SoundPlayer player_; // ファイルの読み込み・間引き・BGM の切り替え（エンジンの部品）
};

} // namespace Shooter
