#include "Game.h"

#include "Game/GameAudio.h"
#include "Game/GameParams.h"
#include "Game/ShooterConfig.h"
#include "../Engine/Core/DebugUtil.h"
#include "Scenes/DemoScene.h"
#include "Scenes/GameOverScene.h"
#include "Scenes/GameScene.h"
#include "Scenes/TitleScene.h"

using namespace Engine;

void Game::OnInitialize() {
	// 効果音と BGM を、あらかじめ読み込む（シーンをまたいで使うので、ここで1度だけ）
	Shooter::GameAudio::Get().Initialize(GetAudio());

	// 調整値を、ファイルから読む（ファイルがない・壊れている場合は、既定値で遊べる。調整の画面から保存し直せる）
	Shooter::GameParamsStore& params = Shooter::GameParamsStore::Get();
	if (params.Load(Shooter::Config::kGameParamsPath)) {
		DebugUtil::Log(std::string("GameParams: loaded ") + Shooter::Config::kGameParamsPath + "\n");
	} else {
		DebugUtil::Log("GameParams: using defaults (" + params.GetLastError() + ")\n");
	}

	// シーン登録。流れは、Title →（決定）→ Tutorial →（終える）→ Game →（倒れる・クリア）→ GameOver（結果）
	// →（決定）→ Game / （戻る）→ Title
	SceneManager* sceneMgr = GetSceneManager();
	sceneMgr->Register<TitleScene>("Title");
	sceneMgr->Register("Tutorial", []() { return std::make_unique<GameScene>(GameScene::Mode::kTutorial); });
	sceneMgr->Register<GameScene>("Game");
	sceneMgr->Register<GameOverScene>("GameOver");
	sceneMgr->Register<DemoScene>("Demo"); // エンジンの動作確認用（炎のパーティクル）

	// 最初のシーン
	sceneMgr->ChangeScene("Title");
}

void Game::OnUpdate() {
	Shooter::GameAudio::Get().Update(GetDeltaTime());
}

void Game::OnFinalize() {
	// オーディオの終了より前に、BGM を止めて、読み込んだ音を手放す
	Shooter::GameAudio::Get().Shutdown();
}
