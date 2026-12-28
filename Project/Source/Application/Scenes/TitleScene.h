#pragma once
#include <memory>
#include "Scene/Scene.h"
#include "2D/Sprite.h"
#include "2D/FadeOverlay.h"
#include "Game/SelectionMenu.h"
#include "Game/Player.h"
#include "Game/StageBackdrop.h"
#include "Game/GameContext.h"

/// <summary>
/// タイトル画面。上にタイトル「リバウンド」、中央に大きく映した自機（ゆっくり回る）、その下に START・EXIT の選択肢を出す。
/// 画面の右下に、決定のボタン（SPACE / A）を、常に出す。W・S / 上下キー / 十字キー / 左スティックで選び、
/// SPACE / A で決める。START はチュートリアルへ、EXIT はアプリを終える
/// </summary>
class TitleScene : public Engine::Scene {
public:
	explicit TitleScene(const Shooter::GameContext& context) : context_(context) {}

	void Initialize() override;
	void Update() override;
	void DrawImGui() override;
	void Draw(ID3D12GraphicsCommandList* commandList) override;
	void Finalize() override;

private:
	// 調整値（アプリ全体で1つ。起動時に、ファイルから読んである）
	[[nodiscard]] const Shooter::GameParams& Params() const;

	// タイトルの選択肢（上から並ぶ順）
	enum MenuItem {
		kMenuStart, // チュートリアルから、ゲームを始める
		kMenuExit,  // アプリを終える
	};

	Shooter::GameContext context_; // ゲーム全体のもの（効果音・調整値・記録）。実体は Game が持つ
	Engine::FadeOverlay fade_;
	Shooter::StageBackdrop backdrop_; // 背景: ゲームと同じステージ（自機を大きく映すカメラ）
	Shooter::Player ship_;  // 中央に大きく映す自機（動かさず、回して見せる）
	float shipYaw_ = 0.0f;

	std::unique_ptr<Engine::Sprite> logo_; // タイトル「リバウンド」
	Shooter::SelectionMenu menu_;          // START・EXIT の選択肢と、画面の右下の決定のボタン（SPACE / A）

	float elapsed_ = 0.0f;  // シーンが始まってからの時間
	bool leaving_ = false;  // 決定して、暗転に入ったか
	int chosen_ = kMenuStart; // 決定した項目
};
