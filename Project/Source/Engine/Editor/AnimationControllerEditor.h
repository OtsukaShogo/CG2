#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "Animation/AnimationController.h"

namespace Engine {

class ScenePlacement;
class PlacedModel;

/// <summary>
/// アニメーションの切り替え（*.controller.json）を、一覧で編集するウィンドウ。
/// ・状態（アニメーション・ループ・速さ・イベント）、値、切り替え（条件）、キーの割り当てを、タブで編集する
/// ・保存（Ctrl+S でも）すると、そのファイルを使っているモデルが、すぐに読み直す
/// ・リセットで、最後に保存した状態に戻す（保存していない変更を捨てる。Ctrl+Z で、リセットの前に戻せる）
/// ・元に戻す・やり直し（このウィンドウを選んでいる間の Ctrl+Z / Ctrl+Y）
/// ・まちがい（ない状態への切り替え など）は、ウィンドウの上に赤字で出す（書いている途中でも保存できる。直すまで、モデルでは使われない）
/// ・置いたモデルで、アニメーションの決まった時間の姿勢を確かめながら、イベントの時間を決められる
/// 開くのは、コンテンツブラウザでのダブルクリックか、置いたモデルの詳細パネルの「切り替えを編集」。
/// 画面は USE_IMGUI のときだけ（ほかの関数は、どのビルドでも動く）
/// </summary>
class AnimationControllerEditor {
public:
	static constexpr const char* kWindowName = "アニメーションの切り替え###AnimationControllerEditor";
	static constexpr const char* kNewFileName = "NewController"; //!< 新しく作るファイルの名前（.controller.json を付ける）

	/// <summary>
	/// ファイルを開く（保存していない変更があれば、開く前に確かめる）
	/// </summary>
	/// <param name="path">"Resource/..." の .controller.json</param>
	/// <param name="previewModel">姿勢を確かめるモデル（置いた物の名前。空なら、このファイルを使っているもの）</param>
	void Open(const std::string& path, const std::string& previewModel = std::string());

	/// <summary>
	/// 状態の「表情」ボタンで、表情のタイムラインを開く関数を決める（EditorManager が決める）。
	/// 引数: モデルのファイル・確かめるモデルの名前・アニメーションのファイル・アニメーションの名前
	/// </summary>
	using ExpressionTimelineOpener = std::function<void(const std::string&, const std::string&, const std::string&, const std::string&)>;
	void SetExpressionTimelineOpener(ExpressionTimelineOpener opener) { openExpressionTimeline_ = std::move(opener); }

	/// <summary>
	/// フォルダに、新しいファイル（状態が 1つだけのもの）を作って開く
	/// </summary>
	/// <returns>作ったファイルのパス（作れなかったら空）</returns>
	std::string CreateNew(const std::string& folder);

	/// <summary>
	/// 今のファイルに保存する（使っているモデルが読み直す）
	/// </summary>
	bool Save();

	/// <summary>
	/// 保存していない変更があるか
	/// </summary>
	[[nodiscard]] bool HasUnsavedChanges() const;

	/// <summary>
	/// 最後に保存した（開いた）状態に戻す（保存していない変更を捨てる。元に戻す操作の 1つとして記録するので、Undo で戻せる）
	/// </summary>
	void Reset();

	/// <summary>
	/// 元に戻す・やり直す（このウィンドウの変更だけ）
	/// </summary>
	void Undo();
	void Redo();
	[[nodiscard]] bool CanUndo() const { return !undoSteps_.empty() || CurrentText() != committed_; }
	[[nodiscard]] bool CanRedo() const { return !redoSteps_.empty(); }

	/// <summary>
	/// ここまでの変更を、元に戻せる 1つの操作として記録する（Draw が、項目を離したときに呼ぶ）
	/// </summary>
	void CommitChanges();

	[[nodiscard]] bool IsOpen() const { return open_; }
	void SetOpen(bool open) { open_ = open; }
	/// <summary>
	/// このウィンドウを選んでいるか（前のフレームの結果。Ctrl+Z をこのウィンドウに使う）
	/// </summary>
	[[nodiscard]] bool IsFocused() const { return open_ && focused_; }
	[[nodiscard]] const std::string& GetPath() const { return path_; }
	[[nodiscard]] AnimationControllerDefinition& GetDefinition() { return definition_; }
	/// <summary>
	/// 今のまちがい（なければ空）
	/// </summary>
	[[nodiscard]] std::vector<std::string> GetIssues() const;

#ifdef USE_IMGUI
	/// <summary>
	/// ウィンドウを作る（閉じていれば何もしない）
	/// </summary>
	/// <param name="placement">今のシーンの置いた物（姿勢を確かめるモデルを選ぶ。なければ nullptr）</param>
	void Draw(ScenePlacement* placement);
#endif

private:
	[[nodiscard]] std::string CurrentText() const { return WriteAnimationController(definition_); }
	bool LoadFile(const std::string& path);
	void ApplyText(const std::string& text);
	// 名前を変えたとき、使っているところも変える
	void RenameState(const std::string& from, const std::string& to);
	void RenameParameter(const std::string& from, const std::string& to);
	void RemoveState(size_t index);

#ifdef USE_IMGUI
	void DrawToolbar(ScenePlacement* placement);
	void DrawIssues();
	void DrawStates();
	void DrawParameters();
	void DrawTransitions();
	void DrawKeys();
	void DrawConfirmPopup();
	void DrawResetPopup();
	void CaptureKey();
	[[nodiscard]] PlacedModel* FindPreviewModel(ScenePlacement* placement);
#endif

	std::string path_;
	AnimationControllerDefinition definition_;
	std::string committed_; // 最後に記録したときの中身（JSON。変わったら、元に戻す操作を 1つ積む）
	std::string saved_;     // 保存した・読んだときの中身
	std::vector<std::string> undoSteps_; // 古い順
	std::vector<std::string> redoSteps_;
	std::vector<std::string> readIssues_; // 読んだときに、入れられなかったもの
	std::string loadError_;
	uint64_t revision_ = 0; // 読んだ・保存したときの、ファイルが書き換わった回数（外で書き換えたら、読み直す）
	bool open_ = false;
	bool focused_ = false;
	bool focusRequested_ = false;
	bool resetRequested_ = false; // リセットするか確かめる

	// 保存していない変更があるときに、別のファイルを開こうとした
	bool confirmRequested_ = false;
	std::string pendingPath_;
	std::string pendingPreviewModel_;

	// 名前を変えている途中の、元の名前
	std::string renameFrom_;

	// 姿勢を確かめる
	std::string previewModel_;   // 置いた物の名前（空なら、自動で選ぶ）
	ExpressionTimelineOpener openExpressionTimeline_; // 状態の「表情」で、表情のタイムラインを開く
	// 「表情」ボタン（確かめるモデルの、このアニメーションの表情のタイムラインを開く）
	void ExpressionButton(const std::string& file, const std::string& clip);
	int previewState_ = -1;      // 「姿勢を確かめる」をオンにした状態（-1 ならなし）
	float previewTime_ = 0.0f;
	int previewThisFrameState_ = -1; // このフレームに確かめる状態（イベントの時間を動かしている間も）
	float previewThisFrameTime_ = 0.0f;

	PlacedModel* frameModel_ = nullptr; // このフレームの、確かめるモデル（Draw の中だけ）

	// キーの割り当て: 押したキーを入れる（-1 ならなし）
	int capturingKey_ = -1;
};

} // namespace Engine
