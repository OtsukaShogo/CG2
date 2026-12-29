#pragma once
#include <cstdint>
#include <string>

#include "Animation/SpringBoneProfile.h"

namespace Engine {

class ScenePlacement;

/// <summary>
/// モデルの揺れものの設定（髪・胸・服ごとの倍率。モデルのファイルごとの .spring.json）を編集するウィンドウ。
/// ・編集した値は、保存する前から、そのモデルを置いたものすべての揺れ方に出る
/// ・「保存」（Ctrl+S でも）でファイルに書く。「リセット」で、最後に保存した状態に戻す
/// ・「細かく」で、VRM の名前（Hood・Sleeve など）ごとに、分類の選び直しと倍率を決められる
/// 開くのは、置いたモデルの詳細パネルの「髪・胸・服ごとの設定」。画面は USE_IMGUI のときだけ（ほかの関数は、どのビルドでも動く）
/// </summary>
class SpringBoneEditor {
public:
	static constexpr const char* kWindowName = "揺れものの設定###SpringBoneEditor";

	/// <summary>
	/// モデルの設定を開く（保存していない変更があれば、開く前に確かめる）
	/// </summary>
	void Open(const std::string& modelPath);

	/// <summary>
	/// 保存する（使っているモデルの揺れ方は、編集したときから変わっている）
	/// </summary>
	bool Save();

	/// <summary>
	/// 最後に保存した状態に戻す
	/// </summary>
	void Reset();

	[[nodiscard]] bool HasUnsavedChanges() const;
	[[nodiscard]] bool IsOpen() const { return open_; }
	void SetOpen(bool open) { open_ = open; }
	[[nodiscard]] const std::string& GetModelPath() const { return modelPath_; }
	[[nodiscard]] const std::string& GetProfilePath() const { return profilePath_; }
	[[nodiscard]] SpringBoneProfile& GetProfile() { return profile_; }

	/// <summary>
	/// 編集中の内容を、モデルの揺れ方に使わせる（保存していない変更があるときだけ。毎フレーム呼ぶ）
	/// </summary>
	void ApplyEditing();

#ifdef USE_IMGUI
	/// <summary>
	/// ウィンドウを作る（閉じていれば何もしない）
	/// </summary>
	/// <param name="placement">今のシーンの置いた物（VRM の名前の一覧を、置いたモデルから取る。なければ nullptr）</param>
	void Draw(ScenePlacement* placement);
#endif

private:
	bool Load(const std::string& modelPath);
#ifdef USE_IMGUI
	void DrawConfirmPopup();
	void DrawResetPopup();
#endif

	std::string modelPath_;
	std::string profilePath_;
	SpringBoneProfile profile_;
	std::string saved_;        // 保存した・読んだときの中身（JSON）
	uint64_t revision_ = 0;    // 読んだ・保存したときの、ファイルが書き換わった回数
	bool open_ = false;
	bool focusRequested_ = false;
	bool resetRequested_ = false;
	bool confirmRequested_ = false;
	std::string pendingModelPath_;
};

} // namespace Engine
