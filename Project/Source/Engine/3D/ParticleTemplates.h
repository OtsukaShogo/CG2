#pragma once
#include "ParticleTemplate.h"

namespace Engine {

/// <summary>
/// エンジンの標準テンプレート（値を返すだけ。コピーして、色・数・モデルなどを変えて使う）。
/// 位置は Emit で指定し、向きを持つもの（火の粉など）は emit.direction を、出す向きにする
/// </summary>
namespace ParticleTemplates {

/// <summary>
/// 炎: もとの炎（CG2 の ParticleSystem）と同じ見た目。その場で小さくばらけて、ゆらぐ。
/// 色は、白っぽい黄 → 橙 → 暗い赤（更新処理で、3段階に変える）。燃え尽きるにつれて小さくなり、終盤に急に消える（加算）。
/// もとと同じ量にするには、エミッタで 1/60 秒ごとに4個（emit.count）ずつ出す。上へ流すときは、場（AccelerationField）や emit.acceleration を使う
/// </summary>
[[nodiscard]] ParticleTemplate Fire();

/// <summary>
/// 火の粉: 小さく速く散り、重力で落ちる。寿命は短く、白黄から橙へ（加算）。着弾・金属のぶつかり・跳弾
/// </summary>
[[nodiscard]] ParticleTemplate Spark();

/// <summary>
/// 煙: ゆっくり上がりながら、膨らんで薄れる。フェードインし、ゆっくり回る（通常ブレンド・Resource/smoke.png）。爆発の後・壊れた物・着地。
/// 通常ブレンドで別のテクスチャを使うときは、アルファで形を持つ画像にする（明るさだけの画像は、四角い端が見える）
/// </summary>
[[nodiscard]] ParticleTemplate Smoke();

/// <summary>
/// 爆発: 一度に多く全方向へ出て、空気抵抗で止まる。橙から赤、暗い色へ（加算）。撃破・破壊
/// </summary>
[[nodiscard]] ParticleTemplate Explosion();

/// <summary>
/// キラキラ: 小さな光が、回りながら漂って、少し上へ上がる。フェードイン・アウト（加算）。アイテム取得・回復・魔法・強化
/// </summary>
[[nodiscard]] ParticleTemplate Sparkle();

/// <summary>
/// 破片: 立方体が、回りながら飛んで、重力で落ちる（ビルボードなし・通常ブレンド）。壊れる物・撃破の追加演出。
/// appearance.modelFilePath に obj を入れると、その形の破片になる
/// </summary>
[[nodiscard]] ParticleTemplate Debris();

} // namespace ParticleTemplates

} // namespace Engine
