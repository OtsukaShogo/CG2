#pragma once
#include <memory>
#include "../../Engine/Scene/Scene.h"
#include "../../Engine/2D/Sprite.h"
#include "../Game/FadeOverlay.h"
#include "../Game/SelectionMenu.h"
#include "../Game/Player.h"
#include "../Game/StageBackdrop.h"

/// <summary>
/// タイトル画面。上にタイトル「リバウンド」、中央に大きく映した自機（ゆっくり回る）、その下に START・EXIT の選択肢を出す。
/// 画面の右下に、決定のボタン（SPACE / A）を、常に出す。W・S / 上下キー / 十字キー / 左スティックで選び、
/// SPACE / A で決める。START はチュートリアルへ、EXIT はアプリを終える
/// </summary>
class TitleScene : public Engine::Scene {
public:
	void Initialize() override;
	void Update() override;
	void Draw(ID3D12GraphicsCommandList* commandList) override;
	void Finalize() override;

private:
	// タイトルの選択肢（上から並ぶ順）
	enum MenuItem {
		kMenuStart, // チュートリアルから、ゲームを始める
		kMenuExit,  // アプリを終える
	};

	Shooter::FadeOverlay fade_;
	Shooter::StageBackdrop backdrop_; // 背景: ゲームと同じステージ（自機を大きく映すカメラ）
	Shooter::Player ship_;  // 中央に大きく映す自機（動かさず、回して見せる）
	float shipYaw_ = 0.0f;

	std::unique_ptr<Engine::Sprite> logo_; // タイトル「リバウンド」
	Shooter::SelectionMenu menu_;          // START・EXIT の選択肢と、画面の右下の決定のボタン（SPACE / A）

	float elapsed_ = 0.0f;  // シーンが始まってからの時間
	bool leaving_ = false;  // 決定して、暗転に入ったか
	int chosen_ = kMenuStart; // 決定した項目
};
