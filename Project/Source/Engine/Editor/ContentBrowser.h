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
	void Initialize(TextureManager* textureManager, AudioManager* audio);

	/// <summary>
	/// 試し聞きの音を止めて、読み込んだ音を手放す（オーディオの終了より前に呼ぶ）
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
	[[nodiscard]] const Sound* GetSound(const std::string& path);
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
#endif

private:
	TextureManager* textures_ = nullptr;
	AudioManager* audio_ = nullptr;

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
	// 音の試し聞き
	std::unordered_map<std::string, Sound> sounds_;
	VoiceId previewVoice_ = kInvalidVoiceId;
	std::string previewSoundPath_;
};

} // namespace Engine
