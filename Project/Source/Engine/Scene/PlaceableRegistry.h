#pragma once
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

#include "PlacedObject.h"

namespace Engine {

/// <summary>
/// エディタで置ける型の一覧（Framework が1つ持つ）。型の名前は、配置のファイルに保存されるので、後から変えない
/// </summary>
class PlaceableRegistry {
public:
	struct TypeInfo {
		std::string typeName;    //!< 保存する名前（"EnemySpawn" など）
		std::string displayName; //!< エディタの「置く」メニューに出す名前（"敵の出る位置" など）
		std::function<std::unique_ptr<PlacedObject>()> create;
	};

	/// <summary>
	/// 置ける型を登録する（同じ名前をもう一度登録すると、後のものにする）
	/// </summary>
	/// <typeparam name="T">PlacedObject を継承した型（引数なしで作れること）</typeparam>
	/// <param name="typeName">保存する名前</param>
	/// <param name="displayName">メニューに出す名前（空なら typeName）</param>
	template <class T>
	void Register(const std::string& typeName, const std::string& displayName = "") {
		static_assert(std::is_base_of_v<PlacedObject, T>, "PlacedObject を継承した型を登録してください");
		Add(TypeInfo{ typeName, displayName.empty() ? typeName : displayName, []() -> std::unique_ptr<PlacedObject> { return std::make_unique<T>(); } });
	}

	/// <summary>
	/// 名前で探す（なければ nullptr）
	/// </summary>
	[[nodiscard]] const TypeInfo* Find(const std::string& typeName) const {
		for (const TypeInfo& info : types_) {
			if (info.typeName == typeName) {
				return &info;
			}
		}
		return nullptr;
	}

	/// <summary>
	/// 登録した順の一覧
	/// </summary>
	[[nodiscard]] const std::vector<TypeInfo>& GetTypes() const { return types_; }

private:
	void Add(TypeInfo info) {
		for (TypeInfo& existing : types_) {
			if (existing.typeName == info.typeName) {
				existing = std::move(info);
				return;
			}
		}
		types_.push_back(std::move(info));
	}

	std::vector<TypeInfo> types_;
};

} // namespace Engine
