#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>

namespace Engine {

/// <summary>
/// 揺れものの分類（髪・胸・服）。VRM の骨の列の名前から、自動で決める（名前ごとに選び直せる）
/// </summary>
enum class SpringCategory : int32_t {
	kHair = 0,    //!< 髪（名前に "Hair"）
	kBust = 1,    //!< 胸（名前に "Bust"）
	kClothes = 2, //!< 服（それ以外。コート・スカート・袖・フードなど）
};
inline constexpr size_t kSpringCategoryCount = 3;

/// <summary>
/// 分類の表示名（"髪" など）・保存するときの名前（"hair" など）
/// </summary>
[[nodiscard]] const char* SpringCategoryLabel(SpringCategory category);
[[nodiscard]] const char* SpringCategoryKey(SpringCategory category);

/// <summary>
/// 骨の列の名前から分類を決める（"Hair" を含めば髪、"Bust" を含めば胸、ほかは服。大文字小文字は区別しない）
/// </summary>
[[nodiscard]] SpringCategory ClassifySpringChain(std::string_view name);

/// <summary>
/// 揺れの倍率（VRM で決めた値に掛ける。1 なら、そのまま）
/// </summary>
struct SpringGroupSettings {
	bool enabled = true;     //!< 揺らすか
	float stiffness = 1.0f;  //!< 硬さ（大きいほど、元の向きに早く戻る）
	float gravity = 1.0f;    //!< 重力
	float drag = 1.0f;       //!< 空気抵抗（大きいほど、揺れがすぐ収まる）
	float hitRadius = 1.0f;  //!< 当たり判定の大きさ（骨の先の半径。大きいほど、体から離れる）

	[[nodiscard]] bool IsDefault() const {
		return enabled && stiffness == 1.0f && gravity == 1.0f && drag == 1.0f && hitRadius == 1.0f;
	}
	/// <summary>
	/// 2 つの倍率を重ねる（掛け合わせる。揺らすかは、両方とも揺らすときだけ）
	/// </summary>
	[[nodiscard]] SpringGroupSettings Combine(const SpringGroupSettings& other) const {
		return { enabled && other.enabled, stiffness * other.stiffness, gravity * other.gravity, drag * other.drag, hitRadius * other.hitRadius };
	}
};

/// <summary>
/// モデルの揺れものの設定（モデルのファイルごと。Sora.vrm なら Sora.spring.json）。
/// 分類（髪・胸・服）ごとの倍率と、VRM の名前ごとの分類の選び直し・倍率を持つ。
/// 骨の列に掛ける値 = 分類の倍率 × 名前ごとの倍率
/// </summary>
struct SpringBoneProfile {
	std::array<SpringGroupSettings, kSpringCategoryCount> categories;
	std::map<std::string, SpringCategory> categoryOverrides; //!< VRM の名前 → 分類（自動で決めたものと違うときだけ）
	std::map<std::string, SpringGroupSettings> groups;       //!< VRM の名前 → 倍率（1 でないものだけ）

	/// <summary>
	/// 骨の列の名前の分類（選び直していれば、それ）
	/// </summary>
	[[nodiscard]] SpringCategory CategoryOf(const std::string& chainName) const;

	/// <summary>
	/// 骨の列に掛ける倍率（分類 × 名前ごと）
	/// </summary>
	[[nodiscard]] SpringGroupSettings Resolve(const std::string& chainName) const;
};

/// <summary>
/// モデルのファイルの、揺れものの設定のファイル（拡張子を ".spring.json" にしたもの。"Resource/Model/Sora.vrm" → "Resource/Model/Sora.spring.json"）
/// </summary>
[[nodiscard]] std::string SpringProfilePathFor(const std::string& modelPath);

/// <summary>
/// JSON のテキストから読む（書いていない値は 1 のまま。JSON として読めなければ false）
/// </summary>
[[nodiscard]] bool ParseSpringBoneProfile(std::string_view json, SpringBoneProfile& out, std::string& error);

/// <summary>
/// JSON のテキストにする
/// </summary>
[[nodiscard]] std::string WriteSpringBoneProfile(const SpringBoneProfile& profile);

/// <summary>
/// ファイルに書く（書いたら、使っているモデルが読み直す）
/// </summary>
[[nodiscard]] bool SaveSpringBoneProfile(const std::string& profilePath, const SpringBoneProfile& profile, std::string& error);

/// <summary>
/// モデルの揺れものの設定（ファイルがなければ、すべて 1）。1 度読んだものは覚えておき、ファイルが書き換わったら読み直す。
/// エディタで編集中なら、その内容（保存する前でも、すぐに揺れ方に出る）
/// </summary>
/// <param name="modelPath">モデルのファイルのパス</param>
[[nodiscard]] const SpringBoneProfile& GetSpringBoneProfile(const std::string& modelPath);

/// <summary>
/// エディタで編集中の内容を使わせる（ClearEditingSpringBoneProfile で、ファイルの内容に戻す）
/// </summary>
void SetEditingSpringBoneProfile(const std::string& modelPath, const SpringBoneProfile& profile);
void ClearEditingSpringBoneProfile(const std::string& modelPath);

/// <summary>
/// 設定のファイルが書き換わったことを知らせる（外で書き換えたとき。次に使うときに読み直す）
/// </summary>
/// <param name="profilePath">設定のファイルのパス（.spring.json）</param>
void NotifySpringBoneProfileChanged(const std::string& profilePath);

/// <summary>
/// 設定のファイルが書き換わった回数（エディタが、外で書き換えたかを知る）
/// </summary>
[[nodiscard]] uint64_t GetSpringBoneProfileRevision(const std::string& profilePath);

} // namespace Engine
