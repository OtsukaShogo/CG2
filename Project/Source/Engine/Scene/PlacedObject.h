#pragma once
#include <optional>
#include <string>

#include "Editor/InspectorFields.h"
#include "Math/Vector4.h"
#include "Math/WorldTransform.h"
#include "Serialization/Json.h"

namespace Engine {

class AssetFactory;
class Framework;

/// <summary>
/// 置いた物が作られるときに使えるもの（素材の読み込みなど）
/// </summary>
struct PlaceableContext {
	AssetFactory* assets = nullptr; //!< モデル・テクスチャの読み込み（テストなどでは nullptr）
	Framework* framework = nullptr; //!< エンジンの機能（テストなどでは nullptr）
};

/// <summary>
/// エディタで置ける物の基底クラス。シーンの配置のファイル（Resource/Data/Placement/<シーン名>.json）に保存され、
/// シーンが始まるときに作られる。位置・回転・拡大（Transform）は、どの物にもある（ギズモで動かせる）。
///
/// ゲームの型を置けるようにするには、これを継承して、Framework で1行登録する:
///   class EnemySpawn : public PlacedObject {
///   protected:
///       void OnProperties(InspectorFields& fields) override {
///           fields.Int("Count", count_, 1, 20);       // 詳細パネルの項目（保存もされる）
///       }
///   public:
///       int count_ = 3;
///   };
///   // Game::OnInitialize などで:
///   RegisterPlaceable<EnemySpawn>("EnemySpawn", "敵の出る位置");
/// シーンのコードからは、GetPlacedObjects<EnemySpawn>() で、置いた物を取り出せる
/// </summary>
class PlacedObject : public Inspectable {
public:
	~PlacedObject() override = default;

	PlacedObject(const PlacedObject&) = delete;
	PlacedObject& operator=(const PlacedObject&) = delete;

	/// <summary>
	/// 名前（シーンの中で重ならない。エディタで変えられる）
	/// </summary>
	[[nodiscard]] const std::string& GetName() const { return name_; }

	/// <summary>
	/// 型の名前（登録した名前。ファイルに保存する）
	/// </summary>
	[[nodiscard]] const std::string& GetTypeName() const { return typeName_; }

	/// <summary>
	/// 位置・回転（ラジアン）・拡大
	/// </summary>
	[[nodiscard]] WorldTransform& GetTransform() { return transform_; }
	[[nodiscard]] const WorldTransform& GetTransform() const { return transform_; }
	[[nodiscard]] const Vector3& GetPosition() const { return transform_.translate; }

	/// <summary>
	/// 毎フレームの更新（シーンの UpdatePlacedObjects から呼ばれる。データだけの物は、何もしない）
	/// </summary>
	virtual void Update([[maybe_unused]] float deltaTime) {}

	/// <summary>
	/// 描く（シーンの DrawPlacedObjects から、Object3dCommon::PreDraw の後に呼ばれる。何も描かない物は、そのまま）
	/// </summary>
	virtual void Draw() {}

	/// <summary>
	/// デバッグの線（骨・当たり判定など）を出す。毎フレーム、エディタで一時停止・停止している間も呼ばれる
	/// （Update の中で出すと、止めている間は止めたときの線のままになるので、詳細パネルで切り替えたものは、ここで出す）
	/// </summary>
	virtual void DrawDebug() {}

	/// <summary>
	/// エディタで、ビューポートに枠（目印）を出すか（何も描かない物を、見つけて選べるように）
	/// </summary>
	[[nodiscard]] virtual bool ShowsMarker() const { return true; }

	/// <summary>
	/// 目印の枠の色
	/// </summary>
	[[nodiscard]] virtual Vector4 GetMarkerColor() const { return { 0.35f, 0.85f, 1.0f, 1.0f }; }

	[[nodiscard]] const char* GetInspectorTypeName() const override { return typeName_.c_str(); }

	/// <summary>
	/// 選ぶときの枠（既定は、位置を中心にした 1 x 1 x 1 の箱。拡大・回転も効く）
	/// </summary>
	[[nodiscard]] std::optional<InspectorBounds> GetInspectorBounds() const override;

protected:
	PlacedObject() = default;

	/// <summary>
	/// 作られた直後に呼ばれる（GetContext が使える。値はまだ。ファイルの値は、この後に入る）
	/// </summary>
	virtual void OnCreated() {}

	/// <summary>
	/// この型の項目（詳細パネルに出し、ファイルに保存する。Transform は基底が出すので、書かない）
	/// </summary>
	virtual void OnProperties([[maybe_unused]] InspectorFields& fields) {}

	/// <summary>
	/// 項目が変わったとき（詳細パネル・ギズモ・ファイルの読み込み・元に戻す）
	/// </summary>
	virtual void OnPropertiesChanged() {}

	[[nodiscard]] const PlaceableContext& GetContext() const { return context_; }

	void OnInspect(InspectorFields& fields) final;
	void OnInspectorChanged() final { OnPropertiesChanged(); }

private:
	friend class ScenePlacement;

	std::string name_;
	std::string typeName_;
	WorldTransform transform_ = { { 1.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } };
	PlaceableContext context_;
};

/// <summary>
/// 登録されていない型の、置いた物（型の名前を変えた・登録をやめたときなど）。
/// 値は読んだまま持ち、保存するときに、そのまま書き戻す（消えないように）。位置だけは動かせる
/// </summary>
class UnknownPlacedObject final : public PlacedObject {
public:
	void SaveOverride(JsonValue& out) const override;
	void LoadOverride(const JsonValue& in) override;
	[[nodiscard]] Vector4 GetMarkerColor() const override { return { 1.0f, 0.3f, 0.3f, 1.0f }; }

protected:
	void OnProperties(InspectorFields& fields) override;

private:
	JsonValue values_ = JsonValue::MakeObject();
};

} // namespace Engine
