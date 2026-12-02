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
/// 調整値を、遊びながら書き換える ImGui のウィンドウ（Tuning）。保存・読み込み・既定値に戻すボタンを持つ。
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

private:
	void SetStatus(const std::string& message, bool isError);

	std::string status_;       // 直近の保存・読み込みの結果（しばらく表示する）
	float statusTimer_ = 0.0f;
	bool statusIsError_ = false;
};

} // namespace Shooter
