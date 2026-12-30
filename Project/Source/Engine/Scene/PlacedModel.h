#pragma once
#include <memory>
#include <optional>
#include <string>

#include "PlacedObject.h"
#include <array>
#include <functional>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

#include "3D/Object3d.h"
#include "Animation/AnimationClip.h"
#include "Animation/AnimationController.h"
#include "Animation/Animator.h"

namespace Engine {

/// <summary>
/// エディタで置くモデル（コンテンツブラウザから .obj をビューポートへドラッグすると、これが置かれる）。
/// モデル・テクスチャ（素材のパス）・色・ライティングを持ち、パスを変えると、その場で読み込み直す
/// </summary>
class PlacedModel : public PlacedObject {
public:
	static constexpr const char* kTypeName = "Model"; //!< 保存する型の名前（型の名前がないファイルも、これとして読む）

	PlacedModel();
	~PlacedModel() override;

	void Update(float deltaTime) override;
	void Draw() override;
	void DrawDebug() override;
	[[nodiscard]] bool ShowsMarker() const override { return false; } // モデルが見えるので、目印は出さない
	[[nodiscard]] std::optional<InspectorBounds> GetInspectorBounds() const override;

	[[nodiscard]] const std::string& GetModelPath() const { return modelPath_; }

	/// <summary>
	/// モデルを差し替える（"Resource/..." の .obj。空なら箱）
	/// </summary>
	void SetModelPath(const std::string& path);

	/// <summary>
	/// 描画に使う3Dオブジェクト（中身を直接いじるとき。値は Draw のたびに、この物の値で上書きされる）
	/// </summary>
	[[nodiscard]] Object3d* GetObject3d() { return object_.get(); }

	/// <summary>
	/// アニメーションの切り替え（「Animation Controller」にファイルを設定したときだけある。ないときは nullptr）。
	/// 例: FindPlacedObject&lt;PlacedModel&gt;("Sora")->GetAnimationController()->SetTrigger("Wave");
	/// </summary>
	[[nodiscard]] AnimationController* GetAnimationController() { return controller_.get(); }

	/// <summary>
	/// アニメーションのイベント（決まった時間に起こすもの）が起きたときに呼ぶ関数を設定する（名前が渡される）
	/// </summary>
	void SetAnimationEventHandler(std::function<void(const std::string&)> handler) { eventHandler_ = std::move(handler); }

	/// <summary>
	/// 「Animation Controller」に設定したファイル（なければ空）
	/// </summary>
	[[nodiscard]] const std::string& GetControllerPath() const { return controllerPath_; }

	/// <summary>
	/// 骨のあるモデルか（アニメーションできるか）
	/// </summary>
	[[nodiscard]] bool HasSkeleton() const;

	/// <summary>
	/// アニメーションのファイルに入っているアニメーションの名前（file が空なら、モデルのファイルのもの）
	/// </summary>
	[[nodiscard]] std::vector<std::string> GetAnimationNames(const std::string& file) const;

	/// <summary>
	/// アニメーションの長さ（秒。見つからなければ 0。clip が空なら、ファイルの最初のもの）
	/// </summary>
	[[nodiscard]] float GetAnimationDuration(const std::string& file, const std::string& clip) const;

	/// <summary>
	/// アニメーションの、決まった時間の姿勢にする（エディタで確かめる用）。毎フレーム呼んでいる間だけ効き、呼ばなくなると元の動きに戻る
	/// </summary>
	void PreviewAnimation(const std::string& file, const std::string& clip, float time);

	/// <summary>
	/// 表情のタイムラインで、アニメーションを表す名前（ExpressionAnimationKey。clip が空なら、ファイルの最初のものの名前にする。
	/// 見つからなければ空）
	/// </summary>
	[[nodiscard]] std::string GetAnimationKey(const std::string& file, const std::string& clip) const;

	/// <summary>
	/// モデルにある表情の名前（VRM の表情。モデルがなければ空）
	/// </summary>
	[[nodiscard]] std::vector<std::string> GetModelExpressionNames() const;

	/// <summary>
	/// 表情の強さ（0〜1）を決める（"happy"・"angry"・"sad"・"relaxed"・"surprised"・"aa"・"ih"・"ou"・"ee"・"oh"・"blink"）。
	/// 詳細パネルの「表情」と同じ値（保存すると、シーンに残る）
	/// </summary>
	void SetExpression(const std::string& name, float weight);
	[[nodiscard]] float GetExpression(const std::string& name) const;

	/// <summary>
	/// 詳細パネルに出す表情の名前（VRM 1.0 の名前）
	/// </summary>
	static constexpr const char* kExpressionNames[] = { "happy", "angry", "sad", "relaxed", "surprised", "aa", "ih", "ou", "ee", "oh", "blink" };
	static constexpr size_t kExpressionCount = sizeof(kExpressionNames) / sizeof(kExpressionNames[0]);

protected:
	void OnCreated() override;
	void OnProperties(InspectorFields& fields) override;
	void OnPropertiesChanged() override;

private:
	// モデル・テクスチャのパスが、読み込んだものと違えば、読み込み直す
	void ApplyAssets();
	// この物の値を、描画に使う3Dオブジェクトへ写す
	void Sync() const;

	std::string modelPath_;   // 空なら箱
	std::string texturePath_; // 空ならモデルのテクスチャ
	Vector4 color_ = { 1.0f, 1.0f, 1.0f, 1.0f };
	bool lighting_ = true;
	float shininess_ = 40.0f;
	// 骨のアニメーション（骨のあるモデルのときだけ効く）
	std::string animationFile_;   // アニメーションのファイル（.vrma。空なら、モデルのファイルに入っているアニメーション）
	std::string loadedAnimationFile_; // ApplyAnimation で見た、アニメーションのファイル（変わったら、最初のアニメーションにする）
	std::string animationName_;   // 再生するアニメーションの名前（空なら、読み込んだときの姿勢）
	bool playAnimation_ = true;   // 時間を進めるか（止めると、その姿勢のまま）
	bool loopAnimation_ = true;
	float animationSpeed_ = 1.0f;
	bool showBones_ = false;      // 骨を表示する（Blender のような八面体）
	bool bonesInFront_ = true;    // 骨を、体に隠れずに手前に表示する
	// 揺れもの（VRM のスプリングボーン）
	float loopBlend_ = Animator::kDefaultLoopBlendTime; // ループのつなぎ目を混ぜる時間（秒。0 で混ぜない）
	// 表情
	std::array<float, kExpressionCount> expressions_{}; // kExpressionNames ごとの強さ
	bool autoBlink_ = true;       // ときどき、まばたきする
	float blinkTimer_ = 2.0f;     // 次のまばたきまでの時間
	float blinkTime_ = -1.0f;     // まばたきの途中の時間（-1 なら、していない）
	uint32_t blinkSeed_ = 12345;  // まばたきの間隔を、ばらつかせる
	// 表情を、Object3d に渡す（まばたきも進める。表情のタイムライン（モデルの .face.json）があれば、アニメーションの時間で当てる）
	void ApplyExpressions(float deltaTime, bool allowAutoBlink);
	// アニメーションから、表情のタイムラインの名前を引く（ResolveClip / FindClip で見つけたものを覚えておく）
	struct ClipKey {
		std::weak_ptr<const AnimationClip> clip;
		std::string key;
	};
	mutable std::unordered_map<const AnimationClip*, ClipKey> clipKeys_;
	void RememberClipKey(const std::string& file, const std::shared_ptr<const AnimationClip>& clip) const;
	[[nodiscard]] const std::string* FindClipKey(const AnimationClip* clip) const;
	std::vector<std::pair<std::string, float>> timelineValues_; // 表情のタイムラインで求めた強さ（作業用）
	bool springEnabled_ = true;   // 揺らすか
	float springStiffness_ = 1.0f; // 硬さの倍率
	float springGravity_ = 1.0f;   // 重力の倍率
	float springDrag_ = 1.0f;      // 空気抵抗の倍率
	bool showColliders_ = false;  // 揺れものの当たり判定を表示する
	// 揺れものの設定を、Object3d の揺れものに渡す
	void ApplySpringSettings();
	// 揺れものの当たり判定を表示する
	void DrawColliders() const;
	// アニメーションの切り替え（.controller.json）
	std::string controllerPath_;
	std::string loadedControllerPath_;
	std::unique_ptr<AnimationController> controller_;
	const Model* controllerModel_ = nullptr; // コントローラーを作ったときのモデル（変わったら作り直す）
	uint64_t loadedControllerRevision_ = 0;   // 読んだときの、ファイルが書き換わった回数（変わったら読み直す）
	std::string controllerError_;             // 読めなかった理由（読めたら空）
	bool previewing_ = false;     // エディタで、決まった時間の姿勢を確かめている
	bool previewRequested_ = false; // このフレームも確かめる（PreviewAnimation が呼ばれた）
	// 名前でアニメーションを探す（file が空なら、モデルのファイルのもの。clip が空なら、最初のもの）
	[[nodiscard]] std::shared_ptr<const AnimationClip> ResolveClip(const std::string& file, const std::string& clip) const;
	// 確かめるのをやめたら、元の動きに戻す（確かめている間は true を返す）
	bool UpdatePreview();
	std::function<void(const std::string&)> eventHandler_;
	// コントローラーのファイルを読んで、作り直す
	void LoadController();
	// コントローラーの値の操作を、詳細パネルに出す
	void DrawControllerFields(InspectorFields& fields);
	std::string playingAnimation_; // Animator で再生を始めたアニメーションの名前
	// アニメーションの設定を、Animator へ写す（名前が変わったら、最初から再生する）
	void ApplyAnimation();
	// 骨を、線で表示する
	void DrawBones() const;
	// 使えるアニメーション（ファイルがあれば、モデルの骨に合わせたもの。なければ、モデルのファイルのもの）
	[[nodiscard]] const std::vector<std::shared_ptr<const AnimationClip>>* AvailableClips() const;
	// 使えるアニメーションから、名前で探す
	[[nodiscard]] std::shared_ptr<const AnimationClip> FindClip(const std::string& name) const;

	float toonShadeShift_ = 0.0f;                        // トゥーン（VRM）の影の出方。大きいほど明るい側が広い
	Vector4 toonShadeColor_ = { 1.0f, 1.0f, 1.0f, 1.0f }; // トゥーン（VRM）の影の色に掛ける色
	// 輪郭線（0: 自動、1: ファイルの設定、2: すべてに付ける、3: なし）と、足元の影
	int outlineMode_ = 0;
	float outlineWidth_ = 0.002f;      // 「すべてに付ける」ときの太さ（メートル）
	float outlineWidthScale_ = 1.0f;   // ファイルの太さに掛ける倍率
	Vector4 outlineColor_ = { 1.0f, 1.0f, 1.0f, 1.0f }; // モデルの輪郭線の色に掛ける色
	bool shadow_ = true;
	float shadowOpacity_ = 0.4f;
	float shadowHeight_ = 0.0f;        // 影を落とす床の高さ（モデルのいちばん下からの差）

	std::string loadedModelPath_;
	std::string loadedTexturePath_;
	std::unique_ptr<Object3d> object_;
};

} // namespace Engine
