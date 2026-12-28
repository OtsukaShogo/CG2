#include "AssetCatalog.h"

#include <algorithm>
#include <cctype>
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
	if (extension == ".obj" || extension == ".gltf" || extension == ".glb" || extension == ".vrm") {
		return AssetKind::kModel;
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

} // namespace AssetCatalog

} // namespace Engine
