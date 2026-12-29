#pragma once
#include"Math/Vector4.h"
#include"Math/Vector2.h"
#include"Math/Vector3.h"
#include <cstdint>

namespace Engine {

/// <summary>
/// 頂点1つ分のデータ（座標・UV座標・法線）
/// </summary>
struct VertexData {
	Vector4 position;
	Vector2 texcoord;
	Vector3 normal;
};

/// <summary>
/// 骨で動かす頂点の、骨の番号と重み（VertexData とは別の頂点バッファ（スロット 1）に入れる）
/// </summary>
struct SkinVertexData {
	float weights[4] = { 1.0f, 0.0f, 0.0f, 0.0f }; //!< 骨ごとの重み（合計 1）
	uint16_t joints[4] = { 0, 0, 0, 0 };           //!< 骨の番号（スキンの joints の並び。0〜255）
};
static_assert(sizeof(SkinVertexData) == 24, "SkinVertexData の大きさが、入力レイアウトと合わない");

} // namespace Engine
