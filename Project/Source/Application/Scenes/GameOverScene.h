#pragma once
#include <memory>
#include "Scene/Scene.h"
#include "2D/Sprite.h"
#include "2D/FadeOverlay.h"
#include "Game/SelectionMenu.h"
#include "Game/StageBackdrop.h"
#include "Game/GameContext.h"

/// <summary>
/// 結果の画面。クリアしたとき（"Clear"）と、倒れたとき（"GameOver"）の2つのシーンに使う。
/// 背景には、タイトル画面と同じように、ステージを映す（自機は置かず、カメラがゆっくり回り込む）。
/// 中央に「CLEAR」または「GAME OVER」を出し、その下に RETRY・TITLE の選択肢、画面の右下に決定のボタン（SPACE / A）を出す
/// （選択肢の見た目と操作は、タイトル画面と同じ）。RETRY はゲームを最初から（チュートリアルなし）、TITLE はタイトルへ
/// </summary>
class GameOverScene : public Engine::Scene {
public:
	/// <summary>
	/// 結果の種類
	/// </summary>
	enum class Mode {
		kGameOver, //!< 倒れた
		kClear,    //!< 最後のフェーズを生き残った
	};

	explicit GameOverScene(const Shooter::GameContext& context, Mode mode = Mode::kGameOver) : context_(context), mode_(mode) {}

	void Initialize() override;
	void Update() override;
	void DrawImGui() override;
	void Draw(ID3D12GraphicsCommandList* commandList) override;
	void Finalize() override;

private:
	// 選択肢（上から並ぶ順）
	enum MenuItem {
		kMenuRetry, // もう一度遊ぶ
		kMenuTitle, // タイトルへ戻る
	};

	Shooter::GameContext context_; // ゲーム全体のもの（効果音・調整値・記録）。実体は Game が持つ
	Mode mode_ = Mode::kGameOver;
	Engine::FadeOverlay fade_;
	Shooter::StageBackdrop backdrop_;             // 背景のステージ
	float cameraYaw_ = 0.0f;                      // 回り込むカメラの向き
	std::unique_ptr<Engine::Sprite> background_;  // ステージの上に重ねる、半透明の色（文字を読みやすく、結果の雰囲気を出す）
	std::unique_ptr<Engine::Sprite> headline_; // 「CLEAR」または「GAME OVER」
	Engine::Vector2 headlineSize_ = { 0.0f, 0.0f }; // 画像そのままの大きさ（脈打たせる基準）
	Shooter::SelectionMenu menu_;

	float elapsed_ = 0.0f;
	const char* nextScene_ = nullptr; // 暗転が終わったら移る先（nullptr の間は、まだ決まっていない）
};
