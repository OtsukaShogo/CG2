#pragma once
#include <filesystem>
#include <string>
#include <utility>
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

/// <summary>
/// ファイルと一緒に動かす、設定のファイル（同じ名前で、拡張子が ".face.json"（表情のタイムライン）・".spring.json"（揺れものの設定）のもの）。
/// あるものだけを返す
/// </summary>
[[nodiscard]] std::vector<std::string> CompanionFilesOf(const std::string& pathString);

/// <summary>
/// ファイルの名前を変える・別のフォルダへ動かす。一緒に動かす設定のファイル（CompanionFilesOf）も、同じ名前で動かす。
/// 動かした先に同じ名前のファイルがあれば、何もせずに false
/// </summary>
/// <param name="from">動かすファイル</param>
/// <param name="to">動かした後のパス</param>
/// <param name="moved">動かしたファイル（前のパス・後のパス）を足す</param>
/// <param name="error">動かせなかった理由</param>
bool MoveWithCompanions(const std::string& from, const std::string& to, std::vector<std::pair<std::string, std::string>>& moved, std::string& error);

/// <summary>
/// フォルダの中の .json の、パスの書いてあるところ（"from" / "from#..."）を、to に書き換える（シーンの配置・上書き・アニメーションの切り替え・表情のタイムラインなど）
/// </summary>
/// <returns>書き換えたファイルの数</returns>
int ReplacePathInJsonFiles(const std::string& directory, const std::string& from, const std::string& to);

} // namespace AssetCatalog

} // namespace Engine
