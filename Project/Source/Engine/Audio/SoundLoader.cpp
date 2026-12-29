#include "SoundLoader.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>

#include <wrl/client.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>

#include "Core/ConvertString.h"
#include "Core/DebugUtil.h"
#include "Core/UniqueResource.h"

#pragma comment(lib,"mfplat.lib")
#pragma comment(lib,"mfreadwrite.lib")
#pragma comment(lib,"mfuuid.lib")

namespace Engine {

namespace {

	/// <summary>
	/// wavファイルのチャンクヘッダ（ID・サイズ）
	/// </summary>
	struct ChunkHeader {
		char id[4];    // チャンク毎のID
		uint32_t size; // チャンクサイズ
	};

	bool IsChunk(const ChunkHeader& header, const char* id) {
		return std::memcmp(header.id, id, 4) == 0;
	}

	/// <summary>
	/// wavファイルを読み込む。RIFF/WAVEを確認し、"fmt "と"data"が見つかるまでチャンクを読み飛ばしながら進める
	/// （JUNK・LISTなどの余分なチャンクが挟まっていてもよい）。
	/// 失敗した場合は false を返し、理由を errorMessage に入れる
	/// </summary>
	bool ReadWaveFile(const std::string& filePath, SoundData& out, std::string& errorMessage) {
		std::ifstream file(std::filesystem::path(ConvertString(filePath)), std::ios_base::binary);
		if (!file.is_open()) {
			errorMessage = "ファイルを開けません";
			return false;
		}

		// RIFFヘッダー（"RIFF" + 全体サイズ + "WAVE"）
		ChunkHeader riff{};
		char waveType[4]{};
		file.read(reinterpret_cast<char*>(&riff), sizeof(riff));
		file.read(waveType, sizeof(waveType));
		if (!file || !IsChunk(riff, "RIFF") || std::memcmp(waveType, "WAVE", 4) != 0) {
			errorMessage = "wavファイルではありません";
			return false;
		}

		bool hasFormat = false;
		ChunkHeader header{};
		while (file.read(reinterpret_cast<char*>(&header), sizeof(header))) {
			if (IsChunk(header, "fmt ")) {
				if (header.size < 16) {
					errorMessage = "fmtチャンクが不正です";
					return false;
				}
				// 拡張部分があっても、WAVEFORMATEXに収まる分だけ読んで残りは読み飛ばす
				uint32_t readSize = (std::min)(header.size, static_cast<uint32_t>(sizeof(WAVEFORMATEX)));
				out.wfex = {};
				file.read(reinterpret_cast<char*>(&out.wfex), readSize);
				file.seekg(static_cast<std::streamoff>(header.size - readSize + (header.size & 1)), std::ios_base::cur);
				if (!file) {
					errorMessage = "fmtチャンクを読み込めません";
					return false;
				}
				if (out.wfex.wFormatTag != WAVE_FORMAT_PCM && out.wfex.wFormatTag != WAVE_FORMAT_IEEE_FLOAT) {
					errorMessage = "非対応のwav形式です（PCM/Floatのみ対応）";
					return false;
				}
				hasFormat = true;
			} else if (IsChunk(header, "data")) {
				if (!hasFormat) {
					errorMessage = "fmtチャンクがdataより前にありません";
					return false;
				}
				out.buffer.resize(header.size);
				file.read(reinterpret_cast<char*>(out.buffer.data()), header.size);
				if (!file) {
					errorMessage = "波形データを読み込めません";
					return false;
				}
				return true;
			} else {
				// 不要なチャンクは読み飛ばす（チャンクは偶数バイト境界に揃えられる）
				file.seekg(static_cast<std::streamoff>(header.size + (header.size & 1)), std::ios_base::cur);
			}
		}

		errorMessage = "dataチャンクが見つかりません";
		return false;
	}

	/// <summary>
	/// Media Foundation で、mp3 などの圧縮音声を、PCM に展開して読み込む。
	/// 失敗した場合は false を返し、理由を errorMessage に入れる
	/// </summary>
	bool ReadWithMediaFoundation(const std::string& filePath, SoundData& out, std::string& errorMessage) {
		using Microsoft::WRL::ComPtr;

		const std::wstring widePath = ConvertString(filePath);
		if (!std::filesystem::exists(std::filesystem::path(widePath))) {
			errorMessage = "ファイルを開けません";
			return false;
		}

		ComPtr<IMFSourceReader> reader;
		HRESULT hr = MFCreateSourceReaderFromURL(widePath.c_str(), nullptr, &reader);
		if (FAILED(hr)) {
			errorMessage = "音声ファイルを開けません（非対応の形式の可能性があります）";
			return false;
		}

		// 出力を、PCM に指定する（圧縮形式は、デコーダーが展開してくれる）
		ComPtr<IMFMediaType> requested;
		MFCreateMediaType(&requested);
		requested->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
		requested->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
		hr = reader->SetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), nullptr, requested.Get());
		if (FAILED(hr)) {
			errorMessage = "PCMへの変換を設定できません";
			return false;
		}

		// 実際に決まった出力形式（サンプリング周波数・チャンネル数など）を取得する
		ComPtr<IMFMediaType> actual;
		hr = reader->GetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), &actual);
		if (FAILED(hr)) {
			errorMessage = "出力形式を取得できません";
			return false;
		}
		WAVEFORMATEX* rawFormat = nullptr;
		UINT32 formatSize = 0;
		hr = MFCreateWaveFormatExFromMFMediaType(actual.Get(), &rawFormat, &formatSize);
		const UniqueCoTaskMem<WAVEFORMATEX> format(rawFormat); // 途中で抜けても、自動で解放される
		if (FAILED(hr) || !format) {
			errorMessage = "波形フォーマットを取得できません";
			return false;
		}
		out.wfex = {};
		std::memcpy(&out.wfex, format.get(), (std::min)(static_cast<size_t>(formatSize), sizeof(WAVEFORMATEX)));
		if (out.wfex.wFormatTag != WAVE_FORMAT_PCM && out.wfex.wFormatTag != WAVE_FORMAT_IEEE_FLOAT) {
			errorMessage = "非対応の出力形式です";
			return false;
		}

		// 末尾まで、サンプルを順に読んで、つなげる
		out.buffer.clear();
		for (;;) {
			DWORD flags = 0;
			ComPtr<IMFSample> sample;
			hr = reader->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), 0, nullptr, &flags, nullptr, &sample);
			if (FAILED(hr)) {
				errorMessage = "音声データの読み込みに失敗しました";
				return false;
			}
			if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
				break;
			}
			if (!sample) {
				continue; // ストリームの切れ目など。次を読む
			}
			ComPtr<IMFMediaBuffer> buffer;
			if (FAILED(sample->ConvertToContiguousBuffer(&buffer))) {
				continue;
			}
			BYTE* data = nullptr;
			DWORD length = 0;
			if (SUCCEEDED(buffer->Lock(&data, nullptr, &length))) {
				out.buffer.insert(out.buffer.end(), data, data + length);
				buffer->Unlock();
			}
		}

		if (out.buffer.empty()) {
			errorMessage = "音声データが空です";
			return false;
		}
		return true;
	}

	/// <summary>
	/// 拡張子（小文字、ドット付き）を求める
	/// </summary>
	std::string GetLowerExtension(const std::string& filePath) {
		std::string extension = std::filesystem::path(ConvertString(filePath)).extension().string();
		std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return extension;
	}

} // namespace

void SoundLoader::Initialize() {
	mediaFoundationStarted_ = SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE));
	if (!mediaFoundationStarted_) {
		DebugUtil::Log("[SoundLoader] Media Foundationを初期化できません。mp3は読み込めません\n");
	}
}

void SoundLoader::Finalize() {
	sounds_.clear();

	if (mediaFoundationStarted_) {
		MFShutdown();
		mediaFoundationStarted_ = false;
	}
}

Sound SoundLoader::Load(const std::string& filePath) {
	if (filePath.empty()) {
		return nullptr;
	}
	auto it = sounds_.find(filePath);
	if (it != sounds_.end()) {
		return it->second;
	}
	Sound sound = LoadFromFile(filePath);
	sounds_[filePath] = sound; // 失敗（nullptr）も覚えておく（毎回、読み込みを試さないように）
	return sound;
}

Sound SoundLoader::FindLoaded(const std::string& filePath) const {
	auto it = sounds_.find(filePath);
	return it == sounds_.end() ? nullptr : it->second;
}

Sound SoundLoader::LoadFromFile(const std::string& filePath) const {
	// wav は自前で読む。それ以外（mp3 など）は、Media Foundation で PCM に展開する
	const bool isWave = GetLowerExtension(filePath) == ".wav";
	if (!isWave && !mediaFoundationStarted_) {
		DebugUtil::Log("[SoundLoader] Media Foundationが使えないため、読み込めません: " + filePath + "\n");
		return nullptr;
	}

	auto soundData = std::make_shared<SoundData>();
	std::string errorMessage;
	const bool succeeded = isWave
		? ReadWaveFile(filePath, *soundData, errorMessage)
		: ReadWithMediaFoundation(filePath, *soundData, errorMessage);
	if (!succeeded) {
		DebugUtil::Log("[SoundLoader] 音声の読み込みに失敗しました (" + errorMessage + "): " + filePath + "\n");
		return nullptr;
	}
	return soundData;
}

} // namespace Engine
