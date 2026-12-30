#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "Animation/ExpressionTimeline.h"

namespace Engine {

class ScenePlacement;
class PlacedModel;

/// <summary>
/// アニメーションの決まった時間に、表情を変えるタイムライン（モデルのファイルごとの .face.json）を編集するウィンドウ。
/// ・上の目盛りをドラッグすると、その時間の姿勢と表情が、ビューポートのモデルに出る（▶ で再生）
/// ・表情の行をダブルクリックでキーを足す。キーはドラッグで時間を変え、Delete で消す。右クリックで、つなぎ方を選ぶ
/// ・編集した内容は、保存する前から、そのモデルを置いたものすべてに出る。「保存」（Ctrl+S でも）でファイルに書く。「リセット」で、最後に保存した状態に戻す
/// ・Ctrl+Z / Ctrl+Y で、元に戻す・やり直す（このウィンドウを選んでいるとき）
/// ・「ほかのモデルからコピー」で、ほかのモデルに付けた表情を写せる
/// 開くのは、置いたモデルの詳細パネルの「表情のタイムライン」と、アニメーションの切り替えのウィンドウの状態の「表情」。
/// 画面は USE_IMGUI のときだけ（ほかの関数は、どのビルドでも動く）
/// </summary>
class ExpressionTimelineEditor {
public:
	static constexpr const char* kWindowName = "表情のタイムライン###ExpressionTimeline";

	/// <summary>
	/// モデルのタイムラインを開く（保存していない変更がある別のモデルなら、開く前に確かめる）
	/// </summary>
	/// <param name="modelPath">モデルのファイル</param>
	/// <param name="previewModel">確かめに使う、置いたモデルの名前（空なら、同じモデルを置いたもののどれか）</param>
	/// <param name="file">最初に選ぶアニメーションのファイル（空なら、前に選んでいたもの）</param>
	/// <param name="clip">最初に選ぶアニメーションの名前</param>
	void Open(const std::string& modelPath, const std::string& previewModel = std::string(),
		const std::string& file = std::string(), const std::string& clip = std::string(), bool selectAnimation = false);

	/// <summary>
	/// 保存する（使っているモデルの表情は、編集したときから変わっている）
	/// </summary>
	bool Save();
	/// <summary>
	/// 最後に保存した状態に戻す（Ctrl+Z で、リセットの前に戻せる）
	/// </summary>
	void Reset();
	[[nodiscard]] bool HasUnsavedChanges() const;

	void Undo();
	void Redo();

	[[nodiscard]] bool IsOpen() const { return open_; }
	void SetOpen(bool open) { open_ = open; }
	/// <summary>
	/// このウィンドウを選んでいるか（Ctrl+Z をこのウィンドウに送る）
	/// </summary>
	[[nodiscard]] bool IsFocused() const { return open_ && focused_; }
	[[nodiscard]] const std::string& GetModelPath() const { return modelPath_; }
	[[nodiscard]] const std::string& GetTimelinePath() const { return timelinePath_; }
	[[nodiscard]] ExpressionTimeline& GetTimeline() { return timeline_; }

	/// <summary>
	/// 編集中の内容を、モデルの表情に使わせる（保存していない変更があるときだけ。毎フレーム呼ぶ）
	/// </summary>
	void ApplyEditing();

	/// <summary>
	/// 今選んでいるアニメーション（ExpressionAnimationKey）。エディタで、どのアニメーションの表情を編集しているか
	/// </summary>
	[[nodiscard]] const std::string& GetAnimationKey() const { return animationKey_; }

	/// <summary>
	/// ほかのモデルのタイムラインから、表情を写す（sourcePath は .face.json）。
	/// animationKey が空なら、すべてのアニメーション（同じアニメーションは上書き）。写したら true
	/// </summary>
	bool CopyFrom(const std::string& sourcePath, const std::string& animationKey);

#ifdef USE_IMGUI
	/// <summary>
	/// ウィンドウを作る（閉じていれば何もしない）
	/// </summary>
	/// <param name="placement">今のシーンの置いた物（確かめに使うモデルを探す。なければ nullptr）</param>
	void Draw(ScenePlacement* placement);
#endif

private:
	bool Load(const std::string& modelPath);
	// 編集中の、今のアニメーションの表情（なければ作る）
	ExpressionClip& CurrentClip();
	// 変更を、1つの操作として記録する（項目を離したとき）
	void CommitChanges();
	void ApplyText(const std::string& text);

#ifdef USE_IMGUI
	PlacedModel* FindPreviewModel(ScenePlacement* placement) const;
	void DrawToolbar(ScenePlacement* placement);
	void DrawAnimationSelector();
	void DrawTransport(float duration);
	void DrawTimeline(float duration);
	void DrawSelectedKey(float duration);
	void DrawCopyPopup();
	void DrawConfirmPopup();
	void DrawResetPopup();
	// モデルにある表情の名前（確かめるモデルがなければ、決まった名前）
	[[nodiscard]] std::vector<std::string> ModelExpressionNames() const;
	// 表情の行に出す名前（キーのある表情と、足したばかりの表情。モデルの表情の順）
	[[nodiscard]] std::vector<std::string> RowNames() const;
	// 表情の行を足す・消す（消すと、その表情のキーをすべて消す）
	void AddRow(const std::string& expression);
	void RemoveRow(const std::string& expression);
	/// <summary>今のアニメーションの、いちばん後ろのキーの時間（キーがなければ 0）</summary>
	[[nodiscard]] float LastKeyTime() const;
#endif

	std::string modelPath_;
	std::string timelinePath_;
	ExpressionTimeline timeline_;
	std::string saved_;        // 保存した・読んだときの中身（JSON）
	uint64_t revision_ = 0;    // 読んだ・保存したときの、ファイルが書き換わった回数
	bool open_ = false;
	bool focused_ = false;
	bool focusRequested_ = false;
	bool resetRequested_ = false;
	bool confirmRequested_ = false;
	bool copyRequested_ = false;
	std::string pendingModelPath_;
	std::string pendingFile_;
	std::string pendingClip_;
	bool pendingSelectAnimation_ = false;

	// 選んでいるアニメーション
	std::string previewModel_;  // 確かめに使う、置いたモデルの名前
	std::string animationFile_;
	std::string animationClip_;
	std::string animationKey_;  // ExpressionAnimationKey（確かめるモデルで、名前を決めたもの）
	PlacedModel* frameModel_ = nullptr; // このフレームの、確かめるモデル

	// 再生
	float time_ = 0.0f;
	bool playing_ = false;
	bool loop_ = true;

	// 選んでいるキー（selectedTrack_ が空なら、選んでいない）
	std::string selectedTrack_;
	int selectedKey_ = -1;
	bool draggingKey_ = false;
	float dragStartMouseX_ = 0.0f;
	float dragStartTime_ = 0.0f;
	bool scrubbing_ = false;
	// 「表情を足す」で足した、まだキーのない表情（アニメーションごと。ファイルには書かない）
	std::unordered_map<std::string, std::vector<std::string>> addedRows_;
	std::string contextTrack_;  // 右クリックしたキー
	int contextKey_ = -1;

	// ほかのモデルからコピー
	std::vector<std::string> copySources_; // 見つけた .face.json
	std::string copySource_;
	std::string copyMessage_;

	// 元に戻す・やり直す（中身の JSON を並べる）
	std::string committed_;
	std::vector<std::string> undoSteps_;
	std::vector<std::string> redoSteps_;
	static constexpr size_t kMaxUndoSteps = 100;
};

} // namespace Engine
