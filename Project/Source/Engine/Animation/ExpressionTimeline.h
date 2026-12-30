#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Engine {

/// <summary>
/// 表情のキーから、次のキーまでのつなぎ方
/// </summary>
enum class ExpressionInterpolation {
	kSmooth, //!< なめらか（始まりと終わりを、ゆっくり）
	kLinear, //!< まっすぐ（同じ速さで）
	kStep,   //!< パッと（次のキーで、急に変わる）
};

/// <summary>
/// つなぎ方の、JSON の名前（"smooth" / "linear" / "step"）と、エディタに出す名前
/// </summary>
[[nodiscard]] const char* ExpressionInterpolationKey(ExpressionInterpolation interpolation);
[[nodiscard]] const char* ExpressionInterpolationLabel(ExpressionInterpolation interpolation);

/// <summary>
/// 表情の 1 つのキー（この時間に、この強さ）
/// </summary>
struct ExpressionKey {
	float time = 0.0f;    //!< アニメーションの中での時間（秒）
	float weight = 1.0f;  //!< 強さ（0〜1）
	ExpressionInterpolation interpolation = ExpressionInterpolation::kSmooth; //!< 次のキーまでのつなぎ方
};

/// <summary>
/// 1 つの表情（happy など）のキーの並び（time の小さい順）
/// </summary>
struct ExpressionTrack {
	std::string expression; //!< 表情の名前（VRM 1.0 の名前: happy・aa・blink など。モデルにある、ほかの名前も使える）
	std::vector<ExpressionKey> keys;

	/// <summary>
	/// この時間の強さ（最初のキーより前は最初のキーの強さ、最後のキーより後は最後のキーの強さのまま）
	/// </summary>
	[[nodiscard]] float Evaluate(float time) const;
	/// <summary>
	/// キーを time の小さい順に並べ直す
	/// </summary>
	void SortKeys();
};

/// <summary>
/// 1 つのアニメーションに付けた表情（表情ごとのキーの並び）
/// </summary>
struct ExpressionClip {
	std::vector<ExpressionTrack> tracks;

	[[nodiscard]] bool IsEmpty() const;
	[[nodiscard]] const ExpressionTrack* FindTrack(std::string_view expression) const;
	[[nodiscard]] ExpressionTrack* FindTrack(std::string_view expression);
	/// <summary>
	/// 表情のキーの並びを探す（なければ作る）
	/// </summary>
	ExpressionTrack& GetOrAddTrack(const std::string& expression);
	/// <summary>
	/// まばたき（blink・blinkLeft・blinkRight）のキーがあるか（あれば、自動のまばたきを止める）
	/// </summary>
	[[nodiscard]] bool DrivesBlink() const;
};

/// <summary>
/// アニメーションを表す名前（"ファイル#アニメーションの名前"。名前が空なら、ファイルだけ。モデルのファイルのアニメーションは "#名前"）
/// </summary>
[[nodiscard]] std::string ExpressionAnimationKey(const std::string& file, const std::string& clip);
/// <summary>
/// ExpressionAnimationKey を、ファイルとアニメーションの名前に分ける
/// </summary>
void SplitExpressionAnimationKey(const std::string& key, std::string& file, std::string& clip);

/// <summary>
/// モデル 1 つ分の、アニメーションごとの表情（モデルのファイルの隣の .face.json）。
/// 同じアニメーションでも、モデルごとに違う表情にできる（同じモデルを 2 つ置けば、同じ表情）
/// </summary>
struct ExpressionTimeline {
	std::map<std::string, ExpressionClip> animations; //!< ExpressionAnimationKey ごと

	/// <summary>
	/// アニメーションに付けた表情（キーがなければ nullptr）
	/// </summary>
	[[nodiscard]] const ExpressionClip* Find(const std::string& animationKey) const;
	/// <summary>
	/// キーのないアニメーション・表情を取り除く（保存する前に。中身は変わらない）
	/// </summary>
	void RemoveEmpty();
};

/// <summary>
/// モデルのファイルの、表情のタイムラインのファイル（拡張子を ".face.json" にしたもの。"Resource/Model/Sora.vrm" → "Resource/Model/Sora.face.json"）
/// </summary>
[[nodiscard]] std::string ExpressionTimelinePathFor(const std::string& modelPath);

/// <summary>
/// JSON のテキストから読む（JSON として読めなければ false）
/// 形: { "animations": { "ファイル#名前": { "keys": [ { "time": 0.3, "expression": "happy", "weight": 1, "interp": "smooth" } ] } } }
/// </summary>
[[nodiscard]] bool ParseExpressionTimeline(std::string_view json, ExpressionTimeline& out, std::string& error);
/// <summary>
/// JSON のテキストにする（キーのないものは書かない。キーは、時間の順）
/// </summary>
[[nodiscard]] std::string WriteExpressionTimeline(const ExpressionTimeline& timeline);
/// <summary>
/// ファイルに書く（書いたら、使っているモデルも、その内容を使う）。キーが 1 つもなければ、ファイルを消す
/// </summary>
[[nodiscard]] bool SaveExpressionTimeline(const std::string& timelinePath, const ExpressionTimeline& timeline, std::string& error);

/// <summary>
/// モデルの表情のタイムライン（ファイルがなければ、空）。1 度読んだものは覚えておき、ファイルが書き換わったら読み直す。
/// エディタで編集中なら、その内容（保存する前でも、すぐに表情に出る）
/// </summary>
/// <param name="modelPath">モデルのファイルのパス</param>
[[nodiscard]] const ExpressionTimeline& GetExpressionTimeline(const std::string& modelPath);
/// <summary>
/// エディタで編集中の内容を使わせる（ClearEditingExpressionTimeline で、ファイルの内容に戻す）
/// </summary>
void SetEditingExpressionTimeline(const std::string& modelPath, const ExpressionTimeline& timeline);
void ClearEditingExpressionTimeline(const std::string& modelPath);
/// <summary>
/// タイムラインのファイルが書き換わったことを知らせる（外で書き換えたとき。次に使うときに読み直す）
/// </summary>
/// <param name="timelinePath">タイムラインのファイルのパス（.face.json）</param>
void NotifyExpressionTimelineChanged(const std::string& timelinePath);
/// <summary>
/// タイムラインのファイルが書き換わった回数（エディタが、外で書き換えたかを知る）
/// </summary>
[[nodiscard]] uint64_t GetExpressionTimelineRevision(const std::string& timelinePath);

/// <summary>
/// 表情を当てる強さを求める（PlacedModel が、毎フレーム使う）。
/// 今のアニメーションの表情と、切り替えの途中なら前のアニメーションの表情を、切り替えの割合で混ぜる。
/// どちらにもキーのない表情は、入れない（呼ぶ側の値のまま）
/// </summary>
/// <param name="current">今のアニメーションの表情（なければ nullptr）</param>
/// <param name="currentTime">今のアニメーションの中での時間</param>
/// <param name="previous">切り替えの途中の、前のアニメーションの表情（なければ nullptr）</param>
/// <param name="previousTime">前のアニメーションの中での時間</param>
/// <param name="fadeWeight">新しいほう（current）の割合（0〜1）</param>
/// <param name="baseWeight">キーのない側の、表情の強さ（詳細パネルの値など）を返す関数</param>
/// <param name="out">表情の名前と強さ</param>
template <class BaseWeight>
void EvaluateExpressionTimeline(const ExpressionClip* current, float currentTime, const ExpressionClip* previous, float previousTime,
	float fadeWeight, BaseWeight&& baseWeight, std::vector<std::pair<std::string, float>>& out) {
	out.clear();
	auto add = [&](const std::string& name) {
		for (const auto& [existing, value] : out) {
			if (existing == name) {
				return;
			}
		}
		const ExpressionTrack* now = current != nullptr ? current->FindTrack(name) : nullptr;
		const ExpressionTrack* before = previous != nullptr ? previous->FindTrack(name) : nullptr;
		const float base = baseWeight(name);
		const float nowValue = now != nullptr ? now->Evaluate(currentTime) : base;
		if (previous == nullptr) {
			out.emplace_back(name, nowValue);
			return;
		}
		const float beforeValue = before != nullptr ? before->Evaluate(previousTime) : base;
		out.emplace_back(name, beforeValue + (nowValue - beforeValue) * fadeWeight);
	};
	if (current != nullptr) {
		for (const ExpressionTrack& track : current->tracks) {
			if (!track.keys.empty()) {
				add(track.expression);
			}
		}
	}
	if (previous != nullptr) {
		for (const ExpressionTrack& track : previous->tracks) {
			if (!track.keys.empty()) {
				add(track.expression);
			}
		}
	}
}

} // namespace Engine
