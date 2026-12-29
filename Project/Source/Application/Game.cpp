#include "Game.h"

#include "Game/GameAudio.h"
#include "Game/GameParams.h"
#include "Game/ShooterConfig.h"
#include "Core/DebugUtil.h"
#include "Editor/EditorManager.h"
#include "Scenes/DemoScene.h"
#include "Scenes/GameOverScene.h"
#include "Scenes/GameScene.h"
#include "Scenes/SceneNames.h"
#include "Scenes/TitleScene.h"

#include "Core/ImGuiManager.h" // ImGui を使う箇所は、ImGuiManager.h をインクルードする

using namespace Engine;

void Game::OnInitialize() {
	// 効果音と BGM を、あらかじめ読み込む（シーンをまたいで使うので、ここで1度だけ）
	gameAudio_.Initialize(GetAudio(), GetSoundLoader());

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
	sceneMgr->Register(SceneNames::kTitle, [this]() { return std::make_unique<TitleScene>(context_); });
	sceneMgr->Register(SceneNames::kTutorial, [this]() { return std::make_unique<GameScene>(context_, GameScene::Mode::kTutorial); });
	sceneMgr->Register(SceneNames::kGame, [this]() { return std::make_unique<GameScene>(context_, GameScene::Mode::kGame); });
	sceneMgr->Register(SceneNames::kGameOver, [this]() { return std::make_unique<GameOverScene>(context_, GameOverScene::Mode::kGameOver); });
	sceneMgr->Register(SceneNames::kClear, [this]() { return std::make_unique<GameOverScene>(context_, GameOverScene::Mode::kClear); });
	sceneMgr->Register<DemoScene>(SceneNames::kDemo); // エンジンの動作確認用（炎のパーティクル）

	// エディタで置ける型（「＋ 置く」メニューに出る。置いた物は、シーンの GetPlacedObjects<型>() で取り出す）
	RegisterPlaceable<DemoBeacon>("DemoBeacon", "目印（デモ）");

	// 調整値の画面の、保存していない変更も、エディタのメニューバーの「未保存の変更があります」に含める
	GetEditor()->AddUnsavedChangesSource("調整値（Tuning）", [this]() { return paramsEditor_.HasUnsavedChanges(); });

	// ゲームとシーンが作る、調整・確認用のウィンドウ（エディタの最初の配置で、右下に並べる）
	for (const char* windowName : { "###Tuning", "Debug", "Shooter", "Result" }) {
		GetEditor()->AddRightPanelWindow(windowName);
	}

	// 最初のシーン
	sceneMgr->ChangeScene(SceneNames::kTitle);
}

void Game::OnUpdate() {
	gameAudio_.Update(GetDeltaTime());
}

void Game::OnDrawImGui() {
	// 開発用の画面: 調整値の変更・保存（ゲームのシーン（チュートリアル・ゲーム）のときだけ出す。ImGui のないビルドでは、何も出さない）。
	// シーンの切り替えは、エディタのメニュー「シーン」で行う
	const std::string& scene = GetSceneManager()->GetCurrentSceneName();
	if (scene == SceneNames::kGame || scene == SceneNames::kTutorial) {
		(void)paramsEditor_.Draw(gameParams_, Shooter::Config::kGameParamsPath, GetDeltaTime());
	}
}

void Game::OnFinalize() {
	// オーディオの終了より前に、BGM を止める
	gameAudio_.Shutdown();
}
