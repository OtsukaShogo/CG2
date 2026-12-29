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
	const wchar_t* GetWindowTitle() const override { return L"LE2B_02_オオツカ_ショウゴ"; }
	void OnInitialize() override;
	void OnBeforeSceneChange() override { gameAudio_.BeginSceneChange(); }
	void OnAfterSceneChange() override { gameAudio_.EndSceneChange(); }
	void OnUpdate() override;
	void OnDrawImGui() override;
	void OnFinalize() override;

private:
	// ゲーム全体のもの（シーンをまたいで残る）。シーンには context_ を渡す
	Shooter::GameAudio gameAudio_;          // 効果音・BGM
	Shooter::GameParamsStore gameParams_;   // 調整値
	Shooter::GameSession gameSession_;      // 直近の結果とベスト
	Shooter::GameContext context_{ &gameAudio_, &gameParams_, &gameSession_ };

	Shooter::GameParamsEditor paramsEditor_; // 自機・敵・フェーズなどの調整値を、変更・保存する画面
};
