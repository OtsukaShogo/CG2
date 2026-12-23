#pragma once
#include <cstdint>

namespace Engine {

/// <summary>
/// CameraManager に登録したカメラを指すハンドル（値としてコピーして持ち回る）。
/// カメラを削除したあとに古いハンドルを使っても、CameraManager::GetCamera が nullptr を返すので、安全に気付ける
/// </summary>
struct CameraHandle {
	uint32_t index = 0;      //!< CameraManager 内の登録場所
	uint32_t generation = 0; //!< その登録場所を何回使ったか（削除後の使い回しと区別する。0 は無効）

	/// <summary>
	/// 何かのカメラを指しているか（削除済みかどうかは、CameraManager::GetCamera で確かめる）
	/// </summary>
	[[nodiscard]] bool IsValid() const { return generation != 0; }

	bool operator==(const CameraHandle&) const = default;
};

} // namespace Engine
