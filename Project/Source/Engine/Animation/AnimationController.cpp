#include "AnimationController.h"

#include <charconv>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_map>

#include "Animation/Animator.h"
#include "Serialization/Json.h"

namespace Engine {

namespace {

	std::string GetString(const JsonValue& object, std::string_view key, const std::string& fallback = std::string()) {
		const JsonValue* value = object.Find(key);
		return (value != nullptr && value->IsString()) ? value->AsString() : fallback;
	}

	float GetFloat(const JsonValue& object, std::string_view key, float fallback) {
		const JsonValue* value = object.Find(key);
		return (value != nullptr && value->IsNumber()) ? static_cast<float>(value->AsNumber()) : fallback;
	}

	bool GetBool(const JsonValue& object, std::string_view key, bool fallback) {
		const JsonValue* value = object.Find(key);
		return (value != nullptr && value->IsBool()) ? value->AsBool() : fallback;
	}

	const JsonValue* GetArray(const JsonValue& object, std::string_view key) {
		const JsonValue* value = object.Find(key);
		return (value != nullptr && value->IsArray()) ? value : nullptr;
	}

	bool ParseOp(const std::string& text, AnimationConditionOp& op) {
		if (text == ">") { op = AnimationConditionOp::kGreater; return true; }
		if (text == "<") { op = AnimationConditionOp::kLess; return true; }
		if (text == ">=") { op = AnimationConditionOp::kGreaterEqual; return true; }
		if (text == "<=") { op = AnimationConditionOp::kLessEqual; return true; }
		if (text == "==") { op = AnimationConditionOp::kEqual; return true; }
		if (text == "!=") { op = AnimationConditionOp::kNotEqual; return true; }
		return false;
	}

	const char* OpText(AnimationConditionOp op) {
		switch (op) {
		case AnimationConditionOp::kGreater: return ">";
		case AnimationConditionOp::kLess: return "<";
		case AnimationConditionOp::kGreaterEqual: return ">=";
		case AnimationConditionOp::kLessEqual: return "<=";
		case AnimationConditionOp::kEqual: return "==";
		case AnimationConditionOp::kNotEqual: return "!=";
		default: return nullptr;
		}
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

	// ファイルが書き換わった回数（パスごと）
	std::unordered_map<std::string, uint64_t>& ControllerRevisions() {
		static std::unordered_map<std::string, uint64_t> revisions;
		return revisions;
	}

	// UTF-8 の文字列から、ファイルのパスを作る
	std::filesystem::path ToPath(const std::string& utf8) {
		return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(utf8.data()), utf8.size()));
	}

} // namespace

const AnimationStateDefinition* AnimationControllerDefinition::FindState(const std::string& name) const {
	for (const AnimationStateDefinition& state : states) {
		if (state.name == name) {
			return &state;
		}
	}
	return nullptr;
}

const AnimationParameter* AnimationControllerDefinition::FindParameter(const std::string& name) const {
	for (const AnimationParameter& parameter : parameters) {
		if (parameter.name == name) {
			return &parameter;
		}
	}
	return nullptr;
}

bool ReadAnimationController(std::string_view json, AnimationControllerDefinition& out, std::string& error, std::vector<std::string>* issues) {
	out = AnimationControllerDefinition{};
	JsonParseResult parsed = ParseJson(json);
	if (!parsed.ok || !parsed.value.IsObject()) {
		error = "コントローラーの JSON を読めません" + (parsed.error.empty() ? std::string() : ": " + parsed.error);
		return false;
	}
	const JsonValue& root = parsed.value;
	auto addIssue = [issues](std::string text) {
		if (issues != nullptr) {
			issues->push_back(std::move(text));
		}
	};

	// 状態
	if (const JsonValue* states = GetArray(root, "states")) {
		for (size_t i = 0; i < states->Size(); ++i) {
			const JsonValue& item = states->At(i);
			if (!item.IsObject()) {
				continue;
			}
			AnimationStateDefinition state;
			state.name = GetString(item, "name");
			state.file = GetString(item, "file");
			state.clip = GetString(item, "clip");
			state.loop = GetBool(item, "loop", true);
			state.speed = GetFloat(item, "speed", 1.0f);
			if (const JsonValue* events = GetArray(item, "events")) {
				for (size_t e = 0; e < events->Size(); ++e) {
					const JsonValue& event = events->At(e);
					if (event.IsObject()) {
						state.events.push_back({ GetFloat(event, "time", 0.0f), GetString(event, "name") });
					}
				}
			}
			// 値で混ぜる: "blend": { "parameter": "Speed", "clips": [ { "file", "clip", "threshold" } ] }
			if (const JsonValue* blend = item.Find("blend"); blend != nullptr && blend->IsObject()) {
				state.blendParameter = GetString(*blend, "parameter");
				if (const JsonValue* clips = GetArray(*blend, "clips")) {
					for (size_t c = 0; c < clips->Size(); ++c) {
						const JsonValue& entry = clips->At(c);
						if (entry.IsObject()) {
							state.blendClips.push_back({ GetString(entry, "file"), GetString(entry, "clip"), GetFloat(entry, "threshold", 0.0f) });
						}
					}
				}
				if (state.blendParameter.empty()) {
					addIssue("状態 \"" + state.name + "\" の blend に parameter がありません（1 つだけのアニメーションとして扱います）");
				}
			}
			out.states.push_back(std::move(state));
		}
	}
	out.start = GetString(root, "start", out.states.empty() ? std::string() : out.states.front().name);

	// 値
	if (const JsonValue* parameters = GetArray(root, "parameters")) {
		for (size_t i = 0; i < parameters->Size(); ++i) {
			const JsonValue& item = parameters->At(i);
			if (!item.IsObject()) {
				continue;
			}
			AnimationParameter parameter;
			parameter.name = GetString(item, "name");
			const std::string type = GetString(item, "type", "trigger");
			if (type == "bool") {
				parameter.type = AnimationParameterType::kBool;
				parameter.value = GetBool(item, "value", false) ? 1.0f : 0.0f;
			} else if (type == "float") {
				parameter.type = AnimationParameterType::kFloat;
				parameter.value = GetFloat(item, "value", 0.0f);
			} else {
				parameter.type = AnimationParameterType::kTrigger;
				if (type != "trigger") {
					addIssue("値 \"" + parameter.name + "\" の type \"" + type + "\" はわかりません（trigger / bool / float）");
				}
			}
			out.parameters.push_back(std::move(parameter));
		}
	}

	// 切り替え
	if (const JsonValue* transitions = GetArray(root, "transitions")) {
		for (size_t i = 0; i < transitions->Size(); ++i) {
			const JsonValue& item = transitions->At(i);
			if (!item.IsObject()) {
				continue;
			}
			AnimationTransition transition;
			transition.from = GetString(item, "from", kAnyState);
			transition.to = GetString(item, "to");
			transition.fade = GetFloat(item, "fade", 0.2f);
			transition.exitTime = GetFloat(item, "exitTime", -1.0f);
			if (const JsonValue* conditions = GetArray(item, "conditions")) {
				for (size_t c = 0; c < conditions->Size(); ++c) {
					const JsonValue& entry = conditions->At(c);
					if (!entry.IsObject()) {
						continue;
					}
					AnimationCondition condition;
					condition.parameter = GetString(entry, "param");
					const std::string op = GetString(entry, "op");
					if (!op.empty()) {
						if (!ParseOp(op, condition.op)) {
							addIssue("切り替え（" + transition.from + " → " + transition.to + "）の条件の op \"" + op + "\" はわかりません（> < >= <= == !=）");
						}
						condition.value = GetFloat(entry, "value", 0.0f);
					} else if (const JsonValue* value = entry.Find("value"); value != nullptr && value->IsBool() && !value->AsBool()) {
						condition.op = AnimationConditionOp::kIsFalse;
					}
					transition.conditions.push_back(std::move(condition));
				}
			}
			out.transitions.push_back(std::move(transition));
		}
	}

	// キー
	if (const JsonValue* keys = GetArray(root, "keys")) {
		for (size_t i = 0; i < keys->Size(); ++i) {
			const JsonValue& item = keys->At(i);
			if (item.IsObject()) {
				out.keys.push_back({ GetString(item, "key"), GetString(item, "trigger"), GetFloat(item, "value", 1.0f) });
			}
		}
	}
	return true;
}

std::vector<std::string> ValidateAnimationController(const AnimationControllerDefinition& definition) {
	std::vector<std::string> issues;
	// 状態
	if (definition.states.empty()) {
		issues.push_back("状態（states）がありません");
	}
	for (size_t i = 0; i < definition.states.size(); ++i) {
		const AnimationStateDefinition& state = definition.states[i];
		if (state.name.empty()) {
			issues.push_back("名前のない状態があります（状態の " + std::to_string(i + 1) + " つめ）");
			continue;
		}
		if (state.name == kAnyState) {
			issues.push_back("状態の名前に \"Any\" は使えません（「どの状態からでも」の意味になるため）");
		}
		for (size_t j = 0; j < i; ++j) {
			if (definition.states[j].name == state.name) {
				issues.push_back("状態 \"" + state.name + "\" が 2 つあります");
				break;
			}
		}
		for (const AnimationEvent& event : state.events) {
			if (event.name.empty()) {
				issues.push_back("状態 \"" + state.name + "\" に、名前のないイベントがあります");
				break;
			}
		}
		if (state.IsBlend()) {
			const AnimationParameter* parameter = definition.FindParameter(state.blendParameter);
			if (parameter == nullptr) {
				issues.push_back("状態 \"" + state.name + "\" の混ぜる値 \"" + state.blendParameter + "\" がありません");
			} else if (parameter->type != AnimationParameterType::kFloat) {
				issues.push_back("状態 \"" + state.name + "\" の混ぜる値 \"" + state.blendParameter + "\" は、数（float）にしてください");
			}
			if (state.blendClips.empty()) {
				issues.push_back("状態 \"" + state.name + "\" に、混ぜるアニメーションがありません");
			}
		}
	}
	if (!definition.states.empty() && definition.FindState(definition.start) == nullptr) {
		issues.push_back("最初の状態 \"" + definition.start + "\" がありません");
	}

	// 値
	for (size_t i = 0; i < definition.parameters.size(); ++i) {
		const AnimationParameter& parameter = definition.parameters[i];
		if (parameter.name.empty()) {
			issues.push_back("名前のない値があります（値の " + std::to_string(i + 1) + " つめ）");
			continue;
		}
		for (size_t j = 0; j < i; ++j) {
			if (definition.parameters[j].name == parameter.name) {
				issues.push_back("値 \"" + parameter.name + "\" が 2 つあります");
				break;
			}
		}
	}

	// 切り替え
	for (const AnimationTransition& transition : definition.transitions) {
		const std::string label = "切り替え（" + transition.from + " → " + transition.to + "）";
		if (definition.FindState(transition.to) == nullptr) {
			issues.push_back(label + " の行き先の状態がありません");
		}
		if (transition.from != kAnyState && definition.FindState(transition.from) == nullptr) {
			issues.push_back(label + " の元の状態がありません");
		}
		for (const AnimationCondition& condition : transition.conditions) {
			if (definition.FindParameter(condition.parameter) == nullptr) {
				issues.push_back(label + " の条件の値 \"" + condition.parameter + "\" が、値の一覧にありません");
			}
		}
		if (transition.conditions.empty() && transition.exitTime < 0.0f) {
			issues.push_back(label + " に、条件も exitTime もありません（すぐに切り替わり続けてしまいます）");
		}
	}

	// キー
	for (size_t i = 0; i < definition.keys.size(); ++i) {
		const AnimationKeyBinding& binding = definition.keys[i];
		if (binding.key.empty()) {
			issues.push_back("キーの割り当ての " + std::to_string(i + 1) + " つめに、キーがありません");
		}
		const AnimationParameter* parameter = definition.FindParameter(binding.trigger);
		if (parameter == nullptr) {
			issues.push_back("キー " + binding.key + " で変える値 \"" + binding.trigger + "\" が、値の一覧にありません");
		}
	}
	return issues;
}

bool ParseAnimationController(std::string_view json, AnimationControllerDefinition& out, std::string& error) {
	std::vector<std::string> issues;
	if (!ReadAnimationController(json, out, error, &issues)) {
		return false;
	}
	std::vector<std::string> invalid = ValidateAnimationController(out);
	issues.insert(issues.end(), invalid.begin(), invalid.end());
	if (!issues.empty()) {
		error = issues.front();
		if (issues.size() > 1) {
			error += "（ほかに " + std::to_string(issues.size() - 1) + " つ）";
		}
		return false;
	}
	return true;
}

std::string WriteAnimationController(const AnimationControllerDefinition& definition) {
	// 1つのもの（状態・値・切り替え・キー）を 1行に
	auto writeList = [](std::string& out, const char* name, const std::vector<JsonValue>& items, bool last) {
		out += std::string("\t\"") + name + "\": [";
		for (size_t i = 0; i < items.size(); ++i) {
			out += i == 0 ? "\n\t\t" : ",\n\t\t";
			out += WriteJson(items[i], 0);
		}
		out += items.empty() ? "]" : "\n\t]";
		out += last ? "\n" : ",\n";
	};

	std::vector<JsonValue> states;
	for (const AnimationStateDefinition& state : definition.states) {
		JsonValue item = JsonValue::MakeObject();
		item.Set("name", state.name);
		if (!state.file.empty()) {
			item.Set("file", state.file);
		}
		if (!state.clip.empty()) {
			item.Set("clip", state.clip);
		}
		item.Set("loop", state.loop);
		if (state.speed != 1.0f) {
			item.Set("speed", ToJsonNumber(state.speed));
		}
		if (state.IsBlend()) {
			JsonValue blend = JsonValue::MakeObject();
			blend.Set("parameter", state.blendParameter);
			JsonValue clips = JsonValue::MakeArray();
			for (const AnimationStateDefinition::BlendClip& clip : state.blendClips) {
				JsonValue entry = JsonValue::MakeObject();
				if (!clip.file.empty()) {
					entry.Set("file", clip.file);
				}
				if (!clip.clip.empty()) {
					entry.Set("clip", clip.clip);
				}
				entry.Set("threshold", ToJsonNumber(clip.threshold));
				clips.PushBack(std::move(entry));
			}
			blend.Set("clips", std::move(clips));
			item.Set("blend", std::move(blend));
		}
		if (!state.events.empty()) {
			JsonValue events = JsonValue::MakeArray();
			for (const AnimationEvent& event : state.events) {
				JsonValue entry = JsonValue::MakeObject();
				entry.Set("time", ToJsonNumber(event.time));
				entry.Set("name", event.name);
				events.PushBack(std::move(entry));
			}
			item.Set("events", std::move(events));
		}
		states.push_back(std::move(item));
	}

	std::vector<JsonValue> parameters;
	for (const AnimationParameter& parameter : definition.parameters) {
		JsonValue item = JsonValue::MakeObject();
		item.Set("name", parameter.name);
		switch (parameter.type) {
		case AnimationParameterType::kTrigger:
			item.Set("type", "trigger");
			break;
		case AnimationParameterType::kBool:
			item.Set("type", "bool");
			item.Set("value", parameter.value != 0.0f);
			break;
		case AnimationParameterType::kFloat:
			item.Set("type", "float");
			item.Set("value", ToJsonNumber(parameter.value));
			break;
		}
		parameters.push_back(std::move(item));
	}

	std::vector<JsonValue> transitions;
	for (const AnimationTransition& transition : definition.transitions) {
		JsonValue item = JsonValue::MakeObject();
		item.Set("from", transition.from);
		item.Set("to", transition.to);
		item.Set("fade", ToJsonNumber(transition.fade));
		if (transition.exitTime >= 0.0f) {
			item.Set("exitTime", ToJsonNumber(transition.exitTime));
		}
		if (!transition.conditions.empty()) {
			JsonValue conditions = JsonValue::MakeArray();
			for (const AnimationCondition& condition : transition.conditions) {
				JsonValue entry = JsonValue::MakeObject();
				entry.Set("param", condition.parameter);
				if (condition.op == AnimationConditionOp::kIsFalse) {
					entry.Set("value", false);
				} else if (const char* op = OpText(condition.op)) {
					entry.Set("op", op);
					entry.Set("value", ToJsonNumber(condition.value));
				}
				conditions.PushBack(std::move(entry));
			}
			item.Set("conditions", std::move(conditions));
		}
		transitions.push_back(std::move(item));
	}

	std::vector<JsonValue> keys;
	for (const AnimationKeyBinding& binding : definition.keys) {
		JsonValue item = JsonValue::MakeObject();
		item.Set("key", binding.key);
		item.Set("trigger", binding.trigger);
		const AnimationParameter* parameter = definition.FindParameter(binding.trigger);
		if (parameter != nullptr && parameter->type == AnimationParameterType::kFloat) {
			item.Set("value", ToJsonNumber(binding.value));
		}
		keys.push_back(std::move(item));
	}

	std::string out = "{\n";
	writeList(out, "states", states, false);
	out += "\t\"start\": " + WriteJson(JsonValue(definition.start), 0) + ",\n";
	writeList(out, "parameters", parameters, false);
	writeList(out, "transitions", transitions, false);
	writeList(out, "keys", keys, true);
	out += "}\n";
	return out;
}

bool ReadAnimationControllerFile(const std::string& filePath, std::string& text, std::string& error) {
	std::ifstream file(ToPath(filePath), std::ios::binary);
	if (!file.is_open()) {
		error = "ファイルを開けません: " + filePath;
		return false;
	}
	std::ostringstream stream;
	stream << file.rdbuf();
	text = stream.str();
	if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) {
		text.erase(0, 3); // UTF-8 の BOM
	}
	return true;
}

bool LoadAnimationController(const std::string& filePath, AnimationControllerDefinition& out, std::string& error) {
	std::string text;
	if (!ReadAnimationControllerFile(filePath, text, error)) {
		return false;
	}
	return ParseAnimationController(text, out, error);
}

bool SaveAnimationController(const std::string& filePath, const AnimationControllerDefinition& definition, std::string& error) {
	const std::filesystem::path path = ToPath(filePath);
	std::error_code ec;
	if (path.has_parent_path()) {
		std::filesystem::create_directories(path.parent_path(), ec);
	}
	const std::string text = WriteAnimationController(definition);
	{
		std::ofstream file(path, std::ios::binary | std::ios::trunc);
		if (!file.is_open()) {
			error = "ファイルに書けません: " + filePath;
			return false;
		}
		file.write(text.data(), static_cast<std::streamsize>(text.size()));
		if (!file) {
			error = "ファイルに書けません: " + filePath;
			return false;
		}
	}
	NotifyAnimationControllerChanged(filePath);
	return true;
}

void NotifyAnimationControllerChanged(const std::string& filePath) {
	++ControllerRevisions()[filePath];
}

uint64_t GetAnimationControllerRevision(const std::string& filePath) {
	const auto& revisions = ControllerRevisions();
	const auto it = revisions.find(filePath);
	return it != revisions.end() ? it->second : 0;
}

void AnimationController::Setup(const AnimationControllerDefinition& definition, Animator* animator, const ClipResolver& resolver) {
	definition_ = definition;
	animator_ = animator;
	parameters_ = definition.parameters;
	warnings_.clear();
	firedEvents_.clear();
	clips_.clear();
	blendClips_.clear();
	for (const AnimationStateDefinition& state : definition_.states) {
		blendClips_.emplace_back();
		if (state.IsBlend()) {
			// 値で混ぜる状態: 混ぜるアニメーションを、それぞれ探す
			for (const AnimationStateDefinition::BlendClip& entry : state.blendClips) {
				std::shared_ptr<const AnimationClip> clip = resolver ? resolver(entry.file, entry.clip) : nullptr;
				if (clip == nullptr) {
					warnings_.push_back("状態 \"" + state.name + "\" の混ぜるアニメーションが見つかりません（" +
						(entry.file.empty() ? std::string("モデルのファイル") : entry.file) + (entry.clip.empty() ? std::string() : " の " + entry.clip) + "）");
					continue;
				}
				blendClips_.back().emplace_back(std::move(clip), entry.threshold);
			}
			clips_.push_back(blendClips_.back().empty() ? nullptr : blendClips_.back().front().first);
			continue;
		}
		std::shared_ptr<const AnimationClip> clip = resolver ? resolver(state.file, state.clip) : nullptr;
		if (clip == nullptr) {
			warnings_.push_back("状態 \"" + state.name + "\" のアニメーションが見つかりません（" +
				(state.file.empty() ? std::string("モデルのファイル") : state.file) + (state.clip.empty() ? std::string() : " の " + state.clip) + "）");
		}
		clips_.push_back(std::move(clip));
	}
	size_t start = 0;
	for (size_t i = 0; i < definition_.states.size(); ++i) {
		if (definition_.states[i].name == definition_.start) {
			start = i;
		}
	}
	if (!definition_.states.empty()) {
		EnterState(start, 0.0f);
	}
}

void AnimationController::EnterState(size_t index, float fade) {
	state_ = index;
	stateName_ = definition_.states[index].name;
	stateTime_ = 0.0f;
	if (animator_ == nullptr) {
		return;
	}
	const AnimationStateDefinition& state = definition_.states[index];
	if (state.IsBlend()) {
		std::vector<Animator::BlendEntry> entries;
		for (const auto& [clip, threshold] : blendClips_[index]) {
			entries.push_back({ clip, threshold });
		}
		animator_->CrossFadeBlend(std::move(entries), BlendValueOf(state), fade, state.loop);
		animator_->SetSpeed(state.speed);
		animator_->SetEvents(state.events);
		return;
	}
	animator_->CrossFade(clips_[index], fade, state.loop);
	animator_->SetSpeed(state.speed);
	animator_->SetEvents(state.events);
}

bool AnimationController::IsSatisfied(const AnimationTransition& transition) const {
	// 今のアニメーションが、決めた割合まで進んだか
	if (transition.exitTime >= 0.0f) {
		float duration = clips_[state_] ? clips_[state_]->duration : 0.0f;
		if (definition_.states[state_].IsBlend() && animator_ != nullptr && animator_->IsBlending()) {
			duration = animator_->GetDuration();
		}
		if (duration > 0.0f && stateTime_ < transition.exitTime * duration) {
			return false;
		}
	}
	for (const AnimationCondition& condition : transition.conditions) {
		const AnimationParameter* parameter = FindParameter(condition.parameter);
		if (parameter == nullptr) {
			return false;
		}
		const float v = parameter->value;
		bool ok = false;
		switch (condition.op) {
		case AnimationConditionOp::kIsSet: ok = v != 0.0f; break;
		case AnimationConditionOp::kIsFalse: ok = v == 0.0f; break;
		case AnimationConditionOp::kGreater: ok = v > condition.value; break;
		case AnimationConditionOp::kLess: ok = v < condition.value; break;
		case AnimationConditionOp::kGreaterEqual: ok = v >= condition.value; break;
		case AnimationConditionOp::kLessEqual: ok = v <= condition.value; break;
		case AnimationConditionOp::kEqual: ok = std::fabs(v - condition.value) < 1.0e-6f; break;
		case AnimationConditionOp::kNotEqual: ok = std::fabs(v - condition.value) >= 1.0e-6f; break;
		}
		if (!ok) {
			return false;
		}
	}
	return true;
}

void AnimationController::Update(float deltaTime) {
	firedEvents_.clear();
	if (definition_.states.empty()) {
		return;
	}

	// 切り替え（"Any" からのものを先に）
	auto consumeTriggers = [this](const AnimationTransition& transition) {
		for (const AnimationCondition& condition : transition.conditions) {
			AnimationParameter* parameter = FindParameter(condition.parameter);
			if (parameter != nullptr && parameter->type == AnimationParameterType::kTrigger) {
				parameter->value = 0.0f;
			}
		}
	};
	for (int pass = 0; pass < 2; ++pass) {
		bool changed = false;
		for (const AnimationTransition& transition : definition_.transitions) {
			const bool any = transition.from == kAnyState;
			if ((pass == 0) != any || (!any && transition.from != stateName_)) {
				continue;
			}
			if (!IsSatisfied(transition)) {
				continue;
			}
			// 使ったトリガーは、戻す
			consumeTriggers(transition);
			if (any && transition.to == stateName_) {
				continue; // 今の状態へ戻るだけの "Any" は、切り替えない（トリガーだけ使う。あとで急に切り替わらないように）
			}
			for (size_t i = 0; i < definition_.states.size(); ++i) {
				if (definition_.states[i].name == transition.to) {
					EnterState(i, transition.fade);
					break;
				}
			}
			changed = true;
			break;
		}
		if (changed) {
			break;
		}
	}

	if (animator_ != nullptr) {
		if (definition_.states[state_].IsBlend()) {
			animator_->SetBlendParameter(BlendValueOf(definition_.states[state_])); // 値が変わったら、混ぜ方も変わる
		}
		animator_->Update(deltaTime);
		firedEvents_ = animator_->GetFiredEvents();
		if (!animator_->IsPaused()) {
			stateTime_ += deltaTime * std::fabs(animator_->GetSpeed());
		}
	} else {
		stateTime_ += deltaTime;
	}
}

float AnimationController::BlendValueOf(const AnimationStateDefinition& state) const {
	const AnimationParameter* parameter = FindParameter(state.blendParameter);
	return parameter != nullptr ? parameter->value : 0.0f;
}

bool AnimationController::ChangeState(const std::string& name, float fade) {
	for (size_t i = 0; i < definition_.states.size(); ++i) {
		if (definition_.states[i].name == name) {
			EnterState(i, fade);
			return true;
		}
	}
	return false;
}

AnimationParameter* AnimationController::FindParameter(const std::string& name) {
	for (AnimationParameter& parameter : parameters_) {
		if (parameter.name == name) {
			return &parameter;
		}
	}
	return nullptr;
}

const AnimationParameter* AnimationController::FindParameter(const std::string& name) const {
	for (const AnimationParameter& parameter : parameters_) {
		if (parameter.name == name) {
			return &parameter;
		}
	}
	return nullptr;
}

void AnimationController::SetTrigger(const std::string& name) {
	if (AnimationParameter* parameter = FindParameter(name)) {
		parameter->value = 1.0f;
	}
}

void AnimationController::ResetTrigger(const std::string& name) {
	if (AnimationParameter* parameter = FindParameter(name)) {
		parameter->value = 0.0f;
	}
}

void AnimationController::SetBool(const std::string& name, bool value) {
	if (AnimationParameter* parameter = FindParameter(name)) {
		parameter->value = value ? 1.0f : 0.0f;
	}
}

void AnimationController::SetFloat(const std::string& name, float value) {
	if (AnimationParameter* parameter = FindParameter(name)) {
		parameter->value = value;
	}
}

bool AnimationController::GetBool(const std::string& name) const {
	const AnimationParameter* parameter = FindParameter(name);
	return parameter != nullptr && parameter->value != 0.0f;
}

float AnimationController::GetFloat(const std::string& name) const {
	const AnimationParameter* parameter = FindParameter(name);
	return parameter != nullptr ? parameter->value : 0.0f;
}

} // namespace Engine
