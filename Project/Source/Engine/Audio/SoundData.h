#pragma once
#include <Windows.h>
#include <mmreg.h>
#include <memory>
#include <vector>

namespace Engine {

/// <summary>
/// 読み込んだ音声データ（波形フォーマットとバッファ）。読み込み後は変更されない
/// </summary>
struct SoundData {
	// 波形フォーマット
	WAVEFORMATEX wfex = {};
	// 波形データ本体（std::vectorが解放を管理するため手動delete不要）
	std::vector<BYTE> buffer;
};

/// <summary>
/// 音声データへの共有ハンドル。再生中のボイスもコピーを保持するため、
/// 持ち主（シーンなど）が先に手放しても、再生が終わるまでバッファは解放されない。
/// 読み込みに失敗した場合は nullptr になる
/// </summary>
using Sound = std::shared_ptr<const SoundData>;

} // namespace Engine
