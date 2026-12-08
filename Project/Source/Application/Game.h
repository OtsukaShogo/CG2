#pragma once
#include "../Engine/Core/Framework.h"
#include "Game/GameParamsEditor.h"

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

	Shooter::GameParamsEditor paramsEditor_; // 自機・敵・フェーズなどの調整値を、変更・保存する画面
};
