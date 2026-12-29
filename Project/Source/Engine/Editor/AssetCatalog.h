#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace Engine {

/// <summary>
/// 素材（アセット）の種類。ファイルの拡張子で決める
/// </summary>
enum class AssetKind {
	kAny,     //!< 種類を問わない（絞り込みなし）
	kFolder,  //!< フォルダ
	kModel,   //!< モデル（.obj .gltf .glb .vrm）
	kAnimation, //!< アニメーション（.vrma）
	kAnimationController, //!< アニメーションの切り替えの設定（.controller.json）
	kTexture, //!< 画像（.png .jpg .jpeg .bmp .dds）
	kSound,   //!< 音（.wav .mp3）
	kJson,    //!< データ（.json）
	kShader,  //!< シェーダー（.hlsl .hlsli）
	kOther,   //!< そのほか
};

/// <summary>
/// 素材のファイルを探すための関数（コンテンツブラウザと、詳細パネルの素材の項目で使う）。
/// パスは "Resource/UI/title.png" のように、実行時の作業フォルダからの、"/" 区切りの UTF-8 の文字列で扱う
/// </summary>
namespace AssetCatalog {

inline constexpr const char* kRootDirectory = "Resource"; //!< 素材を置くフォルダ
inline constexpr const char* kDragPayloadType = "CG2_ASSET"; //!< ImGui のドラッグで渡すときの種類（中身は、パスの文字列。末尾の 0 を含む）

/// <summary>
/// ファイルの種類（拡張子で決める。フォルダは kFolder）
/// </summary>
[[nodiscard]] AssetKind KindOf(const std::filesystem::path& path);

/// <summary>
/// 種類の名前（エディタの表示用）
/// </summary>
[[nodiscard]] const char* KindName(AssetKind kind);

/// <summary>
/// 種類の短い名前（アイコンの文字。"OBJ" など）
/// </summary>
[[nodiscard]] const char* KindBadge(AssetKind kind);

/// <summary>
/// パスを、"/" 区切りの UTF-8 の文字列にする
/// </summary>
[[nodiscard]] std::string ToPathString(const std::filesystem::path& path);

/// <summary>
/// UTF-8 の文字列から、パスを作る（日本語のファイル名も扱えるように）
/// </summary>
[[nodiscard]] std::filesystem::path ToPath(const std::string& pathString);

/// <summary>
/// 素材のフォルダの中から、指定した種類のファイルをすべて探す（名前の順）
/// </summary>
[[nodiscard]] std::vector<std::string> List(AssetKind kind);

/// <summary>
/// ファイル名（フォルダを除いた部分）
/// </summary>
[[nodiscard]] std::string FileNameOf(const std::string& pathString);

} // namespace AssetCatalog

} // namespace Engine
