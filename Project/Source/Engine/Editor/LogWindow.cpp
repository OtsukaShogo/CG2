#include "LogWindow.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <vector>

#include "Core/ImGuiManager.h" // ImGui を使う箇所は、ImGuiManager.h をインクルードする

namespace Engine {

namespace {

// 英字を小文字にした文字列（日本語などは、そのまま）
std::string ToLower(const std::string& text) {
	std::string result = text;
	for (char& c : result) {
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	return result;
}

bool ContainsAny(const std::string& text, std::initializer_list<const char*> words) {
	for (const char* word : words) {
		if (text.find(word) != std::string::npos) {
			return true;
		}
	}
	return false;
}

#ifdef USE_IMGUI
// 0〜255 の sRGB の色を、線形の色にする（ImGui は sRGB のテクスチャに描くため）
ImVec4 LinearColor(int r, int g, int b) {
	auto toLinear = [](int value) {
		const float c = static_cast<float>(value) / 255.0f;
		return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
	};
	return ImVec4(toLinear(r), toLinear(g), toLinear(b), 1.0f);
}
#endif

} // namespace

LogWindow::LogWindow() : startTime_(std::chrono::steady_clock::now()) {}

LogWindow::Level LogWindow::Classify(const std::string& text) {
	const std::string lower = ToLower(text);
	if (ContainsAny(lower, { "error", "failed", "fail to", "cannot", "can't", "exception", "assert" }) ||
		ContainsAny(text, { "エラー", "失敗", "できません", "できませんでした" })) {
		return Level::kError;
	}
	if (ContainsAny(lower, { "warning", "warn", "skipped", "not found", "missing", "using defaults" }) ||
		ContainsAny(text, { "警告", "見つかりません", "上限" })) {
		return Level::kWarning;
	}
	return Level::kInfo;
}

void LogWindow::Add(const std::string& message) {
	const float time = std::chrono::duration<float>(std::chrono::steady_clock::now() - startTime_).count();
	std::lock_guard<std::mutex> lock(mutex_);
	size_t begin = 0;
	while (begin <= message.size()) {
		size_t end = message.find('\n', begin);
		if (end == std::string::npos) {
			end = message.size();
		}
		std::string text = message.substr(begin, end - begin);
		if (!text.empty() && text.back() == '\r') {
			text.pop_back();
		}
		if (!text.empty()) {
			Line line;
			line.level = Classify(text);
			line.text = std::move(text);
			line.time = time;
			lines_.push_back(std::move(line));
			if (lines_.size() > kMaxLines) {
				lines_.pop_front();
			}
			newLines_ = true;
		}
		begin = end + 1;
	}
}

void LogWindow::Clear() {
	std::lock_guard<std::mutex> lock(mutex_);
	lines_.clear();
}

#ifdef USE_IMGUI
void LogWindow::Draw() {
	std::lock_guard<std::mutex> lock(mutex_);

	// 種類ごとの数（タブの名前にも、警告・エラーがあることを出す）
	int counts[3] = {};
	for (const Line& line : lines_) {
		++counts[static_cast<int>(line.level)];
	}
	const bool visible = ImGui::Begin(kWindowName);
	if (!visible) {
		ImGui::End();
		return;
	}

	static const ImVec4 kWarningColor = LinearColor(0xF5, 0xC5, 0x42);
	static const ImVec4 kErrorColor = LinearColor(0xE5, 0x53, 0x4B);

	// ツールバー: 消去・コピー・種類の絞り込み・自動スクロール・検索
	bool copy = false;
	if (ImGui::Button("消去")) {
		lines_.clear();
		counts[0] = counts[1] = counts[2] = 0;
	}
	ImGui::SameLine();
	copy = ImGui::Button("コピー");
	if (ImGui::IsItemHovered()) {
		ImGui::SetTooltip("表示している行を、クリップボードにコピーします");
	}
	ImGui::SameLine(0.0f, 16.0f);
	const std::string infoLabel = "情報 (" + std::to_string(counts[0]) + ")";
	const std::string warningLabel = "警告 (" + std::to_string(counts[1]) + ")";
	const std::string errorLabel = "エラー (" + std::to_string(counts[2]) + ")";
	ImGui::Checkbox(infoLabel.c_str(), &showInfo_);
	ImGui::SameLine();
	ImGui::PushStyleColor(ImGuiCol_Text, counts[1] > 0 ? kWarningColor : ImGui::GetStyleColorVec4(ImGuiCol_Text));
	ImGui::Checkbox(warningLabel.c_str(), &showWarning_);
	ImGui::PopStyleColor();
	ImGui::SameLine();
	ImGui::PushStyleColor(ImGuiCol_Text, counts[2] > 0 ? kErrorColor : ImGui::GetStyleColorVec4(ImGuiCol_Text));
	ImGui::Checkbox(errorLabel.c_str(), &showError_);
	ImGui::PopStyleColor();
	ImGui::SameLine(0.0f, 16.0f);
	ImGui::Checkbox("自動スクロール", &autoScroll_);
	ImGui::SameLine(0.0f, 16.0f);
	ImGui::SetNextItemWidth(-FLT_MIN);
	ImGui::InputTextWithHint("##filter", "検索", filter_, sizeof(filter_));
	ImGui::Separator();

	// 表示する行を選ぶ
	const std::string filter = ToLower(filter_);
	std::vector<const Line*> shown;
	shown.reserve(lines_.size());
	for (const Line& line : lines_) {
		const bool levelShown = (line.level == Level::kInfo && showInfo_) || (line.level == Level::kWarning && showWarning_) ||
			(line.level == Level::kError && showError_);
		if (levelShown && (filter.empty() || ToLower(line.text).find(filter) != std::string::npos)) {
			shown.push_back(&line);
		}
	}

	if (copy) {
		std::string text;
		for (const Line* line : shown) {
			text += line->text;
			text += '\n';
		}
		ImGui::SetClipboardText(text.c_str());
	}

	if (ImGui::BeginChild("##lines", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar)) {
		const bool wasAtBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1.0f;
		ImGuiListClipper clipper;
		clipper.Begin(static_cast<int>(shown.size()));
		while (clipper.Step()) {
			for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
				const Line& line = *shown[static_cast<size_t>(i)];
				ImGui::TextDisabled("[%7.2f]", line.time);
				ImGui::SameLine();
				if (line.level == Level::kInfo) {
					ImGui::TextUnformatted(line.text.c_str());
				} else {
					ImGui::PushStyleColor(ImGuiCol_Text, line.level == Level::kError ? kErrorColor : kWarningColor);
					ImGui::TextUnformatted(line.text.c_str());
					ImGui::PopStyleColor();
				}
			}
		}
		clipper.End();
		// 一番下を見ていたときだけ、増えた行に合わせて下へ送る（上を読んでいる間は、動かさない）
		if (autoScroll_ && newLines_ && wasAtBottom) {
			ImGui::SetScrollHereY(1.0f);
		}
		newLines_ = false;
	}
	ImGui::EndChild();
	ImGui::End();
}
#endif

} // namespace Engine
