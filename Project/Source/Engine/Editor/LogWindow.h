#pragma once
#include <chrono>
#include <cstddef>
#include <deque>
#include <mutex>
#include <string>

namespace Engine {

/// <summary>
/// ログ（DebugUtil::Log の内容）を表示するエディタのウィンドウ。
/// 種類（情報・警告・エラー）は、メッセージの言葉から判断する（"error" "failed" "失敗" などはエラー、"warning" "警告" などは警告）。
/// Add はどのスレッドから呼んでもよい
/// </summary>
class LogWindow {
public:
	static constexpr const char* kWindowName = "ログ###Log";
	static constexpr size_t kMaxLines = 2000; // これを超えたら、古い行から消す

	enum class Level {
		kInfo,
		kWarning,
		kError,
	};

	LogWindow();
	~LogWindow() = default;

	LogWindow(const LogWindow&) = delete;
	LogWindow& operator=(const LogWindow&) = delete;

	/// <summary>
	/// ログを追加する（改行で、行に分ける）
	/// </summary>
	void Add(const std::string& message);

	/// <summary>
	/// すべての行を消す
	/// </summary>
	void Clear();

	/// <summary>
	/// メッセージの言葉から、種類を判断する
	/// </summary>
	[[nodiscard]] static Level Classify(const std::string& text);

#ifdef USE_IMGUI
	/// <summary>
	/// ウィンドウを作る
	/// </summary>
	void Draw();
#endif

private:
	struct Line {
		std::string text;
		Level level = Level::kInfo;
		float time = 0.0f; // 起動してからの秒
	};

	std::mutex mutex_;
	std::deque<Line> lines_;
	std::chrono::steady_clock::time_point startTime_;
	bool newLines_ = false; // 前に表示してから、行が増えた

	char filter_[128] = {};
	bool showInfo_ = true;
	bool showWarning_ = true;
	bool showError_ = true;
	bool autoScroll_ = true;
};

} // namespace Engine
