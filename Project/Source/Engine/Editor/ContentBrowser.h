#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "AssetCatalog.h"
#include "Audio/AudioManager.h"

struct ImDrawList;

namespace Engine {

class SoundLoader;
class TextureManager;

/// <summary>
/// コンテンツブラウザ（素材のフォルダ Resource の中身を見るウィンドウ）。
/// ・左にフォルダの木、右にファイルの一覧（画像はサムネイル、ほかはフォルダ・ファイルの絵）。検索と、種類での絞り込み
/// ・Ctrl+ホイールで、絵の大きさを変える。カーソルを乗せると、ファイルの情報（大きさ・解像度・音の長さ）
/// ・ダブルクリック: フォルダは開く、画像は大きく表示、音は再生・停止、ほかは Windows で関連付けたアプリで開く
/// ・ファイルは、ドラッグして、詳細パネルの素材の項目や、ビューポート（モデルを置く）へ落とせる
/// 画面は USE_IMGUI のときだけ
/// </summary>
class ContentBrowser {
public:
	static constexpr const char* kWindowName = "コンテンツ###Content";
	static constexpr const char* kPreviewWindowId = "###AssetPreview"; //!< 画像を大きく表示するウィンドウ

	ContentBrowser() = default;
	~ContentBrowser() = default;

	ContentBrowser(const ContentBrowser&) = delete;
	ContentBrowser& operator=(const ContentBrowser&) = delete;

	/// <summary>
	/// サムネイルの画像と、音の試し聞きに使うものを渡す
	/// </summary>
	void Initialize(TextureManager* textureManager, AudioManager* audio, SoundLoader* soundLoader);

	/// <summary>
	/// 試し聞きの音を止める（オーディオの終了より前に呼ぶ）
	/// </summary>
	void Finalize();

	/// <summary>
	/// 選んでいるファイル（なければ空）
	/// </summary>
	[[nodiscard]] const std::string& GetSelectedPath() const { return selectedPath_; }

	/// <summary>
	/// 見ているフォルダと、絵の大きさ（エディタの設定に保存する）
	/// </summary>
	[[nodiscard]] const std::string& GetCurrentFolder() const { return currentFolder_; }
	[[nodiscard]] float GetThumbnailSize() const { return thumbnailSize_; }
	void SetCurrentFolder(const std::string& folder);
	void SetThumbnailSize(float size);

	/// <summary>
	/// ダブルクリックしたときに開く方法を、素材の種類ごとに決める（決めていない種類は、いつもの開き方）
	/// </summary>
	void SetOpenHandler(AssetKind kind, std::function<void(const std::string& path)> handler);

	/// <summary>
	/// 何もないところを右クリックしたときのメニューに「作る」を足す（関数は、今のフォルダを受け取り、作ったファイルのパスを返す。作れなければ空）
	/// </summary>
	void AddCreateMenuItem(const std::string& label, std::function<std::string(const std::string& folder)> handler);

	/// <summary>
	/// ファイルの名前を変える・別のフォルダへ動かす関数を決める（右クリックの「名前を変える」と、フォルダへのドラッグで使う）。
	/// 関数は、前のパス・後のパスを受け取り、動かせたら true（動かせなかったら、理由を message に入れて false）
	/// </summary>
	using MoveHandler = std::function<bool(const std::string& from, const std::string& to, std::string& message)>;
	void SetMoveHandler(MoveHandler handler) { moveHandler_ = std::move(handler); }

#ifdef USE_IMGUI
	/// <summary>
	/// ウィンドウを作る（画像を大きく表示するウィンドウも）
	/// </summary>
	void Draw();
#endif

private:
	struct Item {
		std::string path;      // "Resource/UI/title.png"
		std::string name;      // "title.png"
		std::string extension; // "PNG"（大文字、点なし。フォルダは空）
		AssetKind kind = AssetKind::kOther;
		uintmax_t size = 0; // バイト（フォルダは 0）
	};

	void Rescan();
	void SelectFolder(const std::string& folder);
	[[nodiscard]] bool PassesFilter(const Item& item) const;
	void StopPreview();
	void ToggleSound(const std::string& path);
	[[nodiscard]] bool IsSoundPlaying(const std::string& path) const;
	void OpenItem(const Item& item);

#ifdef USE_IMGUI
	void DrawToolbar();
	void DrawFolderTree(const std::filesystem::path& directory);
	void DrawItems();
	void DrawItem(const Item& item, float cellWidth, float cellHeight);
	void DrawItemTooltip(const Item& item);
	void DrawIcon(ImDrawList* drawList, const Item& item, float x, float y, float size, bool playing) const;
	void DrawPreviewWindow();
	// ファイルをフォルダへ動かす（フォルダの木・一覧のフォルダに、ドラッグで落としたとき）
	void AcceptMoveDrop(const std::string& folder);
	// ファイルを動かす（動かせなかったら、理由を出す）
	void RequestMove(const std::string& from, const std::string& to);
	void DrawRenamePopup();
	void DrawMoveErrorPopup();
#endif

private:
	TextureManager* textures_ = nullptr;
	AudioManager* audio_ = nullptr;
	SoundLoader* soundLoader_ = nullptr; // 読み込んだ音は、ゲームと共有する

	std::string currentFolder_ = AssetCatalog::kRootDirectory; // 今見ているフォルダ
	std::vector<Item> items_;   // 今見ているフォルダの中身（検索しているときは、Resource の中のすべて）
	double lastScanTime_ = -1000.0;
	std::string scannedFilter_; // 前に探したときの検索の文字（変わったら探し直す）
	std::string scannedFolder_;

	char filter_[64] = {};
	int kindFilter_ = 0;          // 0: すべて、1〜: AssetKind（kFolder を除く）
	float thumbnailSize_ = 72.0f; // 絵の大きさ（ピクセル。Ctrl+ホイールで変える）
	int thumbnailLoadsThisFrame_ = 0;

	std::string selectedPath_;
	bool openFolderRequested_ = false;
	std::string openFolderPath_;

	// 画像を大きく表示するウィンドウ
	bool previewOpen_ = false;
	bool previewFocusRequested_ = false;
	bool previewActualSize_ = false; // 等倍で表示する（false なら、ウィンドウに合わせる）
	std::string previewImagePath_;

	// 開き方・作るメニュー
	std::unordered_map<int, std::function<void(const std::string&)>> openHandlers_;
	struct CreateMenuItem {
		std::string label;
		std::function<std::string(const std::string&)> handler;
	};
	std::vector<CreateMenuItem> createMenuItems_;
	// 名前を変える・動かす
	MoveHandler moveHandler_;
	bool renameRequested_ = false;
	std::string renamePath_;
	char renameBuffer_[128] = {};
	bool moveErrorRequested_ = false;
	std::string moveError_;
	// 音の試し聞き
	VoiceId previewVoice_ = kInvalidVoiceId;
	std::string previewSoundPath_;
};

} // namespace Engine
