#pragma once
#include <string>
#include <unordered_map>

#include "SoundData.h"

namespace Engine {

/// <summary>
/// 音声ファイルを読み込み、読み込んだ音声データを保持するクラス（再生は AudioManager が行う）。
/// 同じファイルは1度だけ読み込み、2回目からは保持しているものを返す。
/// Framework が1つ持ち、ゲーム（SoundPlayer）とエディタ（ContentBrowser）で共有する
/// </summary>
class SoundLoader {
public:
	SoundLoader() = default;
	~SoundLoader() = default;

	SoundLoader(const SoundLoader&) = delete;
	SoundLoader& operator=(const SoundLoader&) = delete;

	/// <summary>
	/// mp3 などの圧縮音声を読み込むための、Media Foundation を使えるようにする（失敗しても、wavは使える）
	/// </summary>
	void Initialize();

	/// <summary>
	/// 保持している音声データをすべて手放し、Media Foundation を終了する
	/// </summary>
	void Finalize();

	/// <summary>
	/// 音声ファイルを読み込み、音声データとして返す。拡張子で形式を判断する（.wav は自前で読み、mp3 などは Media Foundation で展開する）。
	/// 読み込み済みのファイルなら、読み直さずに、保持しているものを返す。
	/// ファイルが存在しない・対応していない形式の場合はログを出して nullptr を返す（失敗したことも覚え、読み込みを繰り返さない）。
	/// 長い曲（BGM）は、展開すると、数十MBになることがある（読み込みに、数百ミリ秒かかる場合がある）
	/// </summary>
	/// <param name="filePath">読み込むファイルのパス（UTF-8。"Resource/..." の形で、書き方を揃える）</param>
	[[nodiscard]] Sound Load(const std::string& filePath);

	/// <summary>
	/// 読み込み済みの音声データを返す。まだ読み込んでいなければ、読み込まずに nullptr を返す
	/// </summary>
	[[nodiscard]] Sound FindLoaded(const std::string& filePath) const;

private:
	/// <summary>
	/// ファイルから読み込む（保持しているかは見ない）。失敗した場合はログを出して nullptr を返す
	/// </summary>
	[[nodiscard]] Sound LoadFromFile(const std::string& filePath) const;

private:
	std::unordered_map<std::string, Sound> sounds_; // 読み込んだ音声（キーはパス。失敗したファイルは nullptr）
	bool mediaFoundationStarted_ = false;
};

} // namespace Engine
