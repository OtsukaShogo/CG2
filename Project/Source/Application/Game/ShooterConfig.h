#pragma once

// ゲームの固定の値（大きさの基準・カメラ・画面の配置・プールの容量など）をまとめた場所。
// 遊びながら調整する数値（アリーナの広さ・速さ・連射・体力・フェーズなど）は、GameParams.h に置き、JSON に保存する。
// 単位は、長さが「ワールドの1単位」、時間が「秒」。
namespace Shooter::Config {

// ---- アリーナ（壁で囲まれた戦場。広さは GameParams） ----
inline constexpr float kWallThickness = 2.0f;
inline constexpr float kWallHeight = 1.2f; //!< 壁の高さ。手前の壁に寄っても、斜め上からのカメラで、自機が隠れない高さ（弾の高さ 1.0 より高く、弾は跳ね返る）

// ---- 自機 ----
inline constexpr float kPlayerRadius = 0.5f;       //!< カプセルの半径
inline constexpr float kPlayerHeight = 1.8f;       //!< カプセルの全体の高さ

// ---- カメラ（斜めから、自機を追従する平行投影） ----
inline constexpr float kCameraPitch = 0.95f;       //!< 見下ろす角度（ラジアン。π/2 で真上から）
inline constexpr float kCameraDistance = 30.0f;    //!< 注視点からの距離（平行投影なので、見た目の大きさには影響しない）
inline constexpr float kCameraOrthoHeight = 16.0f; //!< 画面の縦に映す範囲（ワールドの長さ）
inline constexpr float kCameraFollowSpeed = 8.0f;  //!< 追従の速さ

// ---- 射撃 ----
inline constexpr float kBulletHeight = 1.0f;        //!< 弾を撃つ高さ。マウスの照準も、この高さの水平面で判定する
inline constexpr int kBulletPoolCapacity = 256;     //!< 同時に飛べる弾の最大数
inline constexpr float kMuzzleDistance = kPlayerRadius + 0.3f; //!< 自機の中心から、弾が出る位置までの距離
inline constexpr float kAimStickThreshold = 0.25f;  //!< 右スティックを、狙う操作とみなす傾き
inline constexpr float kReticleDistance = 5.0f;     //!< 照準を出す、自機からの距離（マウスでもスティックでも、狙う向きのこの距離に出す）
inline constexpr float kReticleRadius = 0.45f;      //!< 照準の輪の半径
inline constexpr float kReticleDotSpacing = 0.32f;  //!< 自機と照準を結ぶ点線の、点の間隔
inline constexpr float kReticleDotSpeed = 1.6f;     //!< 点線の点が、照準の方へ流れる速さ（1秒あたりの長さ）
inline constexpr float kRecallCatchMargin = 0.3f;   //!< 呼び戻した弾を受け止める距離の余裕（自機の半径 + 弾の半径 + これ）

// ---- 敵 ----
inline constexpr float kEnemyRadius = 0.45f;          //!< 敵の体の半径（敵どうし・自機・壁との押し合いに使う）
inline constexpr float kEnemyHeight = 1.5f;           //!< 敵の体の高さ
inline constexpr int kEnemyPoolCapacity = 128;        //!< 同時に存在できる敵の最大数（プールの容量）
inline constexpr int kEnemyShotPoolCapacity = 128;    //!< 同時に飛べる、砲台の弾の最大数
inline constexpr float kEnemySpawnMargin = 1.5f;      //!< 出現位置の、壁からの内側への余裕
inline constexpr float kEnemySpawnInTime = 0.4f;      //!< 出現演出の時間（この間は、動かず、押し合いもしない）

// ---- 戦闘 ----
inline constexpr float kEnemyHitFlashTime = 0.09f;    //!< 敵が弾を受けたとき、白く光る時間（秒）
inline constexpr float kContactMargin = 0.12f;        //!< 接触とみなす距離の余裕（押し合いで、ちょうど接した状態でも、途切れないように）
inline constexpr float kBlinkPeriod = 0.08f;          //!< 無敵中の点滅の周期（秒）

// ---- HUD（画面の左下に、上から、残機のハート・弾の残数・操作のキー・ボタン。左上に、ポーズの操作。ピクセル単位） ----
inline constexpr float kHudMargin = 24.0f;
inline constexpr float kHeartSize = 36.0f;       //!< ハート1つの大きさ
inline constexpr float kHeartGap = 6.0f;         //!< ハートの間隔
inline constexpr int kHeartMaxShown = 12;        //!< 並べるハートの最大数（残機を大きくしても、画面からはみ出さないように）
inline constexpr float kHeartPopTime = 0.45f;    //!< 残機を失ったとき、ハートがふくらんで消える時間（秒）
inline constexpr float kAmmoTopGap = 10.0f;      //!< ハートから、弾の残数の印までの間隔
inline constexpr float kAmmoIconSize = 20.0f;    //!< 弾の残数の印（丸）の大きさ。同時に飛べる数だけ、横に並べる
inline constexpr float kAmmoIconGap = 6.0f;      //!< 弾の残数の印の間隔
inline constexpr int kAmmoMaxShown = 20;         //!< 並べる印の最大数（同時に飛べる数を大きくしても、画面からはみ出さないように）
inline constexpr float kControlsTopGap = 12.0f;  //!< 弾の残数の印から、操作のキー・ボタンの1行目までの間隔
inline constexpr float kControlsRowGap = 6.0f;   //!< 操作のキー・ボタンの、行の間隔
inline constexpr int kControlsRowCount = 3;      //!< 操作のキー・ボタンの行の数（移動・射撃・回収）
inline constexpr float kControlsRowHeight = 40.0f; //!< 操作のキー・ボタンの、1行の高さ（画像の高さ）

// ---- 調整値のファイル ----
inline constexpr const char* kGameParamsPath = "Resource/Data/GameParams.json"; //!< 起動時に読み、調整の画面から保存する（作業フォルダからの相対パス）

// ---- フェーズ（HUD の、画面の上の中央に出すゲージ。ピクセル単位） ----
inline constexpr float kPhaseBarWidth = 480.0f;   //!< ゲージ全体の幅（フェーズの数で、等分する）
inline constexpr float kPhaseBarHeight = 16.0f;
inline constexpr float kPhaseBarGap = 8.0f;       //!< フェーズの間の隙間
inline constexpr float kPhaseBarTop = 24.0f;      //!< 画面の上からの位置
inline constexpr float kPhaseBarBorder = 3.0f;
inline constexpr float kPhaseFlashTime = 0.6f;    //!< フェーズの区切りで、画面が光る時間（秒）
inline constexpr int kPhaseCountdownFrom = 3;      //!< フェーズの戦闘が終わる、この秒数前から、画面の中央上に、残り秒数を数えて出す
inline constexpr float kPhaseCountCenterY = 150.0f; //!< カウントの数字の、中心の高さ（画面の上から）
inline constexpr float kPhaseBannerCenterY = 230.0f; //!< フェーズの開始の文字（PHASE と番号）の、中心の高さ（画面の上から）
inline constexpr float kPhaseBannerDigitGap = 0.0f; //!< 「PHASE」と番号の間隔（画像の光の余白に、足す量）
inline constexpr float kPhaseBannerFirstDelay = 0.35f; //!< 最初のフェーズの文字を、シーンが明るくなってから出すまでの時間（秒）
inline constexpr float kClearToResultDelay = 2.5f; //!< クリアしてから、結果の画面へ進むまでの時間（秒）

// ---- ゲームの流れ（シーンの遷移） ----
inline constexpr float kFadeInTime = 0.4f;          //!< シーンの開始時の、明るくなる時間（秒）
inline constexpr float kFadeOutTime = 0.35f;        //!< シーンを出るときの、暗くなる時間（秒）
inline constexpr float kSceneInputLockTime = 0.45f; //!< シーンの開始直後に、操作を受け付けない時間（前のシーンのクリックなどが、誤って効かないように）
inline constexpr float kDeathToResultDelay = 1.6f;  //!< 倒れてから、ゲームオーバー画面へ進むまでの時間（秒）
inline constexpr float kDeathSkipLockTime = 0.5f;   //!< 倒れた直後に、決定ボタンで先へ進めない時間（連射のクリックで、飛ばしてしまわないように）

// ---- 演出・音 ----
inline constexpr float kBulletTrailInterval = 0.015f; //!< 弾が、軌跡のパーティクルを残す間隔（秒。短いほど、軌跡が途切れない線になる）
inline constexpr float kPlayerChestHeight = 1.0f;    //!< 自機の被弾の演出を出す高さ（胸の高さ）

} // namespace Shooter::Config
