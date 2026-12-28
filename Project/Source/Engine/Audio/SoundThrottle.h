#pragma once
#include <string>
#include <unordered_map>

namespace Engine {

/// <summary>
/// 効果音を鳴らすタイミングの間引き。同じ音（キー）は、最小の間隔を空けないと、鳴らせない
/// （連射の弾などで、同じ音が、重なりすぎないようにする）。音の再生には依存しない、計算だけの部分
/// </summary>
class SoundThrottle {
public:
	/// <summary>
	/// 時間を進める（毎フレーム呼ぶ）
	/// </summary>
	void Update(float deltaTime);

	/// <summary>
	/// いま鳴らしてよいか。鳴らしてよい場合は、true を返し、次に鳴らせるまでの待ち時間（minInterval）を始める
	/// </summary>
	/// <param name="key">音を区別する名前（ファイルのパスなど。空なら、常に false）</param>
	/// <param name="minInterval">同じ音を続けて鳴らす、最小の間隔（秒。0 以下なら、間引かない）</param>
	[[nodiscard]] bool TryPlay(const std::string& key, float minInterval);

	/// <summary>
	/// すべての待ち時間を、0 に戻す
	/// </summary>
	void Reset() { cooldown_.clear(); }

private:
	std::unordered_map<std::string, float> cooldown_; // 音ごとの、次に鳴らせるまでの残り時間
};

/// <summary>
/// BGM を切り替えるときの、判断
/// </summary>
enum class BgmTransition {
	kKeep,   //!< いまの曲を、そのまま続ける（同じ曲なので、最初に戻さない）
	kSwitch, //!< いまの曲を止めて、新しい曲を、最初から始める
};

/// <summary>
/// BGM を切り替える指示があったとき、そのまま続けるか、切り替えるかを決める。
/// すでに同じファイルが再生中なら、続ける（画面が切り替わっても、同じ曲なら、途切れない）
/// </summary>
/// <param name="currentPath">いま再生している曲のファイル（再生していなければ空）</param>
/// <param name="currentIsPlaying">いまの曲が、実際に再生中か</param>
/// <param name="nextPath">新しく指示された曲のファイル</param>
/// <param name="restart">true なら、同じ曲が再生中でも、最初から始め直す（ゲームをやり直したとき）</param>
[[nodiscard]] BgmTransition DecideBgmTransition(const std::string& currentPath, bool currentIsPlaying, const std::string& nextPath, bool restart = false);

} // namespace Engine
