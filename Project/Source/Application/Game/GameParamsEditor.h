#pragma once
#include <string>
#include "GameParams.h"

namespace Shooter {

/// <summary>
/// 調整の画面で、このフレームに起きた変化
/// </summary>
struct GameParamsEditResult {
	bool changed = false;      //!< どれかの値が変わった（読み込み・既定値に戻した場合も含む）
	bool arenaChanged = false; //!< アリーナの広さが変わった（壁と地面を、並べ直す必要がある）
};

/// <summary>
/// 調整値を、遊びながら書き換える ImGui のウィンドウ（Tuning）。どのシーンでも出す（アプリが、毎フレーム描く）。
/// 項目は、タブで分ける（Player: 自機と弾 / Enemy: 通常・砲台・大型 / Phases: フェーズの流れ / Arena: 広さ）。
/// 保存・読み込み・既定値に戻すボタンを持ち、保存していない変更があれば、タイトルと保存ボタンの横に知らせる。
/// 書き換えた値は、範囲に収めてから使う。ImGui のないビルド（Release）では、何もしない
/// </summary>
class GameParamsEditor {
public:
	/// <summary>
	/// ウィンドウを出し、操作を反映する（毎フレーム呼ぶ）
	/// </summary>
	/// <param name="store">書き換える調整値</param>
	/// <param name="path">保存・読み込みするファイル</param>
	GameParamsEditResult Draw(GameParamsStore& store, const std::string& path, float deltaTime);

	/// <summary>
	/// 保存していない変更があるか
	/// </summary>
	[[nodiscard]] bool HasUnsavedChanges() const { return dirty_; }

private:
	void SetStatus(const std::string& message, bool isError);

	/// <summary>
	/// 今の値を、保存してある値として覚える（保存・読み込みのあと）
	/// </summary>
	void MarkSaved(const GameParams& params);

	std::string status_;       // 直近の保存・読み込みの結果（しばらく表示する）
	float statusTimer_ = 0.0f;
	bool statusIsError_ = false;
	std::string savedText_;    // 保存してある値（JSON の文字列。今の値と比べて、変更があるかを調べる）
	bool hasSnapshot_ = false; // savedText_ を、まだ覚えていないなら false（最初に描いたときに覚える）
	bool dirty_ = false;       // 保存していない変更があるか
};

} // namespace Shooter
