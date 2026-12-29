#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "Math/Quaternion.h"
#include "Math/Vector3.h"
#include "Math/Vector4.h"

namespace Engine {

/// <summary>
/// アニメーションで動かす値の種類
/// </summary>
enum class AnimationPath {
	kTranslation, //!< 位置
	kRotation,    //!< 回転（クォータニオン）
	kScale,       //!< 大きさ
};

/// <summary>
/// キーとキーの間の求め方（glTF と同じ）
/// </summary>
enum class AnimationInterpolation {
	kLinear,      //!< 直線でつなぐ（回転は Slerp）
	kStep,        //!< 次のキーまで、前のキーの値のまま
	kCubicSpline, //!< なめらかな曲線（キーごとに、入る向き・値・出る向きの 3 つを持つ）
};

/// <summary>
/// 1つの骨（ノード）の、1つの値（位置・回転・大きさのどれか）の動き
/// </summary>
struct AnimationChannel {
	int32_t node = -1;                                     //!< 動かすノードの番号（モデルの GetNodes の番号）
	AnimationPath path = AnimationPath::kTranslation;
	AnimationInterpolation interpolation = AnimationInterpolation::kLinear;
	std::vector<float> times;                              //!< キーの時間（秒。小さい順）
	std::vector<Vector4> values;                           //!< キーの値（位置・大きさは xyz、回転は xyzw）。kCubicSpline は 1 キーに 3 つ（入る向き・値・出る向き）
};

/// <summary>
/// アニメーションの中の、決まった時間に起こすイベント（足音・攻撃の当たり判定など）
/// </summary>
struct AnimationEvent {
	float time = 0.0f; //!< 時間（秒）
	std::string name;  //!< 名前（ゲームのコードが、名前で何をするか決める）
};

/// <summary>
/// アニメーション 1 つ分（「歩く」「走る」など）。モデルの読み込みのときに作り、何体でも共有する
/// </summary>
struct AnimationClip {
	std::string name;
	float duration = 0.0f;                  //!< 長さ（秒。いちばん遅いキーの時間）
	std::vector<AnimationChannel> channels;

	/// <summary>
	/// channels から、長さ（duration）を求め直す
	/// </summary>
	void ComputeDuration();
};

/// <summary>
/// チャンネルの、ある時間の値を求める（最初のキーより前は最初の値、最後のキーより後は最後の値）
/// </summary>
/// <param name="channel">チャンネル</param>
/// <param name="time">時間（秒）</param>
/// <returns>値（位置・大きさは xyz、回転は xyzw。回転は長さ 1 にしたもの）。キーがなければ 0</returns>
[[nodiscard]] Vector4 SampleAnimationChannel(const AnimationChannel& channel, float time);

/// <summary>
/// Vector4 を、回転（クォータニオン）として使う
/// </summary>
[[nodiscard]] inline Quaternion ToQuaternion(const Vector4& v) { return { v.x, v.y, v.z, v.w }; }

/// <summary>
/// Vector4 の xyz を、Vector3 として使う
/// </summary>
[[nodiscard]] inline Vector3 ToVector3(const Vector4& v) { return { v.x, v.y, v.z }; }

} // namespace Engine
