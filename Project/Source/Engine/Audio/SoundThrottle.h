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

} // namespace Engine
