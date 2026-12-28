#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace Engine {

/// <summary>
/// 統計（パフォーマンス）のウィンドウ。1フレームの時間と、その内訳（処理ごとの CPU の時間）、物の数を出す。
/// Framework が毎フレーム SetSectionTime / SetCounters / EndFrame で値を渡す（表示するのは、前のフレームの値）
/// </summary>
class StatsWindow {
public:
	static constexpr const char* kWindowName = "統計###Stats";
	static constexpr size_t kHistorySize = 240; // グラフに出すフレーム数（60fps で約4秒）

	/// <summary>
	/// 1フレームの処理の内訳（Framework の処理の順）
	/// </summary>
	enum class Section {
		kWaitGpu,    // GPU が前のフレームを終えるのを待つ
		kSceneChange,// シーンの切り替え（あったフレームだけ）
		kInput,      // 入力・音・カメラ
		kUpdate,     // ゲームの更新（OnUpdate とシーンの Update）
		kImGui,      // ImGui の画面（調整のウィンドウとエディタ）
		kDraw,       // 描画の命令を積む
		kPresent,    // 画面に出す（垂直同期の待ちを含む）
		kCount,
	};

	/// <summary>
	/// 物の数
	/// </summary>
	struct Counters {
		size_t particles = 0;     // パーティクルの粒
		size_t debugLines = 0;    // デバッグ線
		size_t inspectables = 0;  // アウトライナに登録したもの
	};

	/// <summary>
	/// 処理にかかった時間（ミリ秒）を記録する（同じフレームで何度も呼んだら、足す）
	/// </summary>
	void SetSectionTime(Section section, float milliseconds);

	/// <summary>
	/// 物の数を記録する
	/// </summary>
	void SetCounters(const Counters& counters) { counters_ = counters; }

	/// <summary>
	/// 1フレームを終える（記録した値を履歴に入れ、次のフレームのために消す）
	/// </summary>
	/// <param name="frameMilliseconds">前のフレームからの時間（ミリ秒）</param>
	void EndFrame(float frameMilliseconds);

	/// <summary>
	/// 処理の名前（表示用）
	/// </summary>
	[[nodiscard]] static const char* GetSectionName(Section section);

#ifdef USE_IMGUI
	/// <summary>
	/// ウィンドウを作る
	/// </summary>
	void Draw();
#endif

private:
	static constexpr size_t kSectionCount = static_cast<size_t>(Section::kCount);

	std::array<float, kSectionCount> current_{}; // 記録中のフレーム
	std::array<float, kSectionCount> last_{};    // 最後に終えたフレーム
	std::array<float, kSectionCount> average_{}; // なめらかにした平均
	std::array<float, kHistorySize> frameHistory_{}; // フレームの時間（リングバッファ）
	size_t historyOffset_ = 0;  // 次に書く場所
	size_t historyCount_ = 0;   // 書いた数（kHistorySize まで）
	float lastFrameMs_ = 0.0f;
	float averageFrameMs_ = 0.0f;
	Counters counters_;
	bool frozen_ = false; // グラフを止める（止めている間は、履歴を更新しない）
};

} // namespace Engine
