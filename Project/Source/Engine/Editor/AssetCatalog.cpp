#include "AssetCatalog.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <system_error>

namespace Engine {

namespace AssetCatalog {

namespace {

std::string LowerExtension(const std::filesystem::path& path) {
	std::string extension = ToPathString(path.extension());
	for (char& c : extension) {
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	return extension;
}

} // namespace

AssetKind KindOf(const std::filesystem::path& path) {
	std::error_code ec;
	if (std::filesystem::is_directory(path, ec)) {
		return AssetKind::kFolder;
	}
	const std::string extension = LowerExtension(path);
	// 「Animation」フォルダの中の .glb / .gltf は、アニメーション（Quaternius などの、動きだけのファイル）
	if (extension == ".gltf" || extension == ".glb") {
		for (const std::filesystem::path& part : path.parent_path()) {
			std::string folder = ToPathString(part);
			for (char& c : folder) {
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
			if (folder == "animation" || folder == "animations") {
				return AssetKind::kAnimation;
			}
		}
	}
	if (extension == ".obj" || extension == ".gltf" || extension == ".glb" || extension == ".vrm") {
		return AssetKind::kModel;
	}
	if (extension == ".vrma") {
		return AssetKind::kAnimation;
	}
	// 「名前.controller.json」は、アニメーションの切り替えの設定（ほかの .json より先に見る）
	if (extension == ".json") {
		std::string stem = ToPathString(path.stem());
		for (char& c : stem) {
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		}
		if (stem.size() > 11 && stem.compare(stem.size() - 11, 11, ".controller") == 0) {
			return AssetKind::kAnimationController;
		}
	}
	if (extension == ".png" || extension == ".jpg" || extension == ".jpeg" || extension == ".bmp" || extension == ".dds") {
		return AssetKind::kTexture;
	}
	if (extension == ".wav" || extension == ".mp3") {
		return AssetKind::kSound;
	}
	if (extension == ".json") {
		return AssetKind::kJson;
	}
	if (extension == ".hlsl" || extension == ".hlsli") {
		return AssetKind::kShader;
	}
	return AssetKind::kOther;
}

const char* KindName(AssetKind kind) {
	switch (kind) {
	case AssetKind::kAny: return "すべて";
	case AssetKind::kFolder: return "フォルダ";
	case AssetKind::kModel: return "モデル";
	case AssetKind::kAnimation: return "アニメーション";
	case AssetKind::kAnimationController: return "アニメーションの切り替え";
	case AssetKind::kTexture: return "画像";
	case AssetKind::kSound: return "音";
	case AssetKind::kJson: return "データ";
	case AssetKind::kShader: return "シェーダー";
	default: return "そのほか";
	}
}

const char* KindBadge(AssetKind kind) {
	switch (kind) {
	case AssetKind::kFolder: return "DIR";
	case AssetKind::kModel: return "3D";
	case AssetKind::kAnimation: return "ANIM";
	case AssetKind::kAnimationController: return "CTRL";
	case AssetKind::kTexture: return "IMG";
	case AssetKind::kSound: return "SND";
	case AssetKind::kJson: return "JSON";
	case AssetKind::kShader: return "HLSL";
	default: return "FILE";
	}
}

std::string ToPathString(const std::filesystem::path& path) {
	const std::u8string text = path.generic_u8string();
	return std::string(text.begin(), text.end());
}

std::filesystem::path ToPath(const std::string& pathString) {
	return std::filesystem::path(std::u8string(pathString.begin(), pathString.end()));
}

std::vector<std::string> List(AssetKind kind) {
	std::vector<std::string> result;
	std::error_code ec;
	const std::filesystem::path root = ToPath(kRootDirectory);
	if (!std::filesystem::is_directory(root, ec)) {
		return result;
	}
	for (auto it = std::filesystem::recursive_directory_iterator(root, std::filesystem::directory_options::skip_permission_denied, ec);
		!ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
		if (!it->is_regular_file(ec)) {
			continue;
		}
		const AssetKind fileKind = KindOf(it->path());
		if (kind == AssetKind::kAny || fileKind == kind) {
			result.push_back(ToPathString(it->path()));
		}
	}
	std::sort(result.begin(), result.end());
	return result;
}

std::string FileNameOf(const std::string& pathString) {
	const size_t slash = pathString.find_last_of("/\\");
	return slash == std::string::npos ? pathString : pathString.substr(slash + 1);
}

namespace {

	// 拡張子を除いたパス（"Resource/Model/Sora.vrm" → "Resource/Model/Sora"）
	std::string StemPath(const std::string& pathString) {
		const size_t slash = pathString.find_last_of("/\\");
		const size_t dot = pathString.find_last_of('.');
		return (dot != std::string::npos && (slash == std::string::npos || dot > slash)) ? pathString.substr(0, dot) : pathString;
	}

	constexpr const char* kCompanionSuffixes[] = { ".face.json", ".spring.json" };

} // namespace

std::vector<std::string> CompanionFilesOf(const std::string& pathString) {
	std::vector<std::string> result;
	const std::string stem = StemPath(pathString);
	std::error_code ec;
	for (const char* suffix : kCompanionSuffixes) {
		const std::string candidate = stem + suffix;
		if (candidate != pathString && std::filesystem::is_regular_file(ToPath(candidate), ec)) {
			result.push_back(candidate);
		}
	}
	return result;
}

bool MoveWithCompanions(const std::string& from, const std::string& to, std::vector<std::pair<std::string, std::string>>& moved, std::string& error) {
	std::error_code ec;
	if (from == to) {
		return true;
	}
	if (!std::filesystem::is_regular_file(ToPath(from), ec)) {
		error = "ファイルが見つかりません: " + from;
		return false;
	}
	// 動かすもの（本体と、一緒に動かす設定のファイル）と、動かした後のパス
	std::vector<std::pair<std::string, std::string>> plan = { { from, to } };
	const std::string fromStem = StemPath(from);
	const std::string toStem = StemPath(to);
	for (const std::string& companion : CompanionFilesOf(from)) {
		plan.emplace_back(companion, toStem + companion.substr(fromStem.size()));
	}
	for (const auto& [source, target] : plan) {
		if (std::filesystem::exists(ToPath(target), ec)) {
			error = "同じ名前のファイルがあります: " + target;
			return false;
		}
	}
	for (const auto& [source, target] : plan) {
		const std::filesystem::path targetPath = ToPath(target);
		if (targetPath.has_parent_path()) {
			std::filesystem::create_directories(targetPath.parent_path(), ec);
		}
		std::filesystem::rename(ToPath(source), targetPath, ec);
		if (ec) {
			error = "動かせません: " + source + "（" + ec.message() + "）";
			return false;
		}
		moved.emplace_back(source, target);
	}
	return true;
}

int ReplacePathInJsonFiles(const std::string& directory, const std::string& from, const std::string& to) {
	if (from.empty() || from == to) {
		return 0;
	}
	// "from" と "from#名前"（表情のタイムラインのアニメーションの名前）だけを書き換える（ほかの長いパスの一部は書き換えない）
	const std::string exact = "\"" + from + "\"";
	const std::string withClip = "\"" + from + "#";
	int changed = 0;
	std::error_code ec;
	for (auto it = std::filesystem::recursive_directory_iterator(ToPath(directory), std::filesystem::directory_options::skip_permission_denied, ec);
		!ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
		if (!it->is_regular_file(ec) || it->path().extension() != ".json") {
			continue;
		}
		std::string text;
		{
			std::ifstream file(it->path(), std::ios::binary);
			if (!file.is_open()) {
				continue;
			}
			std::ostringstream stream;
			stream << file.rdbuf();
			text = stream.str();
		}
		bool replaced = false;
		for (const auto& [pattern, replacement] : { std::pair{ exact, "\"" + to + "\"" }, std::pair{ withClip, "\"" + to + "#" } }) {
			for (size_t at = text.find(pattern); at != std::string::npos; at = text.find(pattern, at + replacement.size())) {
				text.replace(at, pattern.size(), replacement);
				replaced = true;
			}
		}
		if (replaced) {
			std::ofstream file(it->path(), std::ios::binary | std::ios::trunc);
			file.write(text.data(), static_cast<std::streamsize>(text.size()));
			++changed;
		}
	}
	return changed;
}

} // namespace AssetCatalog

} // namespace Engine
