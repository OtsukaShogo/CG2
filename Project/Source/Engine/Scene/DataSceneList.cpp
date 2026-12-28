#include "DataSceneList.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

#include "Serialization/Json.h"
#include "ScenePlacement.h"
#include "Editor/Outliner.h"

#include <algorithm>

namespace Engine {

namespace DataSceneList {

std::vector<std::string> Load(const std::string& path) {
	std::vector<std::string> names;
	std::ifstream file(std::filesystem::path(path), std::ios::binary);
	if (!file) {
		return names;
	}
	std::stringstream buffer;
	buffer << file.rdbuf();
	const JsonParseResult parsed = ParseJson(buffer.str());
	const JsonValue* scenes = parsed.ok ? parsed.value.Find("scenes") : nullptr;
	if (scenes == nullptr || !scenes->IsArray()) {
		return names;
	}
	for (size_t i = 0; i < scenes->Size(); ++i) {
		const std::string name = scenes->At(i).AsString();
		if (IsValidName(name)) {
			names.push_back(name);
		}
	}
	return names;
}

bool Save(const std::vector<std::string>& names, const std::string& path) {
	JsonValue scenes = JsonValue::MakeArray();
	for (const std::string& name : names) {
		scenes.PushBack(JsonValue(name));
	}
	JsonValue root = JsonValue::MakeObject();
	root.Set("version", JsonValue(1));
	root.Set("scenes", std::move(scenes));
	const std::string text = WriteJson(root) + "\n";

	std::error_code ec;
	const std::filesystem::path filePath(path);
	if (filePath.has_parent_path()) {
		std::filesystem::create_directories(filePath.parent_path(), ec);
	}
	std::ofstream file(filePath, std::ios::binary | std::ios::trunc);
	if (file) {
		file.write(text.data(), static_cast<std::streamsize>(text.size()));
	}
	return static_cast<bool>(file);
}

namespace {

bool Fail(std::string* error, const std::string& message) {
	if (error != nullptr) {
		*error = message;
	}
	return false;
}

// シーンのファイル（置いた物・上書き）
std::vector<std::string> FilesOf(const std::string& name) {
	return { ScenePlacement::GetFilePath(name), Outliner::GetOverrideFilePath(name) };
}

} // namespace

bool Rename(const std::string& from, const std::string& to, std::string* error, const std::string& path) {
	if (!IsValidName(to)) {
		return Fail(error, "名前には、英数字と _ - だけを使えます（1〜64文字）");
	}
	std::vector<std::string> names = Load(path);
	auto found = std::find(names.begin(), names.end(), from);
	if (found == names.end()) {
		return Fail(error, "データのシーンの一覧にありません: " + from);
	}
	if (std::find(names.begin(), names.end(), to) != names.end()) {
		return Fail(error, "同じ名前のシーンがあります: " + to);
	}
	// 先に、新しい名前のファイルがないことを確かめる（途中まで変えて、止まらないように）
	const std::vector<std::string> sources = FilesOf(from);
	const std::vector<std::string> targets = FilesOf(to);
	std::error_code ec;
	for (const std::string& target : targets) {
		if (std::filesystem::exists(std::filesystem::path(target), ec)) {
			return Fail(error, "新しい名前のファイルが、すでにあります: " + target);
		}
	}
	for (size_t i = 0; i < sources.size(); ++i) {
		if (std::filesystem::exists(std::filesystem::path(sources[i]), ec)) {
			std::filesystem::rename(std::filesystem::path(sources[i]), std::filesystem::path(targets[i]), ec);
			if (ec) {
				return Fail(error, "ファイルの名前を変えられませんでした: " + sources[i]);
			}
		}
	}
	*found = to;
	if (!Save(names, path)) {
		return Fail(error, "シーンの一覧を保存できませんでした: " + path);
	}
	return true;
}

bool Remove(const std::string& name, std::string* error, const std::string& path) {
	std::vector<std::string> names = Load(path);
	auto found = std::find(names.begin(), names.end(), name);
	if (found == names.end()) {
		return Fail(error, "データのシーンの一覧にありません: " + name);
	}
	names.erase(found);
	if (!Save(names, path)) {
		return Fail(error, "シーンの一覧を保存できませんでした: " + path);
	}
	std::error_code ec;
	for (const std::string& file : FilesOf(name)) {
		std::filesystem::remove(std::filesystem::path(file), ec);
	}
	return true;
}

bool IsValidName(const std::string& name) {
	if (name.empty() || name.size() > 64) {
		return false;
	}
	for (const char c : name) {
		const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
		if (!ok) {
			return false;
		}
	}
	return true;
}

} // namespace DataSceneList

} // namespace Engine
