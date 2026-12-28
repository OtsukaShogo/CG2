#pragma once
#include <cstdint>
#include <optional>

#include "Math/Matrix4x4.h"
#include "Math/Vector3.h"

namespace Engine {

class JsonValue;

/// <summary>
/// 選択したときに、ビューポートに出す枠（ローカル空間の箱と、それをワールドへ移す行列）
/// </summary>
struct InspectorBounds {
	Vector3 min;     //!< ローカル空間の箱の最小の角
	Vector3 max;     //!< ローカル空間の箱の最大の角
	Matrix4x4 world; //!< ローカル空間からワールド空間への行列
};

/// <summary>
/// ギズモ（ビューポートの矢印）で動かせる操作（ビットの組み合わせ）
/// </summary>
namespace GizmoOperation {
inline constexpr uint32_t kNone = 0;
inline constexpr uint32_t kTranslate = 1u << 0; //!< 移動
inline constexpr uint32_t kRotate = 1u << 1;    //!< 回転
inline constexpr uint32_t kScale = 1u << 2;     //!< 拡大
inline constexpr uint32_t kAll = kTranslate | kRotate | kScale;
} // namespace GizmoOperation

/// <summary>
/// ギズモで動かす値（拡大・回転（オイラー角、ラジアン）・位置。MakeAffineMatrix と同じ並び）
/// </summary>
struct InspectorTransform {
	Vector3 scale = { 1.0f, 1.0f, 1.0f };
	Vector3 rotate = { 0.0f, 0.0f, 0.0f };
	Vector3 translate = { 0.0f, 0.0f, 0.0f };
};

/// <summary>
/// エディタで扱えるもの（アウトライナに並べ、詳細パネルで編集し、上書きを保存できる）の基底クラス。
/// これを継承して下の関数を実装し、シーンから Outliner::Add で登録する。
///
/// ・DrawInspector … 詳細パネルの中身（ImGui）。値を変えたフレームだけ true を返す（上書きとして記録される）
/// ・SaveOverride / LoadOverride … 上書きする値を JSON にする・JSON から戻す（Release でも読み込みは動く）
/// ・GetInspectorBounds … 選択したときの枠（任意。ない場合は枠を出さず、ビューポートのクリックでも選べない）
/// ・GetGizmoOperations / GetGizmoTransform / SetGizmoTransform … ギズモで動かす（任意。ない場合はギズモを出さない）
/// </summary>
class IInspectable {
public:
	virtual ~IInspectable() = default;

	/// <summary>
	/// 種類の名前（詳細パネルに表示し、保存したデータと種類が合っているかの確認にも使う）
	/// </summary>
	[[nodiscard]] virtual const char* GetInspectorTypeName() const = 0;

	/// <summary>
	/// 詳細パネルの中身を ImGui で作る（USE_IMGUI がないビルドでは呼ばれない）
	/// </summary>
	/// <returns>値を変えた場合は true</returns>
	virtual bool DrawInspector() = 0;

	/// <summary>
	/// 上書きとして保存する値を書き出す
	/// </summary>
	/// <param name="out">書き出し先（JSON のオブジェクト）</param>
	virtual void SaveOverride(JsonValue& out) const = 0;

	/// <summary>
	/// 保存した値を戻す（ない項目は、今の値のまま）
	/// </summary>
	/// <param name="in">読み込む値（JSON のオブジェクト）</param>
	virtual void LoadOverride(const JsonValue& in) = 0;

	/// <summary>
	/// 選択したときに出す枠（なければ std::nullopt）
	/// </summary>
	[[nodiscard]] virtual std::optional<InspectorBounds> GetInspectorBounds() const { return std::nullopt; }

	/// <summary>
	/// ギズモで動かせる操作（GizmoOperation の組み合わせ。kNone ならギズモを出さない）
	/// </summary>
	[[nodiscard]] virtual uint32_t GetGizmoOperations() const { return GizmoOperation::kNone; }

	/// <summary>
	/// ギズモで動かす値を取得する（動かせない成分は、既定の値のままでよい）
	/// </summary>
	[[nodiscard]] virtual InspectorTransform GetGizmoTransform() const { return InspectorTransform{}; }

	/// <summary>
	/// ギズモで動かした値を設定する（GetGizmoOperations で動かせるとした成分だけ使う）
	/// </summary>
	virtual void SetGizmoTransform([[maybe_unused]] const InspectorTransform& transform) {}

protected:
	IInspectable() = default;
	IInspectable(const IInspectable&) = default;
	IInspectable& operator=(const IInspectable&) = default;
	IInspectable(IInspectable&&) = default;
	IInspectable& operator=(IInspectable&&) = default;
};

} // namespace Engine
