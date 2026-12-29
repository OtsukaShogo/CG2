#pragma once
#include <string>

namespace Engine {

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
