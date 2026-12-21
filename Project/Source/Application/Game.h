#pragma once
#include "Core/Framework.h"
#include "Game/GameParamsEditor.h"
#include "Game/GameAudio.h"
#include "Game/GameParams.h"
#include "Game/GameSession.h"
#include "Game/GameContext.h"

/// <summary>
/// ゲーム本体。Engine::Framework を継承し、シーンの登録と最初のシーンの指定を行う。
/// 開発用（ImGui のあるビルド）には、どのシーンでも、調整の画面（Tuning）と、シーンを切り替える画面（Scenes）を出す
/// </summary>
class Game : public Engine::Framework {
protected:
	void OnInitialize() override;
	void OnUpdate() override;
	void OnFinalize() override;

private:
	/// <summary>
	/// シーンを切り替えるボタンの画面（Scenes）を出す。今のシーンのボタンは、作り直し（Reload）になる
	/// </summary>
	void DrawSceneSwitcher();

	// ゲーム全体のもの（シーンをまたいで残る）。シーンには context_ を渡す
	Shooter::GameAudio gameAudio_;          // 効果音・BGM
	Shooter::GameParamsStore gameParams_;   // 調整値
	Shooter::GameSession gameSession_;      // 直近の結果とベスト
	Shooter::GameContext context_{ &gameAudio_, &gameParams_, &gameSession_ };

	Shooter::GameParamsEditor paramsEditor_; // 自機・敵・フェーズなどの調整値を、変更・保存する画面
};
