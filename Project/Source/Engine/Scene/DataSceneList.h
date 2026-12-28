#pragma once
#include <string>
#include <vector>

namespace Engine {

/// <summary>
/// データだけのシーン（コードを書かずに、エディタの「新しいシーン」で作ったシーン）の一覧。
/// Resource/Data/SceneList.json に名前を並べる。中身（置いた物）は、ふつうのシーンと同じ配置のファイルに入る
/// </summary>
namespace DataSceneList {

inline constexpr const char* kFilePath = "Resource/Data/SceneList.json";

/// <summary>
/// 一覧を読む（ファイルがない・壊れているときは、空）
/// </summary>
[[nodiscard]] std::vector<std::string> Load(const std::string& path = kFilePath);

/// <summary>
/// 一覧を書く
/// </summary>
/// <returns>書けた場合は true</returns>
bool Save(const std::vector<std::string>& names, const std::string& path = kFilePath);

/// <summary>
/// シーンの名前に使えるか（ファイルの名前になるので、英数字と _ - だけ。1〜64文字）
/// </summary>
[[nodiscard]] bool IsValidName(const std::string& name);

/// <summary>
/// 一覧の中の名前を変え、そのシーンのファイル（置いた物・上書き）の名前も変える
/// </summary>
/// <param name="from">今の名前</param>
/// <param name="to">新しい名前</param>
/// <param name="error">できなかったときの理由</param>
/// <returns>できた場合は true（何も変えなかった場合は false）</returns>
bool Rename(const std::string& from, const std::string& to, std::string* error = nullptr, const std::string& path = kFilePath);

/// <summary>
/// 一覧から外し、そのシーンのファイル（置いた物・上書き）を消す（元に戻せない）
/// </summary>
/// <returns>できた場合は true</returns>
bool Remove(const std::string& name, std::string* error = nullptr, const std::string& path = kFilePath);

} // namespace DataSceneList

} // namespace Engine
