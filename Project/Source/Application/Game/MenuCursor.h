#pragma once

namespace Shooter {

/// <summary>
/// メニューを選ぶ操作の、1フレーム分
/// </summary>
struct MenuNavInput {
	bool upPressed = false;   //!< 上へ（キーやボタンを押した瞬間）
	bool downPressed = false; //!< 下へ（同）
	float stickY = 0.0f;      //!< スティックの縦の傾き（-1〜1、上が+）
};

/// <summary>
/// 縦に並んだ選択肢の、カーソル。キーは押した瞬間に1つ動く。
/// スティックは、倒した瞬間に1つ動き、倒し続けると、少し待ってから一定の間隔で動き続ける。
/// 端を越えると、反対の端へ回り込む。入力と時間だけで決まるので、単体テストできる
/// </summary>
class MenuCursor {
public:
	static constexpr float kStickOn = 0.5f;       //!< スティックを、倒したとみなす傾き
	static constexpr float kStickOff = 0.3f;      //!< スティックを、戻したとみなす傾き（倒した・戻したを、行き来しないよう、差を付ける）
	static constexpr float kRepeatDelay = 0.4f;   //!< 倒し続けたとき、2つ目に動くまでの時間（秒）
	static constexpr float kRepeatInterval = 0.15f; //!< それ以降に、動く間隔（秒）

	explicit MenuCursor(int itemCount) : itemCount_(itemCount > 0 ? itemCount : 1) {}

	/// <summary>
	/// 指定の選択肢に合わせる（メニューを開いたとき）。スティックの状態も、戻す
	/// </summary>
	void Reset(int index = 0);

	/// <summary>
	/// 操作を反映する
	/// </summary>
	/// <returns>カーソルが動いたら true（効果音を鳴らすため）</returns>
	bool Update(const MenuNavInput& input, float deltaTime);

	[[nodiscard]] int GetIndex() const { return index_; }
	[[nodiscard]] int GetItemCount() const { return itemCount_; }

private:
	void Move(int step);

	int itemCount_ = 1;
	int index_ = 0;
	int stickDirection_ = 0;  // スティックを倒している向き（-1: 上、+1: 下、0: 倒していない）
	float repeatTimer_ = 0.0f; // 次に繰り返して動くまでの時間
};

} // namespace Shooter
