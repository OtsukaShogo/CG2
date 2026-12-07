#pragma once
#include <string>

namespace Engine {

/// <summary>
/// ファイルパス（UTF-8）から、読み込み済みかどうかを調べるためのキーを作る。
/// TextureManager と ModelManager で共通に使い、パスの扱いをそろえる。
/// 区切り文字（\ と /）・"./" や "../" ・大文字小文字の違いをそろえるので、
/// "Resource\\Plane.obj" と "./resource/plane.obj" は同じキーになる
/// </summary>
/// <param name="filePath">ファイルパス（UTF-8。日本語可）</param>
/// <returns>比較用のキー</returns>
[[nodiscard]] std::wstring MakeAssetKey(const std::string& filePath);

/// <summary>
/// ファイルパスを、ディレクトリとファイル名に分ける（最後の \ か / で区切る）。
/// 区切りがない場合、ディレクトリは "." になる
/// </summary>
/// <param name="filePath">ファイルパス（例: "Resource/plane.obj"）</param>
/// <param name="directoryPath">ディレクトリ（例: "Resource"）</param>
/// <param name="filename">ファイル名（例: "plane.obj"）</param>
void SplitAssetPath(const std::string& filePath, std::string& directoryPath, std::string& filename);

} // namespace Engine
