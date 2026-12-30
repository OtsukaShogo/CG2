#include "ExpressionTimeline.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_map>

#include "Serialization/Json.h"

namespace Engine {

namespace {

	// UTF-8 の文字列から、ファイルのパスを作る
	std::filesystem::path ToPath(const std::string& utf8) {
		return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(utf8.data()), utf8.size()));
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

	constexpr ExpressionInterpolation kAllInterpolations[] = {
		ExpressionInterpolation::kSmooth, ExpressionInterpolation::kLinear, ExpressionInterpolation::kStep };

	// 読んだタイムライン（ファイルのパスごと）と、エディタで編集中の内容
	struct TimelineEntry {
		ExpressionTimeline file;
		bool loaded = false;
		bool editing = false;
		ExpressionTimeline edited;
		uint64_t revision = 0;
	};
	std::unordered_map<std::string, TimelineEntry>& Timelines() {
		static std::unordered_map<std::string, TimelineEntry> timelines;
		return timelines;
	}

	void LoadEntry(const std::string& timelinePath, TimelineEntry& entry) {
		entry.file = ExpressionTimeline{};
		entry.loaded = true;
		std::ifstream file(ToPath(timelinePath), std::ios::binary);
		if (!file.is_open()) {
			return; // ファイルがない: 表情は付けていない
		}
		std::ostringstream stream;
		stream << file.rdbuf();
		std::string error;
		if (!ParseExpressionTimeline(stream.str(), entry.file, error)) {
			entry.file = ExpressionTimeline{};
		}
	}

} // namespace

const char* ExpressionInterpolationKey(ExpressionInterpolation interpolation) {
	switch (interpolation) {
	case ExpressionInterpolation::kLinear: return "linear";
	case ExpressionInterpolation::kStep: return "step";
	default: return "smooth";
	}
}

const char* ExpressionInterpolationLabel(ExpressionInterpolation interpolation) {
	switch (interpolation) {
	case ExpressionInterpolation::kLinear: return "まっすぐ";
	case ExpressionInterpolation::kStep: return "パッと";
	default: return "なめらか";
	}
}

// ---- 強さの計算 ----

float ExpressionTrack::Evaluate(float time) const {
	if (keys.empty()) {
		return 0.0f;
	}
	if (time <= keys.front().time) {
		return keys.front().weight;
	}
	if (time >= keys.back().time) {
		return keys.back().weight;
	}
	// time を挟む 2 つのキー（キーは time の小さい順）
	const auto next = std::upper_bound(keys.begin(), keys.end(), time, [](float t, const ExpressionKey& key) { return t < key.time; });
	const ExpressionKey& b = *next;
	const ExpressionKey& a = *(next - 1);
	const float span = b.time - a.time;
	if (span <= 1.0e-6f || a.interpolation == ExpressionInterpolation::kStep) {
		return a.weight;
	}
	float t = (time - a.time) / span;
	if (a.interpolation == ExpressionInterpolation::kSmooth) {
		t = t * t * (3.0f - 2.0f * t);
	}
	return a.weight + (b.weight - a.weight) * t;
}

void ExpressionTrack::SortKeys() {
	std::stable_sort(keys.begin(), keys.end(), [](const ExpressionKey& a, const ExpressionKey& b) { return a.time < b.time; });
}

bool ExpressionClip::IsEmpty() const {
	for (const ExpressionTrack& track : tracks) {
		if (!track.keys.empty()) {
			return false;
		}
	}
	return true;
}

const ExpressionTrack* ExpressionClip::FindTrack(std::string_view expression) const {
	for (const ExpressionTrack& track : tracks) {
		if (track.expression == expression) {
			return &track;
		}
	}
	return nullptr;
}

ExpressionTrack* ExpressionClip::FindTrack(std::string_view expression) {
	for (ExpressionTrack& track : tracks) {
		if (track.expression == expression) {
			return &track;
		}
	}
	return nullptr;
}

ExpressionTrack& ExpressionClip::GetOrAddTrack(const std::string& expression) {
	if (ExpressionTrack* track = FindTrack(expression)) {
		return *track;
	}
	tracks.push_back({ expression, {} });
	return tracks.back();
}

bool ExpressionClip::DrivesBlink() const {
	for (const ExpressionTrack& track : tracks) {
		if (!track.keys.empty() && (track.expression == "blink" || track.expression == "blinkLeft" || track.expression == "blinkRight")) {
			return true;
		}
	}
	return false;
}

std::string ExpressionAnimationKey(const std::string& file, const std::string& clip) {
	return clip.empty() ? file : file + "#" + clip;
}

void SplitExpressionAnimationKey(const std::string& key, std::string& file, std::string& clip) {
	const size_t hash = key.find_last_of('#');
	if (hash == std::string::npos) {
		file = key;
		clip.clear();
		return;
	}
	file = key.substr(0, hash);
	clip = key.substr(hash + 1);
}

const ExpressionClip* ExpressionTimeline::Find(const std::string& animationKey) const {
	const auto found = animations.find(animationKey);
	return found != animations.end() && !found->second.IsEmpty() ? &found->second : nullptr;
}

void ExpressionTimeline::RemoveEmpty() {
	for (auto it = animations.begin(); it != animations.end();) {
		std::vector<ExpressionTrack>& tracks = it->second.tracks;
		tracks.erase(std::remove_if(tracks.begin(), tracks.end(), [](const ExpressionTrack& track) { return track.keys.empty(); }), tracks.end());
		it = tracks.empty() ? animations.erase(it) : std::next(it);
	}
}

// ---- ファイル ----

std::string ExpressionTimelinePathFor(const std::string& modelPath) {
	const size_t slash = modelPath.find_last_of("/\\");
	const size_t dot = modelPath.find_last_of('.');
	const std::string stem = (dot != std::string::npos && (slash == std::string::npos || dot > slash)) ? modelPath.substr(0, dot) : modelPath;
	return stem + ".face.json";
}

bool ParseExpressionTimeline(std::string_view json, ExpressionTimeline& out, std::string& error) {
	out = ExpressionTimeline{};
	JsonParseResult parsed = ParseJson(json);
	if (!parsed.ok || !parsed.value.IsObject()) {
		error = "表情のタイムラインの JSON を読めません" + (parsed.error.empty() ? std::string() : ": " + parsed.error);
		return false;
	}
	const JsonValue* animations = parsed.value.Find("animations");
	if (animations == nullptr || !animations->IsObject()) {
		return true; // 何も付けていない
	}
	for (size_t i = 0; i < animations->Size(); ++i) {
		const JsonValue& item = animations->ValueAt(i);
		const JsonValue* keys = item.IsObject() ? item.Find("keys") : nullptr;
		if (keys == nullptr || !keys->IsArray()) {
			continue;
		}
		ExpressionClip clip;
		for (size_t k = 0; k < keys->Size(); ++k) {
			const JsonValue& entry = keys->At(k);
			const JsonValue* expression = entry.IsObject() ? entry.Find("expression") : nullptr;
			if (expression == nullptr || !expression->IsString() || expression->AsString().empty()) {
				continue; // 表情の名前がないキーは使わない
			}
			ExpressionKey key;
			if (const JsonValue* time = entry.Find("time"); time != nullptr && time->IsNumber()) {
				key.time = (std::max)(0.0f, static_cast<float>(time->AsNumber(0.0)));
			}
			if (const JsonValue* weight = entry.Find("weight"); weight != nullptr && weight->IsNumber()) {
				key.weight = std::clamp(static_cast<float>(weight->AsNumber(1.0)), 0.0f, 1.0f);
			}
			if (const JsonValue* interp = entry.Find("interp"); interp != nullptr && interp->IsString()) {
				for (ExpressionInterpolation candidate : kAllInterpolations) {
					if (interp->AsString() == ExpressionInterpolationKey(candidate)) {
						key.interpolation = candidate;
					}
				}
			}
			clip.GetOrAddTrack(expression->AsString()).keys.push_back(key);
		}
		for (ExpressionTrack& track : clip.tracks) {
			track.SortKeys();
		}
		if (!clip.IsEmpty()) {
			out.animations[animations->KeyAt(i)] = std::move(clip);
		}
	}
	return true;
}

std::string WriteExpressionTimeline(const ExpressionTimeline& timeline) {
	JsonValue root = JsonValue::MakeObject();
	JsonValue animations = JsonValue::MakeObject();
	for (const auto& [name, clip] : timeline.animations) {
		// キーは、時間の順（同じ時間なら、表情の順）に 1 列に並べる
		struct Flat {
			float time;
			size_t track;
			const ExpressionKey* key;
		};
		std::vector<Flat> flat;
		for (size_t t = 0; t < clip.tracks.size(); ++t) {
			for (const ExpressionKey& key : clip.tracks[t].keys) {
				flat.push_back({ key.time, t, &key });
			}
		}
		if (flat.empty()) {
			continue;
		}
		std::stable_sort(flat.begin(), flat.end(), [](const Flat& a, const Flat& b) { return a.time < b.time; });
		JsonValue keys = JsonValue::MakeArray();
		for (const Flat& entry : flat) {
			JsonValue key = JsonValue::MakeObject();
			key.Set("time", ToJsonNumber(entry.key->time));
			key.Set("expression", clip.tracks[entry.track].expression);
			key.Set("weight", ToJsonNumber(entry.key->weight));
			if (entry.key->interpolation != ExpressionInterpolation::kSmooth) {
				key.Set("interp", ExpressionInterpolationKey(entry.key->interpolation));
			}
			keys.PushBack(std::move(key));
		}
		JsonValue item = JsonValue::MakeObject();
		item.Set("keys", std::move(keys));
		animations.Set(name, std::move(item));
	}
	root.Set("animations", std::move(animations));
	return WriteJson(root, 2) + "\n";
}

bool SaveExpressionTimeline(const std::string& timelinePath, const ExpressionTimeline& timeline, std::string& error) {
	const std::filesystem::path path = ToPath(timelinePath);
	std::error_code ec;
	ExpressionTimeline cleaned = timeline;
	cleaned.RemoveEmpty();
	if (cleaned.animations.empty()) {
		// キーが 1 つもない: ファイルは置かない（前に保存したものがあれば消す）
		std::filesystem::remove(path, ec);
	} else {
		if (path.has_parent_path()) {
			std::filesystem::create_directories(path.parent_path(), ec);
		}
		const std::string text = WriteExpressionTimeline(cleaned);
		std::ofstream file(path, std::ios::binary | std::ios::trunc);
		if (!file.is_open()) {
			error = "ファイルに書けません: " + timelinePath;
			return false;
		}
		file.write(text.data(), static_cast<std::streamsize>(text.size()));
		if (!file) {
			error = "ファイルに書けません: " + timelinePath;
			return false;
		}
	}
	TimelineEntry& entry = Timelines()[timelinePath];
	entry.file = cleaned;
	entry.loaded = true;
	++entry.revision;
	return true;
}

const ExpressionTimeline& GetExpressionTimeline(const std::string& modelPath) {
	const std::string timelinePath = ExpressionTimelinePathFor(modelPath);
	TimelineEntry& entry = Timelines()[timelinePath];
	if (entry.editing) {
		return entry.edited;
	}
	if (!entry.loaded) {
		LoadEntry(timelinePath, entry);
	}
	return entry.file;
}

void SetEditingExpressionTimeline(const std::string& modelPath, const ExpressionTimeline& timeline) {
	TimelineEntry& entry = Timelines()[ExpressionTimelinePathFor(modelPath)];
	entry.editing = true;
	entry.edited = timeline;
}

void ClearEditingExpressionTimeline(const std::string& modelPath) {
	auto& timelines = Timelines();
	if (const auto found = timelines.find(ExpressionTimelinePathFor(modelPath)); found != timelines.end()) {
		found->second.editing = false;
	}
}

void NotifyExpressionTimelineChanged(const std::string& timelinePath) {
	TimelineEntry& entry = Timelines()[timelinePath];
	entry.loaded = false; // 次に使うときに読み直す
	++entry.revision;
}

uint64_t GetExpressionTimelineRevision(const std::string& timelinePath) {
	const auto& timelines = Timelines();
	const auto found = timelines.find(timelinePath);
	return found != timelines.end() ? found->second.revision : 0;
}

} // namespace Engine
