#pragma once
#include <memory>
#include "ScreenFade.h"
#include "Sprite.h"
#include "Asset/AssetFactory.h"

namespace Engine {

/// <summary>
/// 画面全体を覆う黒い板で、暗転（フェード）を表示する。シーンごとに1つ持ち、最後に描く。
/// フェードの状態（ScreenFade）と、表示（スプライト）を、まとめて扱う。
/// 使い方: Initialize（真っ暗から明るくし始める）→ 毎フレーム Update → シーンを出るとき StartFadeOut → IsFadeOutFinished になったら ChangeScene
/// </summary>
class FadeOverlay {
public:
	static constexpr float kDefaultFadeInTime = 0.4f;   //!< 明るくなる時間の既定値（秒）
	static constexpr float kDefaultFadeOutTime = 0.35f; //!< 暗くなる時間の既定値（秒）

	/// <summary>
	/// 画面全体を覆う黒い板を作り、真っ暗な状態から、明るくし始める（シーンの開始時に1度だけ呼ぶ）
	/// </summary>
	/// <param name="fadeInTime">明るくなる時間（秒。0 以下なら、すぐ明るくなる）</param>
	void Initialize(AssetFactory* assetFactory, float fadeInTime = kDefaultFadeInTime);

	/// <summary>
	/// 暗くする（シーンを出るとき）
	/// </summary>
	/// <param name="duration">暗くなる時間（秒）</param>
	void StartFadeOut(float duration = kDefaultFadeOutTime);

	void Update(float deltaTime);

	/// <summary>
	/// 黒い板を描く（SpriteCommon::PreDraw()が呼ばれていること）。まったく暗くないときは、何も描かない
	/// </summary>
	void Draw();

	/// <summary>
	/// 板の色を変える（既定は黒。白にすると、白いフラッシュの暗転になる。アルファは使わない）
	/// </summary>
	void SetColor(const Vector4& color) { color_ = color; }

	[[nodiscard]] float GetAlpha() const { return fade_.GetAlpha(); }
	[[nodiscard]] bool IsFading() const { return fade_.IsFading(); }
	[[nodiscard]] bool IsFadeOutFinished() const { return fade_.IsFadeOutFinished(); }
	[[nodiscard]] bool IsFadingOutOrDone() const { return fade_.IsFadingOutOrDone(); }

private:
	ScreenFade fade_;
	std::unique_ptr<Sprite> sprite_;
	Vector4 color_ = { 0.0f, 0.0f, 0.0f, 1.0f };
};

} // namespace Engine
