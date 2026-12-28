#pragma once
#include <memory>
#include <vector>
#include "Input/MenuCursor.h"
#include "2D/Sprite.h"
#include "Asset/AssetFactory.h"
#include "Input/Input.h"

namespace Shooter {

class GameAudio;

/// <summary>
/// 画面の中央に縦に並べる選択肢（タイトル・結果の画面で使う）。選んでいる項目は金色の文字と、後ろに脈打つ帯。
/// 画面の右下に、決定のボタン（SPACE / A）を常に出す。W・S / 上下キー / 十字キー / 左スティックで選び、SPACE / A で決める
/// （選ぶ音・決める音も鳴らす）
/// </summary>
class SelectionMenu {
public:
	/// <summary>
	/// 選択肢の画像を読み、上から並べる。最初は、一番上を選ぶ
	/// </summary>
	/// <param name="itemPaths">選択肢の文字の画像（上から並ぶ順）</param>
	/// <param name="top">一番上の選択肢の上端（画面の上からのピクセル）</param>
	/// <param name="spacing">選択肢の間隔（ピクセル）</param>
	void Initialize(Engine::AssetFactory* assetFactory, GameAudio* audio, const std::vector<const char*>& itemPaths, float top, float spacing);

	/// <summary>
	/// 選ぶ・決めるの操作を受け付け、見た目を合わせる
	/// </summary>
	/// <param name="acceptInput">操作を受け付けるか（シーンの開始直後・決めたあとは false。見た目だけ進める）</param>
	/// <returns>このフレームで決めた項目の番号（決めていなければ -1）</returns>
	int Update(float deltaTime, Engine::Input* input, bool acceptInput);

	/// <summary>
	/// 帯・選択肢・決定のボタンを描く（スプライトの描画の準備をしてから呼ぶ）
	/// </summary>
	void Draw();

	/// <summary>
	/// 選んでいる項目の番号（上から 0）
	/// </summary>
	[[nodiscard]] int GetIndex() const { return cursor_ ? cursor_->GetIndex() : 0; }

private:
	/// <summary>
	/// 選んでいる項目を金色に、帯をその位置に合わせる
	/// </summary>
	void Refresh();

	std::vector<std::unique_ptr<Engine::Sprite>> items_; // 選択肢の文字
	std::unique_ptr<Engine::Sprite> highlight_;          // 選んでいる項目の、帯
	std::unique_ptr<Engine::Sprite> confirmHint_;        // 決定のボタン（[SPACE] / (A)。画面の右下）
	std::unique_ptr<Engine::MenuCursor> cursor_;
	float time_ = 0.0f; // 帯を脈打たせるための時間
	GameAudio* audio_ = nullptr; // 選ぶ・決めるときの効果音
};

} // namespace Shooter
