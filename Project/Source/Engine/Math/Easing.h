#pragma once

namespace Engine {

// イージング（動きの緩急）。t は 0〜1（範囲の外は、端に丸める）。結果は、0 から 1 へ変わる値
// （EaseOutBack・EaseInBack は、途中で 0〜1 を少し越える）。
// 使い方: 位置 = Lerp(始め, 終わり, EaseOutCubic(経過時間 / かける時間))

[[nodiscard]] float EaseInQuad(float t);     //!< ゆっくり動き出す（2乗）
[[nodiscard]] float EaseOutQuad(float t);    //!< ゆっくり止まる（2乗）
[[nodiscard]] float EaseInOutQuad(float t);  //!< ゆっくり動き出して、ゆっくり止まる（2乗）
[[nodiscard]] float EaseInCubic(float t);    //!< ゆっくり動き出して、速く終わる（3乗）
[[nodiscard]] float EaseOutCubic(float t);   //!< 速く動き出して、ゆっくり止まる（3乗）
[[nodiscard]] float EaseInOutCubic(float t); //!< ゆっくり動き出して、ゆっくり止まる（3乗）
[[nodiscard]] float EaseInSine(float t);     //!< ゆっくり動き出す（正弦。いちばん穏やか）
[[nodiscard]] float EaseOutSine(float t);    //!< ゆっくり止まる（正弦）
[[nodiscard]] float EaseInOutSine(float t);  //!< ゆっくり動き出して、ゆっくり止まる（正弦）
[[nodiscard]] float EaseInBack(float t);     //!< 少し逆へ引いてから、動き出す
[[nodiscard]] float EaseOutBack(float t);    //!< 速く動き出して、終わりの値を少し越えてから、戻って止まる（弾むような動き）

} // namespace Engine
