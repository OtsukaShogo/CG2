#include "StatsWindow.h"

#include <algorithm>
#include <cstdio>

#include "Core/ImGuiManager.h" // ImGui を使う箇所は、ImGuiManager.h をインクルードする

namespace Engine {

namespace {

constexpr float kSmoothing = 0.05f; // 平均を、毎フレームどれだけ今の値に寄せるか（小さいほど、ゆっくり変わる）

} // namespace

const char* StatsWindow::GetSectionName(Section section) {
	switch (section) {
	case Section::kWaitGpu: return "GPU の待ち";
	case Section::kSceneChange: return "シーンの切り替え";
	case Section::kInput: return "入力・音・カメラ";
	case Section::kUpdate: return "ゲームの更新";
	case Section::kImGui: return "ImGui の画面";
	case Section::kDraw: return "描画の命令";
	case Section::kPresent: return "画面に出す";
	default: return "?";
	}
}

void StatsWindow::SetSectionTime(Section section, float milliseconds) {
	const size_t index = static_cast<size_t>(section);
	if (index < kSectionCount) {
		current_[index] += milliseconds;
	}
}

void StatsWindow::EndFrame(float frameMilliseconds) {
	if (!frozen_) {
		last_ = current_;
		lastFrameMs_ = frameMilliseconds;
		const bool first = historyCount_ == 0;
		for (size_t i = 0; i < kSectionCount; ++i) {
			average_[i] = first ? current_[i] : average_[i] + (current_[i] - average_[i]) * kSmoothing;
		}
		averageFrameMs_ = first ? frameMilliseconds : averageFrameMs_ + (frameMilliseconds - averageFrameMs_) * kSmoothing;

		frameHistory_[historyOffset_] = frameMilliseconds;
		historyOffset_ = (historyOffset_ + 1) % kHistorySize;
		historyCount_ = (std::min)(historyCount_ + 1, kHistorySize);
	}
	current_.fill(0.0f);
}

#ifdef USE_IMGUI
void StatsWindow::Draw() {
	if (!ImGui::Begin(kWindowName)) {
		ImGui::End();
		return;
	}

	// 上: FPS とフレームの時間
	const float fps = averageFrameMs_ > 0.0f ? 1000.0f / averageFrameMs_ : 0.0f;
	ImGui::Text("FPS %.1f", fps);
	ImGui::SameLine(0.0f, 16.0f);
	ImGui::Text("フレーム %.2f ms（平均 %.2f ms）", lastFrameMs_, averageFrameMs_);
	ImGui::SameLine(0.0f, 16.0f);
	ImGui::Checkbox("グラフを止める", &frozen_);

	// フレームの時間のグラフ（古い順。上の端は 33.3ms か、それより遅いフレーム）
	float maxMs = 1000.0f / 30.0f;
	for (size_t i = 0; i < historyCount_; ++i) {
		maxMs = (std::max)(maxMs, frameHistory_[i]);
	}
	const size_t start = historyCount_ < kHistorySize ? 0 : historyOffset_;
	char overlay[64];
	snprintf(overlay, sizeof(overlay), "上端 %.1f ms（16.7 ms = 60fps）", maxMs);
	ImGui::PlotLines("##frame", frameHistory_.data(), static_cast<int>(historyCount_), static_cast<int>(start), overlay, 0.0f, maxMs,
		ImVec2(-FLT_MIN, 60.0f));

	// 内訳: 処理ごとの CPU の時間（今のフレームと、平均）と、フレームに占める割合
	if (ImGui::BeginTable("##sections", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
		ImGui::TableSetupColumn("処理", ImGuiTableColumnFlags_WidthStretch, 2.0f);
		ImGui::TableSetupColumn("ms", ImGuiTableColumnFlags_WidthFixed, 60.0f);
		ImGui::TableSetupColumn("平均", ImGuiTableColumnFlags_WidthFixed, 60.0f);
		ImGui::TableSetupColumn("割合", ImGuiTableColumnFlags_WidthStretch, 2.0f);
		ImGui::TableHeadersRow();
		for (size_t i = 0; i < kSectionCount; ++i) {
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(GetSectionName(static_cast<Section>(i)));
			ImGui::TableNextColumn();
			ImGui::Text("%.2f", last_[i]);
			ImGui::TableNextColumn();
			ImGui::Text("%.2f", average_[i]);
			ImGui::TableNextColumn();
			const float fraction = averageFrameMs_ > 0.0f ? average_[i] / averageFrameMs_ : 0.0f;
			char percent[16];
			snprintf(percent, sizeof(percent), "%.0f%%", fraction * 100.0f);
			ImGui::ProgressBar((std::clamp)(fraction, 0.0f, 1.0f), ImVec2(-FLT_MIN, 0.0f), percent);
		}
		ImGui::EndTable();
	}
	ImGui::TextDisabled("「画面に出す」が大きいのは、垂直同期（60fps）の待ちのため。重さは、ほかの処理の合計で見る");

	ImGui::Separator();
	ImGui::Text("パーティクル %zu   デバッグ線 %zu   登録したもの %zu", counters_.particles, counters_.debugLines, counters_.inspectables);

	ImGui::End();
}
#endif

} // namespace Engine
