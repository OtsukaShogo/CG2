#pragma once
#include <cstdint>
#include <optional>
#include <string>

#include "Inspectable.h"
#include "AssetCatalog.h"
#include "Math/Vector2.h"
#include "Math/Vector3.h"
#include "Math/Vector4.h"
#include "Math/WorldTransform.h"

namespace Engine {

class JsonValue;

/// <summary>
/// エディタで編集する項目の一覧を、1か所に書くためのもの（Inspectable::OnInspect に渡される）。
/// 同じ OnInspect が、詳細パネルの表示・上書きの保存・読み込み・ギズモ・選択の枠のそれぞれに使われる
/// （そのたびに「今は何をするときか」が変わるので、OnInspect には、項目を並べること以外を書かない）。
///
/// ・項目の名前（name）は、詳細パネルの表示と、保存するときの名前を兼ねる（コードの変数名の英語にする。後から変えると、保存した値が読めなくなる）
/// ・Position / Rotation / Scale / Transform の項目は、ギズモでも動かせる（最初に書いたものが使われる）
/// ・Child は、持っている別のもの（Object3d など）の項目を、中に並べる
/// ・取得・設定の関数しかない値は、ローカル変数に写して項目にし、その後で設定し直す
///     bool lighting = material_.IsLightingEnabled();
///     fields.Bool("Enable Lighting", lighting);
///     material_.SetEnableLighting(lighting);
/// </summary>
class InspectorFields {
public:
	/// <summary>
	/// 今は何をするときか
	/// </summary>
	enum class Mode {
		kDraw,           // 詳細パネルに表示して、編集する
		kSave,           // 上書きとして、JSON に書き出す
		kLoad,           // JSON から、値を戻す
		kCollect,        // ギズモで動かす値と、選択の枠を集める
		kApplyTransform, // ギズモで動かした値を、書き込む
	};

	explicit InspectorFields(Mode mode) : mode_(mode) {}

	[[nodiscard]] Mode GetMode() const { return mode_; }
	[[nodiscard]] bool IsDrawing() const { return mode_ == Mode::kDraw; }

public: // 項目
	void Float(const char* name, float& value, float speed = 0.01f, float min = 0.0f, float max = 0.0f, const char* format = "%.3f");
	void Int(const char* name, int& value, int min = 0, int max = 0); // min と max が同じなら、範囲なし
	void Bool(const char* name, bool& value);
	void Float2(const char* name, Vector2& value, float speed = 0.01f);
	void Float3(const char* name, Vector3& value, float speed = 0.01f);
	void Color(const char* name, Vector4& rgba);
	void Color(const char* name, Vector3& rgb);
	void Angle(const char* name, float& radians, float minDegrees = -180.0f, float maxDegrees = 180.0f); // 度で表示する
	void Enum(const char* name, int& index, const char* const* labels, int count);                       // 選択肢から選ぶ

	// ギズモでも動かせる項目
	void Position(const char* name, Vector3& translate, float speed = 0.05f); // 移動
	void Rotation(const char* name, Vector3& radians);                       // 回転（オイラー角。度で表示する）
	void Scale(const char* name, Vector3& scale, float speed = 0.01f);       // 拡大
	void Transform(const char* name, WorldTransform& transform);             // 移動・回転・拡大をまとめて

	/// <summary>
	/// 素材のファイルのパス（"Resource/..."）。コンテンツブラウザからドラッグして落とすか、一覧から選ぶ。
	/// 空は「なし」。変わったら、OnInspectorChanged で読み込み直す（パスの文字列を変えるだけなので）
	/// </summary>
	void Asset(const char* name, std::string& path, AssetKind kind);
	void Model(const char* name, std::string& path) { Asset(name, path, AssetKind::kModel); }
	void Texture(const char* name, std::string& path) { Asset(name, path, AssetKind::kTexture); }
	void Sound(const char* name, std::string& path) { Asset(name, path, AssetKind::kSound); }

	/// <summary>
	/// 文字列
	/// </summary>
	void String(const char* name, std::string& value);

	/// <summary>
	/// 持っている別のもの（IInspectable）の項目を、中に並べる（nullptr なら何もしない）
	/// </summary>
	void Child(const char* name, IInspectable* child);

	// 表示だけのもの（保存しない）
	void Text(const char* text);
	void Separator(const char* label = nullptr);
	[[nodiscard]] bool Button(const char* label); // 押したフレームだけ true（表示のときだけ）

public: // 結果（Inspectable が使う）
	void SetJson(JsonValue* out) { out_ = out; }
	void SetJson(const JsonValue* in) { in_ = in; }
	void SetGizmoTransform(const InspectorTransform& transform) { transform_ = transform; }

	[[nodiscard]] bool IsChanged() const { return changed_; }
	[[nodiscard]] uint32_t GetGizmoOperations() const { return gizmoOperations_; }
	[[nodiscard]] const InspectorTransform& GetGizmoTransform() const { return transform_; }
	[[nodiscard]] const std::optional<InspectorBounds>& GetChildBounds() const { return childBounds_; }

private:
	// 項目の名前（"##" から後ろは表示しない、ImGui の決まりと同じ。保存の名前は、"##" の前まで）
	[[nodiscard]] static std::string KeyOf(const char* name);
	void BindGizmo(uint32_t operation, Vector3& value);
	void Vector3Field(const char* name, Vector3& value, float speed, bool angles);

	Mode mode_;
	JsonValue* out_ = nullptr;
	const JsonValue* in_ = nullptr;
	bool changed_ = false;
	uint32_t gizmoOperations_ = GizmoOperation::kNone; // 項目で見つかった、ギズモで動かせる操作
	InspectorTransform transform_;
	std::optional<InspectorBounds> childBounds_;
};

/// <summary>
/// 項目の一覧（OnInspect）を書くだけで、エディタで扱えるようにする基底クラス。
/// 詳細パネル・上書きの保存と読み込み・元に戻す・ギズモ・選択の枠が、OnInspect から自動で作られる
///
///   class Player : public Engine::Inspectable {
///   protected:
///       void OnInspect(Engine::InspectorFields& fields) override {
///           fields.Transform("Transform", transform_);
///           fields.Float("Speed", speed_, 0.1f, 0.0f, 100.0f);
///           fields.Child("Model", model_.get());
///       }
///   };
///
/// 選択の枠は、Child のうち最初に枠を持つもの、なければ Position の位置の小さな箱（変えたいときは GetInspectorBounds を上書きする）
/// </summary>
class Inspectable : public IInspectable {
public:
	/// <summary>
	/// 種類の名前（既定は、クラスの名前。保存したデータの確かめにも使う）
	/// </summary>
	[[nodiscard]] const char* GetInspectorTypeName() const override;

	bool DrawInspector() override;
	void SaveOverride(JsonValue& out) const override;
	void LoadOverride(const JsonValue& in) override;
	[[nodiscard]] uint32_t GetGizmoOperations() const override;
	[[nodiscard]] InspectorTransform GetGizmoTransform() const override;
	void SetGizmoTransform(const InspectorTransform& transform) override;
	[[nodiscard]] std::optional<InspectorBounds> GetInspectorBounds() const override;

protected:
	Inspectable() = default;

	/// <summary>
	/// 編集する項目を並べる
	/// </summary>
	virtual void OnInspect(InspectorFields& fields) = 0;

	/// <summary>
	/// エディタで値が変わった後に呼ばれる（詳細パネル・読み込み・ギズモ。値から作るもの（行列など）を作り直すのに使う）
	/// </summary>
	virtual void OnInspectorChanged() {}

private:
	// 保存・集める処理は値を変えないが、OnInspect は1つなので、const を外して呼ぶ
	void Visit(InspectorFields& fields) const { const_cast<Inspectable*>(this)->OnInspect(fields); }

	mutable std::string typeName_; // GetInspectorTypeName の結果（初めて呼んだときに作る）
};

} // namespace Engine
