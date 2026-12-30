#include "ContentBrowser.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <system_error>

#include "Audio/SoundLoader.h"
#include "Graphics/TextureManager.h"
#include "Core/ImGuiManager.h" // ImGui を使う箇所は、ImGuiManager.h をインクルードする

#if defined(USE_IMGUI) && defined(_WIN32)
#include <Windows.h>
#include <shellapi.h>
#pragma comment(lib, "Shell32.lib")
#endif

namespace Engine {

namespace {

constexpr double kRescanInterval = 1.5;       // フォルダの中を探し直す間隔（秒。ファイルが増えたり消えたりしたのに気付くため）
constexpr int kMaxThumbnailLoadsPerFrame = 4; // 1フレームに読み込むサムネイルの数（一度に多く読んで止まらないように）
constexpr float kMinThumbnailSize = 40.0f;
constexpr float kMaxThumbnailSize = 200.0f;
constexpr float kThumbnailSizeStep = 8.0f; // Ctrl+ホイール1回で変える大きさ

std::string ToLower(std::string text) {
	for (char& c : text) {
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	return text;
}

std::string FormatSize(uintmax_t bytes) {
	char buffer[32];
	if (bytes >= 1024u * 1024u) {
		snprintf(buffer, sizeof(buffer), "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
	} else if (bytes >= 1024u) {
		snprintf(buffer, sizeof(buffer), "%.1f KB", static_cast<double>(bytes) / 1024.0);
	} else {
		snprintf(buffer, sizeof(buffer), "%u B", static_cast<unsigned>(bytes));
	}
	return buffer;
}

// 拡張子（大文字・点なし）: "Resource/a.png" → "PNG"
std::string UpperExtensionOf(const std::string& name) {
	const size_t dot = name.find_last_of('.');
	if (dot == std::string::npos || dot + 1 >= name.size()) {
		return std::string();
	}
	std::string extension = name.substr(dot + 1);
	for (char& c : extension) {
		c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
	}
	return extension;
}

// 絞り込みの選択肢（0 は「すべて」）
constexpr AssetKind kKindFilters[] = { AssetKind::kAny, AssetKind::kModel, AssetKind::kAnimation, AssetKind::kAnimationController, AssetKind::kTexture, AssetKind::kSound, AssetKind::kJson, AssetKind::kShader, AssetKind::kOther };
constexpr int kKindFilterCount = static_cast<int>(sizeof(kKindFilters) / sizeof(kKindFilters[0]));

#ifdef USE_IMGUI

// 種類ごとの色（ファイルの絵の、拡張子の帯と中の絵）
ImU32 KindColor(AssetKind kind) {
	switch (kind) {
	case AssetKind::kModel: return IM_COL32(232, 142, 62, 255);
	case AssetKind::kAnimation: return IM_COL32(214, 96, 150, 255);
	case AssetKind::kAnimationController: return IM_COL32(170, 110, 220, 255);
	case AssetKind::kTexture: return IM_COL32(76, 156, 222, 255);
	case AssetKind::kSound: return IM_COL32(62, 170, 100, 255);
	case AssetKind::kJson: return IM_COL32(214, 172, 48, 255);
	case AssetKind::kShader: return IM_COL32(124, 112, 220, 255);
	default: return IM_COL32(128, 138, 148, 255);
	}
}

// 色を明るく・暗くする（factor > 1 で明るく）
ImU32 Shade(ImU32 color, float factor) {
	ImVec4 c = ImGui::ColorConvertU32ToFloat4(color);
	c.x = (std::min)(1.0f, c.x * factor);
	c.y = (std::min)(1.0f, c.y * factor);
	c.z = (std::min)(1.0f, c.z * factor);
	return ImGui::ColorConvertFloat4ToU32(c);
}

// 文字を、中心に合わせて書く（大きさ指定）
void AddCenteredText(ImDrawList* drawList, float fontSize, const ImVec2& center, ImU32 color, const char* text) {
	ImFont* font = ImGui::GetFont();
	const ImVec2 size = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text);
	drawList->AddText(font, fontSize, ImVec2(center.x - size.x * 0.5f, center.y - size.y * 0.5f), color, text);
}

// 幅に収まらない名前は、後ろを "..." にする
std::string FitText(const std::string& text, float maxWidth) {
	if (ImGui::CalcTextSize(text.c_str()).x <= maxWidth) {
		return text;
	}
	const float dotsWidth = ImGui::CalcTextSize("...").x;
	std::string result = text;
	while (!result.empty()) {
		// UTF-8 の1文字分を消す（続きのバイト 10xxxxxx も一緒に）
		do {
			result.pop_back();
		} while (!result.empty() && (static_cast<unsigned char>(result.back()) & 0xC0) == 0x80);
		if (!result.empty() && (static_cast<unsigned char>(result.back()) & 0xC0) == 0xC0) {
			result.pop_back(); // 1文字の先頭のバイトだけが残った
		}
		if (ImGui::CalcTextSize(result.c_str()).x + dotsWidth <= maxWidth) {
			break;
		}
	}
	return result + "...";
}

// 透明な部分が分かるよう、市松模様を敷く
void DrawCheckerboard(ImDrawList* drawList, const ImVec2& rectMin, const ImVec2& rectMax, float cell) {
	drawList->AddRectFilled(rectMin, rectMax, IM_COL32(92, 96, 100, 255));
	drawList->PushClipRect(rectMin, rectMax, true);
	int row = 0;
	for (float y = rectMin.y; y < rectMax.y; y += cell, ++row) {
		for (float x = rectMin.x + ((row % 2) != 0 ? cell : 0.0f); x < rectMax.x; x += cell * 2.0f) {
			drawList->AddRectFilled(ImVec2(x, y), ImVec2(x + cell, y + cell), IM_COL32(120, 124, 128, 255));
		}
	}
	drawList->PopClipRect();
}

#endif

} // namespace

void ContentBrowser::Initialize(TextureManager* textureManager, AudioManager* audio, SoundLoader* soundLoader) {
	textures_ = textureManager;
	audio_ = audio;
	soundLoader_ = soundLoader;
}

void ContentBrowser::Finalize() {
	StopPreview();
	audio_ = nullptr;
	soundLoader_ = nullptr;
	textures_ = nullptr;
}

void ContentBrowser::StopPreview() {
	if (audio_ != nullptr && previewVoice_ != kInvalidVoiceId) {
		audio_->Stop(previewVoice_);
	}
	previewVoice_ = kInvalidVoiceId;
	previewSoundPath_.clear();
}

bool ContentBrowser::IsSoundPlaying(const std::string& path) const {
	return audio_ != nullptr && previewSoundPath_ == path && audio_->IsPlaying(previewVoice_);
}

void ContentBrowser::ToggleSound(const std::string& path) {
	if (IsSoundPlaying(path)) {
		StopPreview(); // 鳴っている音をもう一度: 止める
		return;
	}
	StopPreview(); // ほかの音が鳴っていれば、止めてから
	if (audio_ == nullptr || soundLoader_ == nullptr) {
		return;
	}
	if (const Sound sound = soundLoader_->Load(path)) {
		PlayParams params;
		params.playWhilePaused = true; // ゲームを止めていても、試し聞きできる
		previewVoice_ = audio_->Play(sound, params);
		previewSoundPath_ = path;
	}
}

void ContentBrowser::SetOpenHandler(AssetKind kind, std::function<void(const std::string& path)> handler) {
	openHandlers_[static_cast<int>(kind)] = std::move(handler);
}

void ContentBrowser::AddCreateMenuItem(const std::string& label, std::function<std::string(const std::string& folder)> handler) {
	createMenuItems_.push_back({ label, std::move(handler) });
}

void ContentBrowser::OpenItem(const Item& item) {
	if (const auto it = openHandlers_.find(static_cast<int>(item.kind)); it != openHandlers_.end() && it->second) {
		it->second(item.path);
		return;
	}
	switch (item.kind) {
	case AssetKind::kFolder:
		openFolderRequested_ = true; // 一覧を描き終えてから移る
		openFolderPath_ = item.path;
		break;
	case AssetKind::kTexture:
		previewImagePath_ = item.path;
		previewOpen_ = true;
		previewFocusRequested_ = true;
		break;
	case AssetKind::kSound:
		ToggleSound(item.path);
		break;
	default: {
#if defined(USE_IMGUI) && defined(_WIN32)
		// そのほか: エクスプローラーでダブルクリックしたときと同じく、関連付けたアプリで開く
		std::error_code ec;
		const std::wstring full = std::filesystem::absolute(AssetCatalog::ToPath(item.path), ec).make_preferred().wstring();
		ShellExecuteW(nullptr, L"open", full.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#endif
		break;
	}
	}
}

void ContentBrowser::SetCurrentFolder(const std::string& folder) {
	// Resource の中のフォルダだけ（ないフォルダなら、探し直すときに Resource に戻る）
	if (folder == AssetCatalog::kRootDirectory || folder.rfind(std::string(AssetCatalog::kRootDirectory) + "/", 0) == 0) {
		SelectFolder(folder);
	}
}

void ContentBrowser::SetThumbnailSize(float size) {
	thumbnailSize_ = std::clamp(size, kMinThumbnailSize, kMaxThumbnailSize);
}

void ContentBrowser::SelectFolder(const std::string& folder) {
	currentFolder_ = folder;
	lastScanTime_ = -1000.0; // すぐ探し直す
}

bool ContentBrowser::PassesFilter(const Item& item) const {
	const AssetKind kind = kKindFilters[kindFilter_];
	if (kind != AssetKind::kAny && item.kind != AssetKind::kFolder && item.kind != kind) {
		return false;
	}
	if (filter_[0] != '\0') {
		return item.kind != AssetKind::kFolder && ToLower(item.name).find(ToLower(filter_)) != std::string::npos;
	}
	return true;
}

void ContentBrowser::Rescan() {
	items_.clear();
	std::error_code ec;
	auto addItem = [&](const std::filesystem::directory_entry& entry) {
		Item item;
		item.path = AssetCatalog::ToPathString(entry.path());
		item.name = AssetCatalog::FileNameOf(item.path);
		item.kind = AssetCatalog::KindOf(entry.path());
		item.extension = item.kind == AssetKind::kFolder ? std::string() : UpperExtensionOf(item.name);
		item.size = item.kind == AssetKind::kFolder ? 0 : entry.file_size(ec);
		items_.push_back(std::move(item));
	};

	if (filter_[0] != '\0') {
		// 検索しているとき: Resource の中のすべてのファイルから探す
		const std::filesystem::path root = AssetCatalog::ToPath(AssetCatalog::kRootDirectory);
		for (auto it = std::filesystem::recursive_directory_iterator(root, std::filesystem::directory_options::skip_permission_denied, ec);
			!ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
			if (it->is_regular_file(ec)) {
				addItem(*it);
			}
		}
	} else {
		const std::filesystem::path folder = AssetCatalog::ToPath(currentFolder_);
		if (!std::filesystem::is_directory(folder, ec)) {
			currentFolder_ = AssetCatalog::kRootDirectory; // 消えたフォルダを見ていた
		}
		for (auto it = std::filesystem::directory_iterator(AssetCatalog::ToPath(currentFolder_), ec);
			!ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
			addItem(*it);
		}
	}
	// フォルダが先、その中は名前の順
	std::sort(items_.begin(), items_.end(), [](const Item& a, const Item& b) {
		const bool aFolder = a.kind == AssetKind::kFolder;
		const bool bFolder = b.kind == AssetKind::kFolder;
		if (aFolder != bFolder) {
			return aFolder;
		}
		return ToLower(a.name) < ToLower(b.name);
	});
}

#ifdef USE_IMGUI

void ContentBrowser::Draw() {
	if (ImGui::Begin(kWindowName)) {
		// 一定の間隔・フォルダや検索を変えたときに、探し直す
		const double now = ImGui::GetTime();
		if (now - lastScanTime_ >= kRescanInterval || scannedFilter_ != filter_ || scannedFolder_ != currentFolder_) {
			Rescan();
			lastScanTime_ = now;
			scannedFilter_ = filter_;
			scannedFolder_ = currentFolder_;
		}
		thumbnailLoadsThisFrame_ = 0;

		DrawToolbar();
		ImGui::Separator();

		// 左: フォルダの木 / 右: ファイルの一覧
		const float treeWidth = 200.0f;
		if (ImGui::BeginChild("##tree", ImVec2(treeWidth, 0.0f), ImGuiChildFlags_ResizeX | ImGuiChildFlags_Borders)) {
			DrawFolderTree(AssetCatalog::ToPath(AssetCatalog::kRootDirectory));
		}
		ImGui::EndChild();
		ImGui::SameLine();
		// Ctrl を押している間は、ホイールで一覧を動かさない（大きさを変えるのに使う）
		const ImGuiWindowFlags itemsFlags = ImGui::GetIO().KeyCtrl ? ImGuiWindowFlags_NoScrollWithMouse : ImGuiWindowFlags_None;
		if (ImGui::BeginChild("##items", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None, itemsFlags)) {
			DrawItems();
		}
		ImGui::EndChild();

		// 一覧の中でダブルクリックしたフォルダへ移る（一覧を描き終えてから。描いている途中に中身を変えないように）
		if (openFolderRequested_) {
			openFolderRequested_ = false;
			filter_[0] = '\0';
			SelectFolder(openFolderPath_);
		}
	}
	ImGui::End();

	DrawRenamePopup();
	DrawMoveErrorPopup();
	DrawPreviewWindow();
}

void ContentBrowser::AcceptMoveDrop(const std::string& folder) {
	if (!moveHandler_ || !ImGui::BeginDragDropTarget()) {
		return;
	}
	if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(AssetCatalog::kDragPayloadType)) {
		const std::string from(static_cast<const char*>(payload->Data));
		const std::string to = folder + "/" + AssetCatalog::FileNameOf(from);
		if (to != from) {
			RequestMove(from, to);
		}
	}
	ImGui::EndDragDropTarget();
}

void ContentBrowser::RequestMove(const std::string& from, const std::string& to) {
	std::string message;
	if (moveHandler_(from, to, message)) {
		selectedPath_ = to;
		lastScanTime_ = -1000.0; // すぐに探し直す
		return;
	}
	moveError_ = message;
	moveErrorRequested_ = true;
}

void ContentBrowser::DrawRenamePopup() {
	if (renameRequested_) {
		ImGui::OpenPopup("名前を変える###ContentBrowserRename");
		renameRequested_ = false;
	}
	if (!ImGui::BeginPopupModal("名前を変える###ContentBrowserRename", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		return;
	}
	ImGui::Text("%s", renamePath_.c_str());
	if (ImGui::IsWindowAppearing()) {
		ImGui::SetKeyboardFocusHere();
	}
	ImGui::SetNextItemWidth(320.0f);
	const bool entered = ImGui::InputText("##name", renameBuffer_, sizeof(renameBuffer_), ImGuiInputTextFlags_EnterReturnsTrue);
	ImGui::TextDisabled("表情のタイムライン（.face.json）・揺れものの設定（.spring.json）も一緒に変え、\nシーン・設定の中のパスも書き換えます");
	const std::string name = renameBuffer_;
	const bool valid = !name.empty() && name.find_first_of("/\\:*?\"<>|") == std::string::npos;
	ImGui::BeginDisabled(!valid);
	if (ImGui::Button("変える") || (entered && valid)) {
		const size_t slash = renamePath_.find_last_of('/');
		const std::string folder = slash == std::string::npos ? std::string() : renamePath_.substr(0, slash + 1);
		const std::string to = folder + name;
		ImGui::CloseCurrentPopup();
		if (to != renamePath_) {
			RequestMove(renamePath_, to);
		}
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("やめる")) {
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}

void ContentBrowser::DrawMoveErrorPopup() {
	if (moveErrorRequested_) {
		ImGui::OpenPopup("動かせません###ContentBrowserMoveError");
		moveErrorRequested_ = false;
	}
	if (!ImGui::BeginPopupModal("動かせません###ContentBrowserMoveError", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		return;
	}
	ImGui::TextUnformatted(moveError_.c_str());
	if (ImGui::Button("閉じる")) {
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}

void ContentBrowser::DrawToolbar() {
	// 上のフォルダへ / 今のフォルダ（パンくず）/ 検索 / 種類
	const bool atRoot = currentFolder_ == AssetCatalog::kRootDirectory;
	ImGui::BeginDisabled(atRoot);
	if (ImGui::ArrowButton("##up", ImGuiDir_Up)) {
		const size_t slash = currentFolder_.find_last_of('/');
		SelectFolder(slash == std::string::npos ? std::string(AssetCatalog::kRootDirectory) : currentFolder_.substr(0, slash));
	}
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
		ImGui::SetTooltip("上のフォルダへ");
	}

	// パンくず: Resource > UI > ... （押すと、そのフォルダへ）
	std::string accumulated;
	size_t start = 0;
	while (start <= currentFolder_.size()) {
		size_t slash = currentFolder_.find('/', start);
		if (slash == std::string::npos) {
			slash = currentFolder_.size();
		}
		const std::string part = currentFolder_.substr(start, slash - start);
		accumulated += (accumulated.empty() ? "" : "/") + part;
		ImGui::SameLine();
		const std::string target = accumulated;
		ImGui::PushID(static_cast<int>(start));
		if (ImGui::SmallButton(part.c_str())) {
			SelectFolder(target);
		}
		ImGui::PopID();
		if (slash < currentFolder_.size()) {
			ImGui::SameLine(0.0f, 2.0f);
			ImGui::TextDisabled(">");
		}
		start = slash + 1;
	}

	ImGui::SameLine(0.0f, 24.0f);
	ImGui::SetNextItemWidth(180.0f);
	ImGui::InputTextWithHint("##search", "検索（すべてのフォルダ）", filter_, sizeof(filter_));
	ImGui::SameLine();
	ImGui::SetNextItemWidth(110.0f);
	if (ImGui::BeginCombo("##kind", AssetCatalog::KindName(kKindFilters[kindFilter_]))) {
		for (int i = 0; i < kKindFilterCount; ++i) {
			if (ImGui::Selectable(AssetCatalog::KindName(kKindFilters[i]), i == kindFilter_)) {
				kindFilter_ = i;
			}
		}
		ImGui::EndCombo();
	}
	ImGui::SameLine();
	ImGui::TextDisabled("Ctrl+ホイールで大きさ");
}

void ContentBrowser::DrawFolderTree(const std::filesystem::path& directory) {
	std::error_code ec;
	const std::string path = AssetCatalog::ToPathString(directory);
	// 子のフォルダを集める
	std::vector<std::filesystem::path> children;
	for (auto it = std::filesystem::directory_iterator(directory, ec); !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
		if (it->is_directory(ec)) {
			children.push_back(it->path());
		}
	}
	std::sort(children.begin(), children.end());

	ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_SpanAvailWidth;
	if (children.empty()) {
		flags |= ImGuiTreeNodeFlags_Leaf;
	}
	if (path == currentFolder_) {
		flags |= ImGuiTreeNodeFlags_Selected;
	}
	if (path == AssetCatalog::kRootDirectory || currentFolder_.rfind(path + "/", 0) == 0) {
		ImGui::SetNextItemOpen(true, ImGuiCond_Once); // 今のフォルダまでは、開いておく
	}
	const bool open = ImGui::TreeNodeEx(path.c_str(), flags, "%s", AssetCatalog::FileNameOf(path).c_str());
	AcceptMoveDrop(path); // ファイルを落とすと、このフォルダへ動かす
	if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
		filter_[0] = '\0';
		SelectFolder(path);
	}
	if (open) {
		for (const std::filesystem::path& child : children) {
			DrawFolderTree(child);
		}
		ImGui::TreePop();
	}
}

void ContentBrowser::DrawItems() {
	// Ctrl+ホイール: 絵の大きさを変える
	const ImGuiIO& io = ImGui::GetIO();
	if (io.KeyCtrl && io.MouseWheel != 0.0f && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows)) {
		thumbnailSize_ = std::clamp(thumbnailSize_ + io.MouseWheel * kThumbnailSizeStep, kMinThumbnailSize, kMaxThumbnailSize);
	}

	const float spacing = ImGui::GetStyle().ItemSpacing.x;
	const float cellWidth = thumbnailSize_;
	const float cellHeight = thumbnailSize_ + ImGui::GetTextLineHeightWithSpacing();
	const float avail = ImGui::GetContentRegionAvail().x;
	const int columns = (std::max)(1, static_cast<int>((avail + spacing) / (cellWidth + spacing)));

	int column = 0;
	int shown = 0;
	for (const Item& item : items_) {
		if (!PassesFilter(item)) {
			continue;
		}
		if (column > 0) {
			ImGui::SameLine();
		}
		DrawItem(item, cellWidth, cellHeight);
		++shown;
		column = (column + 1) % columns;
	}
	if (shown == 0) {
		ImGui::TextDisabled(filter_[0] != '\0' ? "見つかりません" : "空のフォルダです");
	}

	// 何もないところを右クリック: 今のフォルダに作る
	if (!createMenuItems_.empty() && ImGui::BeginPopupContextWindow("##create", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems)) {
		ImGui::TextDisabled("%s に作る", currentFolder_.c_str());
		ImGui::Separator();
		for (const CreateMenuItem& entry : createMenuItems_) {
			if (ImGui::MenuItem(entry.label.c_str())) {
				const std::string created = entry.handler(currentFolder_);
				if (!created.empty()) {
					selectedPath_ = created;
					lastScanTime_ = -1000.0; // すぐに探し直す
				}
			}
		}
		ImGui::EndPopup();
	}
}

void ContentBrowser::DrawItem(const Item& item, float cellWidth, float cellHeight) {
	ImGui::PushID(item.path.c_str());
	const ImVec2 pos = ImGui::GetCursorScreenPos();
	ImGui::InvisibleButton("##cell", ImVec2(cellWidth, cellHeight));
	const bool hovered = ImGui::IsItemHovered();
	const bool showTooltip = ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip);
	if (ImGui::IsItemClicked()) {
		selectedPath_ = item.path;
	}
	if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
		OpenItem(item);
	}

	// ドラッグ: パスを渡す（詳細パネルの素材の項目・ビューポートへ）
	bool dragging = false;
	if (item.kind != AssetKind::kFolder && ImGui::BeginDragDropSource()) {
		ImGui::SetDragDropPayload(AssetCatalog::kDragPayloadType, item.path.c_str(), item.path.size() + 1);
		ImGui::Text("%s", item.name.c_str());
		if (moveHandler_) {
			ImGui::TextDisabled("フォルダに落とすと、そこへ動かす");
		}
		ImGui::EndDragDropSource();
		dragging = true;
	}
	if (item.kind == AssetKind::kFolder) {
		AcceptMoveDrop(item.path); // 一覧のフォルダに落としても、動かせる
	}

	// 右クリック: パスをコピー・エクスプローラーで表示
	bool contextOpen = false;
	if (ImGui::BeginPopupContextItem("##context")) {
		contextOpen = true;
		if (ImGui::MenuItem("パスをコピー")) {
			ImGui::SetClipboardText(item.path.c_str());
		}
		if (moveHandler_ && item.kind != AssetKind::kFolder && ImGui::MenuItem("名前を変える...")) {
			renameRequested_ = true;
			renamePath_ = item.path;
			std::snprintf(renameBuffer_, sizeof(renameBuffer_), "%s", item.name.c_str());
		}
#ifdef _WIN32
		if (ImGui::MenuItem("エクスプローラーで表示")) {
			std::error_code ec;
			const std::wstring full = std::filesystem::absolute(AssetCatalog::ToPath(item.path), ec).make_preferred().wstring();
			const std::wstring arguments = L"/select,\"" + full + L"\"";
			ShellExecuteW(nullptr, L"open", L"explorer.exe", arguments.c_str(), nullptr, SW_SHOWNORMAL);
		}
#endif
		ImGui::EndPopup();
	}

	// 見た目: 背景・サムネイル（画像）か、フォルダ・ファイルの絵・ファイル名
	ImDrawList* drawList = ImGui::GetWindowDrawList();
	const bool selected = item.path == selectedPath_;
	const ImVec2 cellMax(pos.x + cellWidth, pos.y + cellHeight);
	if (selected || hovered) {
		const ImVec4 color = ImGui::GetStyleColorVec4(selected ? ImGuiCol_Header : ImGuiCol_FrameBgHovered);
		drawList->AddRectFilled(pos, cellMax, ImGui::GetColorU32(color), ImGui::GetStyle().FrameRounding);
	}
	const float pad = 4.0f;
	const ImVec2 thumbMin(pos.x + pad, pos.y + pad);
	const float thumbSize = cellWidth - pad * 2.0f;

	bool drewThumbnail = false;
	if (item.kind == AssetKind::kTexture && textures_ != nullptr) {
		// 読み込み済みなら、すぐ出す。まだなら、1フレームに数枚ずつ読む
		const bool loaded = textures_->IsLoaded(item.path);
		if (loaded || (thumbnailLoadsThisFrame_ < kMaxThumbnailLoadsPerFrame && textures_->CanLoadMore())) {
			if (!loaded) {
				++thumbnailLoadsThisFrame_;
			}
			const TextureHandle handle = textures_->LoadTexture(item.path);
			if (handle.IsValid() && handle.width > 0 && handle.height > 0) {
				// 縦横比を保って、正方形の中に収める
				const float aspect = static_cast<float>(handle.width) / static_cast<float>(handle.height);
				const float w = aspect >= 1.0f ? thumbSize : thumbSize * aspect;
				const float h = aspect >= 1.0f ? thumbSize / aspect : thumbSize;
				const ImVec2 imageMin(thumbMin.x + (thumbSize - w) * 0.5f, thumbMin.y + (thumbSize - h) * 0.5f);
				drawList->AddImage(ImTextureRef(static_cast<ImTextureID>(handle.gpuHandle.ptr)), imageMin, ImVec2(imageMin.x + w, imageMin.y + h));
				drewThumbnail = true;
			}
		}
	}
	if (!drewThumbnail) {
		DrawIcon(drawList, item, thumbMin.x, thumbMin.y, thumbSize, IsSoundPlaying(item.path));
	}

	// ファイル名（収まらない分は "..."。収まるなら中央に）
	const std::string label = FitText(item.name, cellWidth - pad);
	const float labelWidth = ImGui::CalcTextSize(label.c_str()).x;
	const ImVec2 textPos(pos.x + (cellWidth - labelWidth) * 0.5f, pos.y + pad + thumbSize + 2.0f);
	drawList->AddText(textPos, ImGui::GetColorU32(ImGuiCol_Text), label.c_str());

	if (showTooltip && !dragging && !contextOpen) {
		DrawItemTooltip(item);
	}
	ImGui::PopID();
}

void ContentBrowser::DrawItemTooltip(const Item& item) {
	if (!ImGui::BeginTooltip()) {
		return;
	}
	ImGui::TextUnformatted(item.path.c_str());
	std::string details = AssetCatalog::KindName(item.kind);
	if (item.kind != AssetKind::kFolder) {
		details += "  " + FormatSize(item.size);
	}
	if (item.kind == AssetKind::kTexture && textures_ != nullptr && textures_->IsLoaded(item.path)) {
		const TextureHandle handle = textures_->GetTextureHandle(item.path);
		details += "  " + std::to_string(handle.width) + " x " + std::to_string(handle.height);
	}
	if (item.kind == AssetKind::kSound) {
		// 長さは、一度読み込んだ音だけ（乗せただけで読み込んで止まらないように）
		const Sound sound = soundLoader_ != nullptr ? soundLoader_->FindLoaded(item.path) : nullptr;
		if (sound && sound->wfex.nAvgBytesPerSec > 0) {
			char seconds[32];
			snprintf(seconds, sizeof(seconds), "  %.2f 秒", static_cast<double>(sound->buffer.size()) / static_cast<double>(sound->wfex.nAvgBytesPerSec));
			details += seconds;
		}
	}
	ImGui::TextDisabled("%s", details.c_str());

	const char* hint = nullptr;
	switch (item.kind) {
	case AssetKind::kFolder: hint = "ダブルクリックで開く"; break;
	case AssetKind::kTexture: hint = "ダブルクリックで大きく表示 / ドラッグで詳細パネルの項目へ"; break;
	case AssetKind::kSound: hint = IsSoundPlaying(item.path) ? "再生中（ダブルクリックで止める）" : "ダブルクリックで再生 / ドラッグで詳細パネルの項目へ"; break;
	case AssetKind::kModel: hint = "ビューポートへドラッグして置く / ダブルクリックでアプリで開く"; break;
	case AssetKind::kAnimation: hint = "置いたモデルの詳細パネルの「Animation File」へドラッグして当てる"; break;
	case AssetKind::kAnimationController: hint = "置いたモデルの詳細パネルの「Animation Controller」へドラッグして使う / ダブルクリックでアプリで開く"; break;
	default: hint = "ダブルクリックで、関連付けたアプリで開く"; break;
	}
	ImGui::TextDisabled("%s", hint);
	ImGui::EndTooltip();
}

void ContentBrowser::DrawIcon(ImDrawList* drawList, const Item& item, float x, float y, float s, bool playing) const {
	auto P = [x, y, s](float u, float v) { return ImVec2(x + u * s, y + v * s); };

	if (item.kind == AssetKind::kFolder) {
		// フォルダ: 後ろの板（つまみ付き）と、手前の板
		const ImU32 back = IM_COL32(214, 158, 54, 255);
		const ImU32 front = IM_COL32(246, 196, 86, 255);
		const float r = s * 0.04f;
		drawList->AddRectFilled(P(0.08f, 0.18f), P(0.42f, 0.32f), back, r, ImDrawFlags_RoundCornersTop);
		drawList->AddRectFilled(P(0.08f, 0.26f), P(0.92f, 0.80f), back, r);
		drawList->AddRectFilled(P(0.08f, 0.36f), P(0.92f, 0.82f), front, r);
		drawList->AddLine(P(0.10f, 0.37f), P(0.90f, 0.37f), IM_COL32(255, 224, 140, 255), (std::max)(1.0f, s * 0.015f));
		return;
	}

	// ファイル: 右上を折った紙
	const ImU32 kindColor = KindColor(item.kind);
	const float x0 = 0.20f;
	const float y0 = 0.06f;
	const float x1 = 0.80f;
	const float y1 = 0.94f;
	const float fold = 0.18f;
	const ImVec2 page[] = { P(x0, y0), P(x1 - fold, y0), P(x1, y0 + fold), P(x1, y1), P(x0, y1) };
	drawList->AddConvexPolyFilled(page, 5, IM_COL32(236, 238, 240, 255));
	drawList->AddPolyline(page, 5, IM_COL32(146, 152, 158, 255), ImDrawFlags_Closed, 1.0f);
	const ImVec2 corner[] = { P(x1 - fold, y0), P(x1 - fold, y0 + fold), P(x1, y0 + fold) };
	drawList->AddConvexPolyFilled(corner, 3, IM_COL32(198, 202, 208, 255));
	drawList->AddPolyline(corner, 3, IM_COL32(146, 152, 158, 255), ImDrawFlags_Closed, 1.0f);

	// 中の絵（種類ごと）
	const ImVec2 c = P(0.50f, 0.44f);
	const float r = s * 0.15f;
	switch (item.kind) {
	case AssetKind::kSound:
		// 丸に、再生（鳴っているときは、停止）の印
		drawList->AddCircleFilled(c, r, playing ? Shade(kindColor, 1.2f) : kindColor);
		if (playing) {
			const float h = r * 0.42f;
			drawList->AddRectFilled(ImVec2(c.x - h, c.y - h), ImVec2(c.x + h, c.y + h), IM_COL32_WHITE);
			drawList->AddCircle(c, r * 1.25f, kindColor, 0, (std::max)(1.5f, s * 0.025f));
		} else {
			drawList->AddTriangleFilled(ImVec2(c.x - r * 0.35f, c.y - r * 0.5f), ImVec2(c.x - r * 0.35f, c.y + r * 0.5f), ImVec2(c.x + r * 0.55f, c.y), IM_COL32_WHITE);
		}
		break;
	case AssetKind::kModel: {
		// 立方体（上・左・右の面）
		const float k = 0.87f;
		const ImVec2 top[] = { ImVec2(c.x, c.y - r), ImVec2(c.x + r * k, c.y - r * 0.5f), c, ImVec2(c.x - r * k, c.y - r * 0.5f) };
		const ImVec2 left[] = { ImVec2(c.x - r * k, c.y - r * 0.5f), c, ImVec2(c.x, c.y + r), ImVec2(c.x - r * k, c.y + r * 0.5f) };
		const ImVec2 right[] = { c, ImVec2(c.x + r * k, c.y - r * 0.5f), ImVec2(c.x + r * k, c.y + r * 0.5f), ImVec2(c.x, c.y + r) };
		drawList->AddConvexPolyFilled(top, 4, Shade(kindColor, 1.25f));
		drawList->AddConvexPolyFilled(left, 4, kindColor);
		drawList->AddConvexPolyFilled(right, 4, Shade(kindColor, 0.75f));
		break;
	}
	case AssetKind::kTexture: {
		// 読み込めなかった画像: 額縁・太陽・山
		const ImVec2 rectMin(c.x - r, c.y - r * 0.8f);
		const ImVec2 rectMax(c.x + r, c.y + r * 0.8f);
		drawList->AddRectFilled(rectMin, rectMax, Shade(kindColor, 1.3f));
		drawList->AddCircleFilled(ImVec2(c.x + r * 0.45f, c.y - r * 0.35f), r * 0.2f, IM_COL32(255, 230, 120, 255));
		drawList->AddTriangleFilled(ImVec2(rectMin.x, rectMax.y), ImVec2(c.x - r * 0.2f, c.y - r * 0.2f), ImVec2(c.x + r * 0.4f, rectMax.y), kindColor);
		drawList->AddTriangleFilled(ImVec2(c.x, rectMax.y), ImVec2(c.x + r * 0.5f, c.y + r * 0.15f), ImVec2(rectMax.x, rectMax.y), Shade(kindColor, 0.8f));
		break;
	}
	case AssetKind::kJson:
		AddCenteredText(drawList, s * 0.26f, c, kindColor, "{ }");
		break;
	case AssetKind::kAnimationController: {
		// 状態（丸）を矢印でつないだ形
		const float w = (std::max)(1.5f, s * 0.03f);
		const ImVec2 a(c.x - r * 0.6f, c.y - r * 0.45f);
		const ImVec2 b(c.x + r * 0.6f, c.y - r * 0.45f);
		const ImVec2 d(c.x, c.y + r * 0.6f);
		for (const ImVec2& p : { a, b, d }) {
			drawList->AddCircle(p, r * 0.28f, kindColor, 16, w);
		}
		drawList->AddLine(ImVec2(a.x + r * 0.3f, a.y), ImVec2(b.x - r * 0.3f, b.y), kindColor, w);
		drawList->AddLine(ImVec2(b.x - r * 0.15f, b.y + r * 0.25f), ImVec2(d.x + r * 0.2f, d.y - r * 0.22f), kindColor, w);
		drawList->AddLine(ImVec2(d.x - r * 0.2f, d.y - r * 0.22f), ImVec2(a.x + r * 0.15f, a.y + r * 0.25f), kindColor, w);
		break;
	}
	case AssetKind::kAnimation: {
		// 走る人の形（頭・体・手足）
		const float w = (std::max)(1.5f, s * 0.035f);
		drawList->AddCircleFilled(ImVec2(c.x + r * 0.25f, c.y - r * 0.85f), r * 0.28f, kindColor);
		drawList->AddLine(ImVec2(c.x + r * 0.15f, c.y - r * 0.5f), ImVec2(c.x - r * 0.15f, c.y + r * 0.3f), kindColor, w);
		drawList->AddLine(ImVec2(c.x - r * 0.15f, c.y + r * 0.3f), ImVec2(c.x - r * 0.7f, c.y + r * 0.95f), kindColor, w);
		drawList->AddLine(ImVec2(c.x - r * 0.15f, c.y + r * 0.3f), ImVec2(c.x + r * 0.45f, c.y + r * 0.9f), kindColor, w);
		drawList->AddLine(ImVec2(c.x + r * 0.05f, c.y - r * 0.25f), ImVec2(c.x - r * 0.7f, c.y - r * 0.1f), kindColor, w);
		drawList->AddLine(ImVec2(c.x + r * 0.05f, c.y - r * 0.25f), ImVec2(c.x + r * 0.75f, c.y + r * 0.05f), kindColor, w);
		break;
	}
	case AssetKind::kShader:
		AddCenteredText(drawList, s * 0.22f, c, kindColor, "</>");
		break;
	default:
		// そのほか: 文書の行
		for (int i = 0; i < 4; ++i) {
			const float v = 0.30f + static_cast<float>(i) * 0.08f;
			const float end = i == 3 ? 0.56f : 0.70f;
			drawList->AddLine(P(0.30f, v), P(end, v), IM_COL32(160, 166, 172, 255), (std::max)(1.0f, s * 0.025f));
		}
		break;
	}

	// 拡張子の帯（小さすぎるときは文字を出さない）
	if (!item.extension.empty()) {
		drawList->AddRectFilled(P(x0, 0.68f), P(x1, 0.84f), kindColor);
		const float fontSize = s * 0.13f;
		if (fontSize >= 7.0f) {
			const std::string label = item.extension.size() > 4 ? item.extension.substr(0, 4) : item.extension;
			AddCenteredText(drawList, fontSize, P(0.50f, 0.76f), IM_COL32_WHITE, label.c_str());
		}
	}
}

void ContentBrowser::DrawPreviewWindow() {
	if (!previewOpen_) {
		return;
	}
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowSize(ImVec2(560.0f, 600.0f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
	if (previewFocusRequested_) {
		ImGui::SetNextWindowFocus();
		previewFocusRequested_ = false;
	}
	const std::string title = AssetCatalog::FileNameOf(previewImagePath_) + kPreviewWindowId;
	if (!ImGui::Begin(title.c_str(), &previewOpen_, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse)) {
		ImGui::End();
		return;
	}
	// Esc で閉じる
	if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
		previewOpen_ = false;
	}

	TextureHandle handle{};
	if (textures_ != nullptr && (textures_->IsLoaded(previewImagePath_) || textures_->CanLoadMore())) {
		handle = textures_->LoadTexture(previewImagePath_);
	}
	if (!handle.IsValid() || handle.width == 0 || handle.height == 0) {
		ImGui::TextDisabled("画像を読み込めませんでした: %s", previewImagePath_.c_str());
		ImGui::End();
		return;
	}

	// 情報: 解像度・ファイルの大きさ・表示の倍率 / 合わせる・等倍
	std::error_code ec;
	const uintmax_t fileSize = std::filesystem::file_size(AssetCatalog::ToPath(previewImagePath_), ec);
	const float imageW = static_cast<float>(handle.width);
	const float imageH = static_cast<float>(handle.height);
	const ImVec2 avail = ImGui::GetContentRegionAvail();
	const float areaH = avail.y - ImGui::GetFrameHeightWithSpacing() - ImGui::GetTextLineHeightWithSpacing();
	const float fitScale = (std::min)(avail.x / imageW, (std::max)(1.0f, areaH) / imageH);
	const float scale = previewActualSize_ ? 1.0f : fitScale;

	ImGui::Text("%u x %u", handle.width, handle.height);
	ImGui::SameLine(0.0f, 16.0f);
	ImGui::TextDisabled("%s", ec ? "" : FormatSize(fileSize).c_str());
	ImGui::SameLine(0.0f, 16.0f);
	ImGui::TextDisabled("表示 %.0f%%", scale * 100.0f);
	ImGui::SameLine(0.0f, 16.0f);
	if (ImGui::SmallButton(previewActualSize_ ? "ウィンドウに合わせる" : "等倍で表示")) {
		previewActualSize_ = !previewActualSize_;
	}
	ImGui::TextDisabled("%s", previewImagePath_.c_str());

	// 画像（透明な部分が分かるよう、市松模様の上に）
	if (ImGui::BeginChild("##image", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar)) {
		const ImVec2 region = ImGui::GetContentRegionAvail();
		const ImVec2 size(imageW * scale, imageH * scale);
		const ImVec2 cursor = ImGui::GetCursorPos();
		ImGui::SetCursorPos(ImVec2(cursor.x + (std::max)(0.0f, (region.x - size.x) * 0.5f), cursor.y + (std::max)(0.0f, (region.y - size.y) * 0.5f)));
		const ImVec2 rectMin = ImGui::GetCursorScreenPos();
		const ImVec2 rectMax(rectMin.x + size.x, rectMin.y + size.y);
		ImDrawList* drawList = ImGui::GetWindowDrawList();
		DrawCheckerboard(drawList, rectMin, rectMax, 8.0f);
		ImGui::Image(ImTextureRef(static_cast<ImTextureID>(handle.gpuHandle.ptr)), size);
	}
	ImGui::EndChild();
	ImGui::End();
}

#endif // USE_IMGUI

} // namespace Engine
