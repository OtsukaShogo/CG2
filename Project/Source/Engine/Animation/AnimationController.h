#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Animation/AnimationClip.h"

namespace Engine {

class Animator;

// ---- 設定（JSON の *.controller.json から読む） ----

/// <summary>
/// コントローラーの値の種類
/// </summary>
enum class AnimationParameterType {
	kTrigger, //!< 1回だけ（切り替えに使われると、自動で戻る）
	kBool,    //!< オン・オフ
	kFloat,   //!< 数（速さなど）
};

/// <summary>
/// コントローラーの値（切り替えの条件に使う）
/// </summary>
struct AnimationParameter {
	std::string name;
	AnimationParameterType type = AnimationParameterType::kTrigger;
	float value = 0.0f; //!< 初期値（Bool は 0 / 1）
};

/// <summary>
/// 条件の比べ方
/// </summary>
enum class AnimationConditionOp {
	kIsSet,   //!< トリガーが引かれている / Bool がオン（op を書かない）
	kIsFalse, //!< Bool がオフ（"value": false）
	kGreater, //!< >
	kLess,    //!< <
	kGreaterEqual, //!< >=
	kLessEqual,    //!< <=
	kEqual,   //!< ==
	kNotEqual, //!< !=
};

/// <summary>
/// 切り替えの条件 1つ
/// </summary>
struct AnimationCondition {
	std::string parameter;
	AnimationConditionOp op = AnimationConditionOp::kIsSet;
	float value = 0.0f;
};

/// <summary>
/// 切り替えの「元の状態」に書くと、どの状態からでも切り替える名前
/// </summary>
inline constexpr const char* kAnyState = "Any";

/// <summary>
/// 状態から状態への切り替え（条件が、すべて満たされたときに切り替える）
/// </summary>
struct AnimationTransition {
	std::string from;           //!< 元の状態（"Any" なら、どの状態からでも）
	std::string to;             //!< 次の状態
	float fade = 0.2f;          //!< 切り替えにかける時間（秒）
	float exitTime = -1.0f;     //!< 0〜1 なら、今のアニメーションが、その割合まで進んでから切り替える（1 で最後まで）。負なら使わない
	std::vector<AnimationCondition> conditions;
};

/// <summary>
/// 状態（1つのアニメーションを流す）
/// </summary>
struct AnimationStateDefinition {
	std::string name;
	std::string file;  //!< アニメーションのファイル（.vrma など。空なら、モデルのファイルに入っているアニメーション）
	std::string clip;  //!< アニメーションの名前（空なら、ファイルの最初のもの）
	bool loop = true;
	float speed = 1.0f;
	std::vector<AnimationEvent> events; //!< 決まった時間に起こすイベント

	/// <summary>
	/// 値で混ぜる（ブレンド）ときの 1 つ（歩く・走るなど）
	/// </summary>
	struct BlendClip {
		std::string file;      //!< アニメーションのファイル（空なら、モデルのファイル）
		std::string clip;      //!< アニメーションの名前
		float threshold = 0.0f; //!< 値がこのとき、このアニメーションだけになる
	};
	/// <summary>
	/// 値で混ぜる状態にするとき、混ぜる値（float の値の名前）。空なら、file・clip の 1 つだけ
	/// </summary>
	std::string blendParameter;
	std::vector<BlendClip> blendClips; //!< 混ぜるアニメーション（blendParameter があるときだけ使う）

	[[nodiscard]] bool IsBlend() const { return !blendParameter.empty(); }
};

/// <summary>
/// キーを押したときに引くトリガー（エディタで、コードなしで試す用。ゲームでは、コードから SetTrigger を呼ぶ）
/// </summary>
struct AnimationKeyBinding {
	std::string key;      //!< キーの名前（"Space"・"Enter"・"A"・"1"・"Up" など）
	std::string trigger;  //!< 変える値の名前（トリガーなら引く。オン・オフなら、押している間オン。数なら、押している間 value にする）
	float value = 1.0f;   //!< 数の値のとき、押している間の値（離すと、最初の値に戻る。2 つ以上押していれば、大きいほう）
};

/// <summary>
/// コントローラーの設定全体
/// </summary>
struct AnimationControllerDefinition {
	std::vector<AnimationStateDefinition> states;
	std::string start; //!< 最初の状態（空なら、最初に書いた状態）
	std::vector<AnimationParameter> parameters;
	std::vector<AnimationTransition> transitions;
	std::vector<AnimationKeyBinding> keys;

	[[nodiscard]] const AnimationStateDefinition* FindState(const std::string& name) const;
	[[nodiscard]] const AnimationParameter* FindParameter(const std::string& name) const;
};

/// <summary>
/// JSON のテキストから、コントローラーの設定を読む（まちがいがあれば、読まない。ゲームで使うとき）
/// </summary>
/// <returns>読めたら true（足りないところは、error に理由）</returns>
[[nodiscard]] bool ParseAnimationController(std::string_view json, AnimationControllerDefinition& out, std::string& error);

/// <summary>
/// JSON のテキストから、コントローラーの設定を、まちがいがあっても読めるだけ読む（エディタで、書いている途中のものを開くとき）。
/// まちがいは ValidateAnimationController で調べる
/// </summary>
/// <param name="issues">設定に入れられなかったもの（わからない type・op など。nullptr なら捨てる）</param>
/// <returns>JSON として読めたら true（読めなければ、error に理由）</returns>
[[nodiscard]] bool ReadAnimationController(std::string_view json, AnimationControllerDefinition& out, std::string& error, std::vector<std::string>* issues = nullptr);

/// <summary>
/// 設定のまちがい（状態がない・同じ名前・ない状態や値を使っている・すぐに切り替わり続ける切り替え など）を調べる
/// </summary>
/// <returns>まちがいの説明（なければ空）</returns>
[[nodiscard]] std::vector<std::string> ValidateAnimationController(const AnimationControllerDefinition& definition);

/// <summary>
/// 設定を JSON のテキストにする（1つの状態・切り替えなどを 1行に。Parse / Read で読み直せる）
/// </summary>
[[nodiscard]] std::string WriteAnimationController(const AnimationControllerDefinition& definition);

/// <summary>
/// コントローラーの設定のファイルを読む（まちがいがあれば、読まない）
/// </summary>
[[nodiscard]] bool LoadAnimationController(const std::string& filePath, AnimationControllerDefinition& out, std::string& error);

/// <summary>
/// ファイルのテキストを読む（UTF-8 の BOM は外す。開けなければ false）
/// </summary>
[[nodiscard]] bool ReadAnimationControllerFile(const std::string& filePath, std::string& text, std::string& error);

/// <summary>
/// 設定をファイルに書く（フォルダがなければ作る）。書いたら NotifyAnimationControllerChanged を呼ぶ
/// </summary>
[[nodiscard]] bool SaveAnimationController(const std::string& filePath, const AnimationControllerDefinition& definition, std::string& error);

/// <summary>
/// コントローラーのファイルが書き換わったことを知らせる（エディタで保存したとき・外で書き換えたとき。使っているモデルが読み直す）
/// </summary>
void NotifyAnimationControllerChanged(const std::string& filePath);

/// <summary>
/// ファイルが書き換わった回数（NotifyAnimationControllerChanged の回数。変わったら読み直す）
/// </summary>
[[nodiscard]] uint64_t GetAnimationControllerRevision(const std::string& filePath);

// ---- 動かす ----

/// <summary>
/// アニメーションの状態を、値（トリガー・Bool・数）で切り替える（Unity の Animator のようなもの）。
/// 1体ごとに 1つ持ち、Animator を動かす。使い方:
///   controller.Setup(definition, animator, resolver);   // 最初の状態に入る
///   controller.SetTrigger("Wave");                       // ボタンが押されたら
///   controller.SetFloat("Speed", speed);
///   controller.Update(deltaTime);                        // 毎フレーム（Animator の Update も、この中で呼ぶ）
///   for (auto& name : controller.GetFiredEvents()) { ... } // イベント
/// GPU は使わない（テストでも動く）
/// </summary>
class AnimationController {
public:
	/// <summary>
	/// ファイルと名前から、アニメーションを探す関数（見つからなければ nullptr）
	/// </summary>
	using ClipResolver = std::function<std::shared_ptr<const AnimationClip>(const std::string& file, const std::string& clip)>;

	/// <summary>
	/// 設定と、動かす Animator を受け取り、最初の状態に入る
	/// </summary>
	void Setup(const AnimationControllerDefinition& definition, Animator* animator, const ClipResolver& resolver);

	/// <summary>
	/// 切り替えを調べて、Animator を進める（毎フレーム 1回）
	/// </summary>
	void Update(float deltaTime);

	/// <summary>
	/// 状態を、すぐに切り替える（条件を見ない）
	/// </summary>
	/// <returns>その名前の状態があれば true</returns>
	bool ChangeState(const std::string& name, float fade = 0.2f);

	void SetTrigger(const std::string& name);
	void ResetTrigger(const std::string& name);
	void SetBool(const std::string& name, bool value);
	void SetFloat(const std::string& name, float value);
	[[nodiscard]] bool GetBool(const std::string& name) const;
	[[nodiscard]] float GetFloat(const std::string& name) const;

	/// <summary>
	/// 今の状態の名前
	/// </summary>
	[[nodiscard]] const std::string& GetStateName() const { return stateName_; }

	/// <summary>
	/// 今の状態に入ってからの時間（秒。速さを掛けたもの）
	/// </summary>
	[[nodiscard]] float GetStateTime() const { return stateTime_; }

	/// <summary>
	/// 直前の Update で起きたイベントの名前
	/// </summary>
	[[nodiscard]] const std::vector<std::string>& GetFiredEvents() const { return firedEvents_; }

	/// <summary>
	/// 値の一覧（今の値）
	/// </summary>
	[[nodiscard]] const std::vector<AnimationParameter>& GetParameters() const { return parameters_; }

	[[nodiscard]] const AnimationControllerDefinition& GetDefinition() const { return definition_; }

	/// <summary>
	/// 設定の問題（見つからないアニメーション・状態など）
	/// </summary>
	[[nodiscard]] const std::vector<std::string>& GetWarnings() const { return warnings_; }

private:
	// 状態に入る（アニメーションを切り替える）
	void EnterState(size_t index, float fade);
	// 条件が満たされているか
	[[nodiscard]] bool IsSatisfied(const AnimationTransition& transition) const;
	// 名前で値を探す（なければ nullptr）
	[[nodiscard]] AnimationParameter* FindParameter(const std::string& name);
	[[nodiscard]] const AnimationParameter* FindParameter(const std::string& name) const;

	AnimationControllerDefinition definition_;
	std::vector<std::shared_ptr<const AnimationClip>> clips_; // 状態ごとのアニメーション（states と同じ並び）
	std::vector<std::vector<std::pair<std::shared_ptr<const AnimationClip>, float>>> blendClips_; // 値で混ぜる状態の、アニメーションと threshold
	// 値で混ぜる状態の、今の値
	[[nodiscard]] float BlendValueOf(const AnimationStateDefinition& state) const;
	std::vector<AnimationParameter> parameters_;
	Animator* animator_ = nullptr;
	size_t state_ = 0;
	std::string stateName_;
	float stateTime_ = 0.0f;
	std::vector<std::string> firedEvents_;
	std::vector<std::string> warnings_;
};

} // namespace Engine
