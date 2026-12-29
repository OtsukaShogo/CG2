#pragma once
#include <Windows.h>
#include <combaseapi.h>
#include <memory>

namespace Engine {

/// <summary>
/// HANDLE を CloseHandle で閉じる（UniqueHandle の解放の処理）
/// </summary>
struct HandleCloser {
	using pointer = HANDLE;
	void operator()(HANDLE handle) const noexcept {
		if (handle != INVALID_HANDLE_VALUE) { // CreateFile の失敗は、nullptr ではなく INVALID_HANDLE_VALUE
			CloseHandle(handle);
		}
	}
};

/// <summary>
/// 自動で閉じる HANDLE（イベント・タイマー・ファイルなど）
/// </summary>
using UniqueHandle = std::unique_ptr<HANDLE, HandleCloser>;

/// <summary>
/// CoTaskMemFree で解放する（UniqueCoTaskMem の解放の処理）
/// </summary>
struct CoTaskMemDeleter {
	void operator()(void* memory) const noexcept { CoTaskMemFree(memory); }
};

/// <summary>
/// 自動で解放する、Windows の関数が CoTaskMemAlloc で確保したメモリ
/// </summary>
template <class T>
using UniqueCoTaskMem = std::unique_ptr<T, CoTaskMemDeleter>;

} // namespace Engine
