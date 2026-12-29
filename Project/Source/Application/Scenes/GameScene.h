#pragma once
#include <memory>
#include <vector>
#include "SceneNames.h"
#include "Scene/Scene.h"
#include "3D/Camera.h"
#include "3D/CameraController.h"
#include "3D/CameraHandle.h"
#include "2D/Sprite.h"
#include "Game/Arena.h"
#include "2D/FadeOverlay.h"
#include "Game/BulletManager.h"
#include "Game/EffectManager.h"
#include "Game/EnemyManager.h"
#include "Game/EnemyShotManager.h"
#include "Game/FeedbackEvent.h"
#include "Game/HudAnimation.h"
#include "Input/MenuCursor.h"
#include "Game/PhaseDirector.h"
#include "Game/Player.h"
#include "Game/Reticle.h"
#include "Game/ShootingMath.h"
#include "Game/TutorialDirector.h"
#include "Game/TutorialOverlay.h"
#include "Game/GameContext.h"

/// <summary>
/// ゲーム本体のシーン。壁で囲まれたアリーナで、自機を動かし、狙って弾を撃つ。
/// フェーズごとに敵が強くなり、最後のフェーズを生き残れば、クリア。
/// チュートリアルも、このシーンで遊ぶ（操作はゲームと同じ。フェーズは進まず、敵は自然には出てこない。
/// 説明に沿って、移動・射撃・回収を試し、最後に動かない敵を倒したら、ゲームへ進む）
/// </summary>
class GameScene : public Engine::Scene {
public:
	/// <summary>
	/// シーンの種類
	/// </summary>
	enum class Mode {
		kGame,     //!< ゲーム本体
		kTutorial, //!< チュートリアル（終えたら、ゲーム本体へ）
	};

	explicit GameScene(const Shooter::GameContext& context, Mode mode = Mode::kGame) : context_(context), mode_(mode) {}

	void Initialize() override;
	void Update() override;
	void DrawImGui() override;
	void Draw(ID3D12GraphicsCommandList* commandList) override;
	void Finalize() override;

	/// <summary>
	/// 画像の中心を基準に、拡大・縮小して出すスプライト（フェーズの開始の文字・カウント）
	/// </summary>
	struct AnnounceSprite {
		std::unique_ptr<Engine::Sprite> sprite;
		Engine::Vector2 baseSize = { 0.0f, 0.0f }; // 画像そのままの大きさ（倍率 1 のとき）
	};

private:
	/// <summary>
	/// 斜め視点・平行投影のカメラを設定し、自機の追従を始める
	/// </summary>
	void SetupCamera();

	/// <summary>
	/// カメラが追従する範囲を、アリーナの広さに合わせる
	/// </summary>
	void UpdateCameraBounds();

	/// <summary>
	/// 調整値のアリーナの広さを反映する（壁を並べ直し、自機を内側へ戻し、敵と弾を消す）
	/// </summary>
	void ApplyArenaSize();

	/// <summary>
	/// フェーズを進め、区切りを処理する（倒れている間は、止める）
	/// </summary>
	void UpdatePhases(float deltaTime);

	/// <summary>
	/// フェーズの区切りの処理（フェーズを越えたら、敵を一掃して、光らせる。次のフェーズが始まったら、光らせる）
	/// </summary>
	void HandlePhaseResult(const Shooter::PhaseUpdateResult& result);

	/// <summary>
	/// 画面を、一瞬光らせる（フェーズの区切り）
	/// </summary>
	void StartFlash(const Engine::Vector4& color);

	/// <summary>
	/// フェーズのゲージを、フェーズの数に合わせて作り直す
	/// </summary>
	void RebuildPhaseHud(int phaseCount);

	/// <summary>
	/// フェーズのゲージの長さ・色を、フェーズの進み具合に合わせる
	/// </summary>
	void UpdatePhaseHud();

	/// <summary>
	/// フェーズの開始の文字（PHASE と番号）と、戦闘が終わる3秒前からのカウントの、動きを進める
	/// </summary>
	void UpdatePhaseAnnounce(float deltaTime);

	/// <summary>
	/// フェーズの開始の文字と、カウントを描く（出していなければ、何もしない）
	/// </summary>
	void DrawPhaseAnnounce();

	[[nodiscard]] bool IsTutorial() const { return mode_ == Mode::kTutorial; }

	// 調整値（アプリ全体で1つ。起動時に、ファイルから読んである）
	[[nodiscard]] const Shooter::GameParams& Params() const;

	/// <summary>
	/// このシーンの登録名（やり直すときに、同じシーンを作り直すため）
	/// </summary>
	[[nodiscard]] const char* GetSceneName() const { return IsTutorial() ? SceneNames::kTutorial : SceneNames::kGame; }

	/// <summary>
	/// チュートリアルを進める（段階を達成したら、音と光で知らせる。敵を倒す段階が始まったら、的を出す。終えたら、ゲームへ）
	/// </summary>
	void UpdateTutorial(float deltaTime, const Shooter::TutorialInput& input);

	/// <summary>
	/// 段階を達成したとき・次の段階が始まったときの処理
	/// </summary>
	void HandleTutorialResult(const Shooter::TutorialUpdateResult& result);

	/// <summary>
	/// チュートリアルの的（動かない敵）を、アリーナの中に出す
	/// </summary>
	void SpawnTutorialTargets();

	/// <summary>
	/// プレイを終える（結果を記録して、結果の画面へ）。倒れたとき・クリアしたとき
	/// </summary>
	void FinishPlay(bool cleared);

	/// <summary>
	/// 暗転を始め、終わったら、指定のシーンへ移る
	/// </summary>
	void LeaveTo(const char* sceneName);

	/// <summary>
	/// ゲームを1フレーム進める（自機・射撃・フェーズ・敵・弾・ゲームの流れ・HUD・カメラ）。ポーズ中は呼ばない
	/// </summary>
	void UpdateGameplay(float deltaTime);

	/// <summary>
	/// ポーズの開閉と、メニューの操作（選ぶ・決定する）
	/// </summary>
	void UpdatePause(float deltaTime);

	/// <summary>
	/// ポーズのメニューの見た目（選んでいる項目を、明るく、帯で示す）を、カーソルに合わせる
	/// </summary>
	void UpdatePauseMenu();

	/// <summary>
	/// カメラが地面上で向いている向き（画面の右・画面の上）を求める。ゲームのカメラ基準で、デバッグカメラは含まない
	/// </summary>
	void GetScreenBasis(Engine::Vector2* outRight, Engine::Vector2* outUp) const;

	/// <summary>
	/// 入力（キーボード・ゲームパッド）から、カメラの向きに合わせた移動方向を求める
	/// </summary>
	[[nodiscard]] Engine::Vector3 ReadMoveDirection(const Engine::Vector2& screenRight, const Engine::Vector2& screenUp) const;

	/// <summary>
	/// 照準を更新する（マウス・右スティックのうち、直近で操作されたほう）。
	/// 狙っている向きと、狙っているか（ゲームパッドで何も傾けていないときは false）を更新する
	/// </summary>
	void UpdateAim(const Engine::Vector2& screenRight, const Engine::Vector2& screenUp);

	/// <summary>
	/// 射撃ボタンを押しているか（マウス左・RT。押し続けている間も true）。弾が手元にあれば、撃つ間隔ごとに撃つ（長押しで連射）
	/// </summary>
	[[nodiscard]] bool IsFireHeld() const;

	/// <summary>
	/// 回収ボタンが、このフレームで押されたか（Space・A。押した瞬間だけ）。飛んでいる弾・止まっている弾を、呼び戻す
	/// </summary>
	[[nodiscard]] bool IsRecallPressed() const;

	/// <summary>
	/// 残機のハートと、弾の残数の印を、今の状態に合わせる
	/// </summary>
	/// <param name="deltaTime">ハートの演出を進める時間（0 なら、進めない）</param>
	void UpdateHud(float deltaTime);

private:
	Shooter::Arena arena_;
	Shooter::Player player_;
	Shooter::BulletManager bullets_;
	Shooter::EnemyManager enemies_;
	Shooter::EnemyShotManager enemyShots_; // 砲台が撃った弾
	Shooter::EffectManager effects_;
	Shooter::FeedbackQueue feedback_;
	Shooter::Reticle reticle_; // 照準（スコープのような印と、自機から照準までの点線）

	// HUD（残機のハート）と、倒れたときの画面の色（フォントがなくても、Releaseでも出せるよう、スプライトで作る）
	std::vector<std::unique_ptr<Engine::Sprite>> heartsFull_;  // 残っている残機（塗りつぶしたハート）
	std::vector<std::unique_ptr<Engine::Sprite>> heartsEmpty_; // 失った残機（枠だけのハート）
	std::unique_ptr<Engine::Sprite> heartPop_;                 // 失った瞬間に、ふくらんで消えるハート
	int shownLives_ = -1;        // 前のフレームの残機（減ったことを見つけるため。-1 は、まだ見ていない）
	int heartPopIndex_ = 0;      // ふくらんで消えるハートの位置
	float heartPopTimer_ = 0.0f; // ふくらんで消える演出の、残り時間
	std::unique_ptr<Engine::Sprite> deathOverlay_;
	std::vector<std::unique_ptr<Engine::Sprite>> ammoFull_;  // 弾の残数: 撃てる弾（塗りつぶした丸。ハートの下に、同時に飛べる数だけ並べる）
	std::vector<std::unique_ptr<Engine::Sprite>> ammoEmpty_; // 弾の残数: 手元にない弾（輪。飛んでいる・止まっている弾の分）
	std::vector<std::unique_ptr<Engine::Sprite>> controlRows_; // 操作のキー・ボタン（弾の残数の下に、移動・射撃・回収の順に並べる）
	std::unique_ptr<Engine::Sprite> pauseControl_;             // ポーズの操作（[ESC] / メニューボタン。左上）
	std::unique_ptr<Engine::Sprite> skipControl_;              // チュートリアルだけ: ポーズの操作の横の「SKIP」

	// フェーズ: 進行と、画面の上のゲージ（フェーズごとに、枠と中身）と、区切りで画面を光らせる板
	Shooter::PhaseDirector phases_;
	std::vector<std::unique_ptr<Engine::Sprite>> phaseBacks_;
	std::vector<std::unique_ptr<Engine::Sprite>> phaseFills_;
	std::unique_ptr<Engine::Sprite> flashOverlay_;
	Engine::Vector4 flashColor_ = { 1.0f, 1.0f, 1.0f, 0.0f };
	float flashTimer_ = 0.0f;  // 光の残り時間
	float hudTime_ = 0.0f;     // ゲージの点滅に使う時間

	// フェーズの開始の文字（「PHASE」と番号の画像を並べる）と、戦闘が終わる3秒前からのカウント（3・2・1 の画像）。
	// どちらも、画像の中心を基準に、拡大・縮小して動かす
	AnnounceSprite phaseLabel_;               // 「PHASE」
	std::vector<AnnounceSprite> phaseDigits_; // 番号の 1〜9
	std::vector<AnnounceSprite> countDigits_; // カウントの 1・2・3
	float bannerTimer_ = -1.0f;               // 開始の文字を出し始めてからの時間（負の間は、まだ出さない）
	int bannerPhase_ = 0;                     // 開始の文字に出す、フェーズの番号（0から）
	Shooter::BannerView bannerView_;
	Shooter::CountdownView countView_;

	// チュートリアル（Mode::kTutorial のときだけ使う）
	Shooter::GameContext context_; // ゲーム全体のもの（効果音・調整値・記録）。実体は Game が持つ
	Mode mode_ = Mode::kGame;
	Shooter::TutorialDirector tutorial_;
	Shooter::TutorialOverlay tutorialOverlay_;
	int countedKills_ = 0; // チュートリアルで、数え終えた撃破数（増えた分を、倒した数として渡す）

	// アリーナの広さ（調整の画面で変わったら、壁を並べ直すため、反映した広さを覚えておく）
	Shooter::ArenaParams appliedArena_;

	// ポーズ: 開いている間は、ゲームの時間を止める。メニューは、上から Resume・Retry（チュートリアルでは Skip）・Title
	static constexpr int kPauseItemCount = 3;
	bool paused_ = false;
	Engine::MenuCursor pauseCursor_{ kPauseItemCount };
	float pauseTime_ = 0.0f; // 選んでいる帯を、脈打たせるための時間
	std::unique_ptr<Engine::Sprite> pauseDim_;       // 画面全体を暗くする板
	std::unique_ptr<Engine::Sprite> pausePanel_;     // メニューの背景
	std::unique_ptr<Engine::Sprite> pauseTitle_;     // 「PAUSE」の文字
	std::unique_ptr<Engine::Sprite> pauseHint_;      // 操作の説明の文字
	std::unique_ptr<Engine::Sprite> pauseHighlight_; // 選んでいる項目の、帯
	std::unique_ptr<Engine::Sprite> pauseItems_[kPauseItemCount]; // 項目の文字

	// 照準
	Shooter::AimSource aimSource_ = Shooter::AimSource::kMouse;
	Engine::Vector3 aimDirection_ = { 0.0f, 0.0f, 1.0f }; // 直近の、狙っている向き
	Engine::Vector3 aimPoint_ = { 0.0f, 0.0f, 0.0f };     // マウスのカーソルが指す、弾の高さの位置（狙う向きを決めるため）
	bool aiming_ = false;                                 // 狙っているか（ゲームパッドで、スティックを離している間は false）

	// 連射
	float fireCooldown_ = 0.0f;

	// このシーンのカメラ（CameraManager に登録して、今のカメラにする。終了時に削除する）と、それを自機に追従させるコントローラ
	Engine::CameraHandle cameraHandle_;
	Engine::CameraController cameraController_;

	// ゲームの流れ
	Engine::FadeOverlay fade_;
	float survivalTime_ = 0.0f; // 生き延びた時間（倒れるまで進む）
	float deathTimer_ = 0.0f;   // 倒れてからの時間
	float clearTimer_ = 0.0f;   // クリアしてからの時間
	bool leaving_ = false;      // 次のシーンへ進む暗転に入ったか
	const char* nextScene_ = SceneNames::kGameOver; // 暗転が終わったら移るシーン（結果の画面・やり直し・タイトル）

	bool showColliders_ = true; // 当たり判定のデバッグ表示（Debug/Developmentのみ有効）
};
