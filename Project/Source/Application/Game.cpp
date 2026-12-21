#include "Game.h"

#include "Game/GameAudio.h"
#include "Game/GameParams.h"
#include "Game/ShooterConfig.h"
#include "Core/DebugUtil.h"
#include "Scenes/DemoScene.h"
#include "Scenes/GameOverScene.h"
#include "Scenes/GameScene.h"
#include "Scenes/TitleScene.h"

#include "Core/ImGuiManager.h" // ImGui を使う箇所は、ImGuiManager.h をインクルードする

using namespace Engine;

#ifdef USE_IMGUI
namespace {

// シーンを切り替える画面に並べるシーン（登録名と、ボタンの名前）
struct SceneButton {
	const char* name;
	const char* label;
};
constexpr SceneButton kSceneButtons[] = {
	{ "Title", "Title" },
	{ "Tutorial", "Tutorial" },
	{ "Game", "Game" },
	{ "Clear", "Clear (result)" },
	{ "GameOver", "Game Over (result)" },
	{ "Demo", "Demo (engine test)" },
};

} // namespace
#endif

void Game::OnInitialize() {
	// 効果音と BGM を、あらかじめ読み込む（シーンをまたいで使うので、ここで1度だけ）
	gameAudio_.Initialize(GetAudio());

	// 調整値を、ファイルから読む（ファイルがない・壊れている場合は、既定値で遊べる。調整の画面から保存し直せる）
	Shooter::GameParamsStore& params = gameParams_;
	if (params.Load(Shooter::Config::kGameParamsPath)) {
		DebugUtil::Log(std::string("GameParams: loaded ") + Shooter::Config::kGameParamsPath + "\n");
	} else {
		DebugUtil::Log("GameParams: using defaults (" + params.GetLastError() + ")\n");
	}

	// シーン登録。流れは、Title →（START）→ Tutorial →（終える）→ Game →（クリア）→ Clear / （倒れる）→ GameOver
	// → Clear・GameOver から（RETRY）→ Game / （TITLE）→ Title
	SceneManager* sceneMgr = GetSceneManager();
	// （シーンには、ゲーム全体のもの context_ を渡す）
	sceneMgr->Register("Title", [this]() { return std::make_unique<TitleScene>(context_); });
	sceneMgr->Register("Tutorial", [this]() { return std::make_unique<GameScene>(context_, GameScene::Mode::kTutorial); });
	sceneMgr->Register("Game", [this]() { return std::make_unique<GameScene>(context_, GameScene::Mode::kGame); });
	sceneMgr->Register("GameOver", [this]() { return std::make_unique<GameOverScene>(context_, GameOverScene::Mode::kGameOver); });
	sceneMgr->Register("Clear", [this]() { return std::make_unique<GameOverScene>(context_, GameOverScene::Mode::kClear); });
	sceneMgr->Register<DemoScene>("Demo"); // エンジンの動作確認用（炎のパーティクル）

	// 最初のシーン
	sceneMgr->ChangeScene("Title");
}

void Game::OnUpdate() {
	gameAudio_.Update(GetDeltaTime());

	// 開発用の画面: 調整値の変更・保存と、シーンの切り替え（どのシーンでも出す。ImGui のないビルドでは、何も出さない）
	(void)paramsEditor_.Draw(gameParams_, Shooter::Config::kGameParamsPath, GetDeltaTime());
	DrawSceneSwitcher();
}

void Game::DrawSceneSwitcher() {
#ifdef USE_IMGUI
	SceneManager* sceneMgr = GetSceneManager();
	const std::string& current = sceneMgr->GetCurrentSceneName();
	ImGui::SetNextWindowSize(ImVec2(220.0f, 0.0f), ImGuiCond_FirstUseEver);
	ImGui::Begin("Scenes");
	ImGui::Text("Current: %s", current.c_str());
	ImGui::Separator();
	const float width = ImGui::GetContentRegionAvail().x;
	for (const SceneButton& button : kSceneButtons) {
		const bool isCurrent = current == button.name;
		// 今のシーンは、色を変えて示す（押すと、作り直す）
		if (isCurrent) {
			ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.25f, 0.55f, 0.3f, 1.0f));
		}
		const std::string label = isCurrent ? std::string(button.label) + " (Reload)" : std::string(button.label);
		if (ImGui::Button(label.c_str(), ImVec2(width, 0.0f))) {
			sceneMgr->ChangeScene(button.name);
		}
		if (isCurrent) {
			ImGui::PopStyleColor();
		}
	}
	ImGui::End();
#endif
}

void Game::OnFinalize() {
	// オーディオの終了より前に、BGM を止めて、読み込んだ音を手放す
	gameAudio_.Shutdown();
}
