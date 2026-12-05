#pragma once

namespace Shooter {

// ---- イージング（t は 0〜1。範囲の外は、端に丸める） ----

/// <summary>
/// 速く動き出して、ゆっくり止まる
/// </summary>
[[nodiscard]] float EaseOutCubic(float t);

/// <summary>
/// ゆっくり動き出して、速く終わる
/// </summary>
[[nodiscard]] float EaseInCubic(float t);

/// <summary>
/// 速く動き出して、終わりの値を少し越えてから、戻って止まる（弾むような動き）
/// </summary>
[[nodiscard]] float EaseOutBack(float t);

/// <summary>
/// 残り時間のカウント（3・2・1）の、1フレーム分の見た目
/// </summary>
struct CountdownView {
	int number = 0;      //!< 出す数字（0 なら、出さない）
	float scale = 1.0f;  //!< 画像の大きさの倍率
	float alpha = 0.0f;  //!< 不透明度（0〜1）
};

/// <summary>
/// フェーズの開始の文字（PHASE と番号）の、1フレーム分の見た目
/// </summary>
struct BannerView {
	bool visible = false; //!< 出すか
	float scale = 1.0f;   //!< 画像の大きさの倍率
	float alpha = 0.0f;   //!< 不透明度（0〜1）
};

/// <summary>
/// カウントの動き。数字は、切り替わった瞬間に大きく出て、弾みながら縮んで落ち着き、
/// 次の数字に変わる直前に、縮みながら消える
/// </summary>
namespace CountdownAnim {
inline constexpr float kPopTime = 0.3f;     //!< 出てから、落ち着くまで（秒）
inline constexpr float kStartScale = 2.0f;  //!< 出た瞬間の大きさ
inline constexpr float kOutTime = 0.2f;     //!< 消え始めてから、消えるまで（秒。数字が変わる直前）
inline constexpr float kEndScale = 0.6f;    //!< 消える瞬間の大きさ
} // namespace CountdownAnim

/// <summary>
/// フェーズの開始の文字の動き。小さく出て、弾みながら広がって落ち着き、しばらく見せたあと、広がりながら消える
/// </summary>
namespace BannerAnim {
inline constexpr float kInTime = 0.45f;     //!< 出てから、落ち着くまで（秒）
inline constexpr float kHoldTime = 1.3f;    //!< 落ち着いて、見せている時間（秒）
inline constexpr float kOutTime = 0.4f;     //!< 消え始めてから、消えるまで（秒）
inline constexpr float kStartScale = 0.3f;  //!< 出た瞬間の大きさ
inline constexpr float kEndScale = 1.3f;    //!< 消える瞬間の大きさ
inline constexpr float kTotalTime = kInTime + kHoldTime + kOutTime;
} // namespace BannerAnim

/// <summary>
/// カウントの見た目を求める。残り時間が countFrom 秒以下になったら、countFrom から 1 まで数える
/// （残り 2.4 秒なら 3、残り 0.5 秒なら 1）。残り時間が 0 以下、または countFrom 秒より多ければ、出さない
/// </summary>
/// <param name="timeLeft">区切りまでの、残り時間（秒）</param>
/// <param name="countFrom">数え始める数（3 なら、3・2・1）</param>
[[nodiscard]] CountdownView EvaluateCountdown(float timeLeft, int countFrom);

/// <summary>
/// フェーズの開始の文字の見た目を求める
/// </summary>
/// <param name="elapsed">出し始めてからの時間（秒）。負の間・出し終えたあとは、出さない</param>
[[nodiscard]] BannerView EvaluatePhaseBanner(float elapsed);

} // namespace Shooter
