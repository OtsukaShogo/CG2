#pragma once
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Engine {

class ScenePlacement;

/// <summary>
/// 保存せずに出たシーンの配置（エディタで置いた物）を預かるクラス。また入ったときに、保存していない状態で戻すために使う。
/// Framework が1つ持ち、SceneManager（預ける・戻す）、DataSceneManager（名前を変える・消す）、エディタ（表示・捨てる）で共有する
/// </summary>
class UnsavedPlacements {
public:
	UnsavedPlacements() = default;
	~UnsavedPlacements() = default;

	UnsavedPlacements(const UnsavedPlacements&) = delete;
	UnsavedPlacements& operator=(const UnsavedPlacements&) = delete;

	/// <summary>
	/// シーンを終えるときに呼ぶ。保存していない変更があれば預かる（DiscardAll の後、最初の1回は、預からずに捨てる）
	/// </summary>
	void StoreOnSceneEnd(const std::string& sceneName, const ScenePlacement& placement);

	/// <summary>
	/// 預かった内容を取り出す（取り出すと、なくなる。預かっていなければ空）
	/// </summary>
	[[nodiscard]] std::optional<std::string> Take(const std::string& sceneName);

	/// <summary>
	/// シーンの名前が変わったとき・消えたときに、合わせる
	/// </summary>
	void Rename(const std::string& from, const std::string& to);
	void Remove(const std::string& sceneName);

	/// <summary>
	/// すべて捨てる。今のシーンの分は、次にシーンを終えるとき（エディタの停止など）に捨てる
	/// </summary>
	void DiscardAll();

	/// <summary>
	/// 預かっているシーンの名前（今のシーンは含まない。シーンに入るときに取り出すため）
	/// </summary>
	[[nodiscard]] std::vector<std::string> GetSceneNames() const;
	[[nodiscard]] bool IsEmpty() const { return texts_.empty(); }

private:
	std::vector<std::pair<std::string, std::string>> texts_; // シーンの名前と、内容（預かった順）
	bool discardOnSceneEnd_ = false;                         // 次にシーンを終えるとき、預からずに捨てる
};

} // namespace Engine
