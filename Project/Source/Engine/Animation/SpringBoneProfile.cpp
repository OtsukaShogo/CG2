#include "SpringBoneProfile.h"

#include <cctype>
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_map>

#include "Serialization/Json.h"

namespace Engine {

namespace {

	constexpr SpringCategory kAllCategories[kSpringCategoryCount] = { SpringCategory::kHair, SpringCategory::kBust, SpringCategory::kClothes };

	// UTF-8 の文字列から、ファイルのパスを作る
	std::filesystem::path ToPath(const std::string& utf8) {
		return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(utf8.data()), utf8.size()));
	}

	// 小文字にした文字列に、word（小文字）が入っているか
	bool ContainsLower(std::string_view text, std::string_view word) {
		std::string lower(text);
		for (char& c : lower) {
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		}
		return lower.find(word) != std::string::npos;
	}

	// float を、書いたときに短くなる数にする（0.3f を 0.30000001192... ではなく 0.3 に）
	JsonValue ToJsonNumber(float value) {
		char buffer[32];
		const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
		if (result.ec != std::errc()) {
			return JsonValue(static_cast<double>(value));
		}
		return JsonValue(std::strtod(std::string(buffer, result.ptr).c_str(), nullptr));
	}

	bool CategoryFromKey(std::string_view key, SpringCategory& out) {
		for (SpringCategory category : kAllCategories) {
			if (key == SpringCategoryKey(category)) {
				out = category;
				return true;
			}
		}
		return false;
	}

	void ReadSettings(const JsonValue& object, SpringGroupSettings& out) {
		if (const JsonValue* value = object.Find("enabled"); value != nullptr && value->IsBool()) {
			out.enabled = value->AsBool();
		}
		auto readFloat = [&](const char* key, float& target) {
			if (const JsonValue* value = object.Find(key); value != nullptr && value->IsNumber()) {
				target = static_cast<float>(value->AsNumber(target));
			}
		};
		readFloat("stiffness", out.stiffness);
		readFloat("gravity", out.gravity);
		readFloat("drag", out.drag);
		readFloat("hitRadius", out.hitRadius);
	}

	void WriteSettings(const SpringGroupSettings& settings, JsonValue& out) {
		out.Set("enabled", settings.enabled);
		out.Set("stiffness", ToJsonNumber(settings.stiffness));
		out.Set("gravity", ToJsonNumber(settings.gravity));
		out.Set("drag", ToJsonNumber(settings.drag));
		out.Set("hitRadius", ToJsonNumber(settings.hitRadius));
	}

	// 読んだ設定（設定のファイルのパスごと）と、エディタで編集中の内容
	struct ProfileEntry {
		SpringBoneProfile file;
		bool loaded = false;
		bool editing = false;
		SpringBoneProfile edited;
		uint64_t revision = 0;
	};
	std::unordered_map<std::string, ProfileEntry>& Profiles() {
		static std::unordered_map<std::string, ProfileEntry> profiles;
		return profiles;
	}

	void LoadEntry(const std::string& profilePath, ProfileEntry& entry) {
		entry.file = SpringBoneProfile{};
		entry.loaded = true;
		std::ifstream file(ToPath(profilePath), std::ios::binary);
		if (!file.is_open()) {
			return; // ファイルがない: すべて 1
		}
		std::ostringstream stream;
		stream << file.rdbuf();
		std::string error;
		if (!ParseSpringBoneProfile(stream.str(), entry.file, error)) {
			entry.file = SpringBoneProfile{};
		}
	}

} // namespace

const char* SpringCategoryLabel(SpringCategory category) {
	switch (category) {
	case SpringCategory::kHair: return "髪";
	case SpringCategory::kBust: return "胸";
	case SpringCategory::kClothes: return "服";
	}
	return "服";
}

const char* SpringCategoryKey(SpringCategory category) {
	switch (category) {
	case SpringCategory::kHair: return "hair";
	case SpringCategory::kBust: return "bust";
	case SpringCategory::kClothes: return "clothes";
	}
	return "clothes";
}

SpringCategory ClassifySpringChain(std::string_view name) {
	if (ContainsLower(name, "hair")) {
		return SpringCategory::kHair;
	}
	if (ContainsLower(name, "bust")) {
		return SpringCategory::kBust;
	}
	return SpringCategory::kClothes;
}

SpringCategory SpringBoneProfile::CategoryOf(const std::string& chainName) const {
	const auto found = categoryOverrides.find(chainName);
	return found != categoryOverrides.end() ? found->second : ClassifySpringChain(chainName);
}

SpringGroupSettings SpringBoneProfile::Resolve(const std::string& chainName) const {
	SpringGroupSettings settings = categories[static_cast<size_t>(CategoryOf(chainName))];
	if (const auto found = groups.find(chainName); found != groups.end()) {
		settings = settings.Combine(found->second);
	}
	return settings;
}

std::string SpringProfilePathFor(const std::string& modelPath) {
	const size_t slash = modelPath.find_last_of("/\\");
	const size_t dot = modelPath.find_last_of('.');
	const std::string stem = (dot != std::string::npos && (slash == std::string::npos || dot > slash)) ? modelPath.substr(0, dot) : modelPath;
	return stem + ".spring.json";
}

bool ParseSpringBoneProfile(std::string_view json, SpringBoneProfile& out, std::string& error) {
	out = SpringBoneProfile{};
	JsonParseResult parsed = ParseJson(json);
	if (!parsed.ok || !parsed.value.IsObject()) {
		error = "揺れものの設定の JSON を読めません" + (parsed.error.empty() ? std::string() : ": " + parsed.error);
		return false;
	}
	if (const JsonValue* categories = parsed.value.Find("categories"); categories != nullptr && categories->IsObject()) {
		for (SpringCategory category : kAllCategories) {
			if (const JsonValue* item = categories->Find(SpringCategoryKey(category)); item != nullptr && item->IsObject()) {
				ReadSettings(*item, out.categories[static_cast<size_t>(category)]);
			}
		}
	}
	if (const JsonValue* groups = parsed.value.Find("groups"); groups != nullptr && groups->IsObject()) {
		for (size_t i = 0; i < groups->Size(); ++i) {
			const std::string& name = groups->KeyAt(i);
			const JsonValue& item = groups->ValueAt(i);
			if (!item.IsObject()) {
				continue;
			}
			SpringCategory category = SpringCategory::kClothes;
			if (const JsonValue* key = item.Find("category"); key != nullptr && key->IsString() && CategoryFromKey(key->AsString(), category) &&
				category != ClassifySpringChain(name)) {
				out.categoryOverrides[name] = category;
			}
			SpringGroupSettings settings;
			ReadSettings(item, settings);
			if (!settings.IsDefault()) {
				out.groups[name] = settings;
			}
		}
	}
	return true;
}

std::string WriteSpringBoneProfile(const SpringBoneProfile& profile) {
	JsonValue root = JsonValue::MakeObject();
	JsonValue categories = JsonValue::MakeObject();
	for (SpringCategory category : kAllCategories) {
		JsonValue item = JsonValue::MakeObject();
		WriteSettings(profile.categories[static_cast<size_t>(category)], item);
		categories.Set(SpringCategoryKey(category), std::move(item));
	}
	root.Set("categories", std::move(categories));
	// 名前ごと: 分類を選び直したもの・倍率を変えたものだけ
	std::map<std::string, JsonValue> groups;
	for (const auto& [name, category] : profile.categoryOverrides) {
		JsonValue& item = groups[name];
		if (!item.IsObject()) {
			item = JsonValue::MakeObject();
		}
		item.Set("category", SpringCategoryKey(category));
	}
	for (const auto& [name, settings] : profile.groups) {
		if (settings.IsDefault()) {
			continue;
		}
		JsonValue& item = groups[name];
		if (!item.IsObject()) {
			item = JsonValue::MakeObject();
		}
		WriteSettings(settings, item);
	}
	JsonValue groupObject = JsonValue::MakeObject();
	for (auto& [name, item] : groups) {
		groupObject.Set(name, std::move(item));
	}
	root.Set("groups", std::move(groupObject));
	return WriteJson(root, 2) + "\n";
}

bool SaveSpringBoneProfile(const std::string& profilePath, const SpringBoneProfile& profile, std::string& error) {
	const std::filesystem::path path = ToPath(profilePath);
	std::error_code ec;
	if (path.has_parent_path()) {
		std::filesystem::create_directories(path.parent_path(), ec);
	}
	const std::string text = WriteSpringBoneProfile(profile);
	{
		std::ofstream file(path, std::ios::binary | std::ios::trunc);
		if (!file.is_open()) {
			error = "ファイルに書けません: " + profilePath;
			return false;
		}
		file.write(text.data(), static_cast<std::streamsize>(text.size()));
		if (!file) {
			error = "ファイルに書けません: " + profilePath;
			return false;
		}
	}
	ProfileEntry& entry = Profiles()[profilePath];
	entry.file = profile;
	entry.loaded = true;
	++entry.revision;
	return true;
}

const SpringBoneProfile& GetSpringBoneProfile(const std::string& modelPath) {
	const std::string profilePath = SpringProfilePathFor(modelPath);
	ProfileEntry& entry = Profiles()[profilePath];
	if (entry.editing) {
		return entry.edited;
	}
	if (!entry.loaded) {
		LoadEntry(profilePath, entry);
	}
	return entry.file;
}

void SetEditingSpringBoneProfile(const std::string& modelPath, const SpringBoneProfile& profile) {
	ProfileEntry& entry = Profiles()[SpringProfilePathFor(modelPath)];
	entry.editing = true;
	entry.edited = profile;
}

void ClearEditingSpringBoneProfile(const std::string& modelPath) {
	auto& profiles = Profiles();
	if (const auto found = profiles.find(SpringProfilePathFor(modelPath)); found != profiles.end()) {
		found->second.editing = false;
	}
}

void NotifySpringBoneProfileChanged(const std::string& profilePath) {
	ProfileEntry& entry = Profiles()[profilePath];
	entry.loaded = false; // 次に使うときに読み直す
	++entry.revision;
}

uint64_t GetSpringBoneProfileRevision(const std::string& profilePath) {
	const auto& profiles = Profiles();
	const auto found = profiles.find(profilePath);
	return found != profiles.end() ? found->second.revision : 0;
}

} // namespace Engine
