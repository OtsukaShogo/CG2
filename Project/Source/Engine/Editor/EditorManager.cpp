#include "EditorManager.h"

#include "Core/DirectXCommon.h"
#include "Core/ImGuiManager.h" // ImGui を使う箇所は、ImGuiManager.h をインクルードする
#include "3D/CameraManager.h"
#include "Input/Input.h"
#include "DebugTools/DebugDraw.h"
#include "Inspectable.h"
#include "Scene/ScenePlacement.h"
#include "Scene/PlaceableRegistry.h"
#include "Scene/SceneManager.h"
#include "Scene/DataSceneManager.h"
#include "Scene/UnsavedPlacements.h"
#include "Scene/DataSceneList.h"
#include "Serialization/Json.h"
#include "InspectorUtil.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include "Core/DebugUtil.h"
#include "Editor/AssetCatalog.h"
#include <cctype>

#ifdef USE_IMGUI
#include <algorithm>
#include "imgui_internal.h" // ドッキングの初期配置（DockBuilder）
#include "Math/Matrix4x4.h"
#include "Math/TransformMatrix.h"
#include "Math/Ray.h"
#include "Core/WinApp.h"
#include <cmath>
#include <numbers>
#endif

namespace Engine {

namespace {

// 選んだものの枠の色（アクセントの緑 #86D9C4。シーンは sRGB のテクスチャに描くので、線形の値で指定する）
[[maybe_unused]] constexpr Vector4 kSelectionColor = { 0.238f, 0.693f, 0.552f, 1.0f };

// スナップの刻み
[[maybe_unused]] constexpr float kSnapTranslate = 0.5f;
[[maybe_unused]] constexpr float kSnapRotateDegrees = 15.0f;
[[maybe_unused]] constexpr float kSnapScale = 0.1f;

#ifdef USE_IMGUI
// 0〜255 の sRGB の色を、線形の色にする（ImGui は sRGB のテクスチャに描くため。ImGuiManager の配色と同じ扱い）
ImVec4 LinearColor(int r, int g, int b, float a) {
	auto toLinear = [](int value) {
		const float c = static_cast<float>(value) / 255.0f;
		return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
	};
	return ImVec4(toLinear(r), toLinear(g), toLinear(b), a);
}

// ギズモの色（X: 赤 / Y: 緑 / Z: 青、つかんでいる軸: 黄）
void ApplyGizmoStyle() {
	ImGuizmo::Style& style = ImGuizmo::GetStyle();
	style.TranslationLineThickness = 3.0f;
	style.RotationLineThickness = 3.0f;
	style.Colors[ImGuizmo::DIRECTION_X] = LinearColor(0xE5, 0x4B, 0x4B, 1.0f);
	style.Colors[ImGuizmo::DIRECTION_Y] = LinearColor(0x6C, 0xC2, 0x4A, 1.0f);
	style.Colors[ImGuizmo::DIRECTION_Z] = LinearColor(0x4A, 0x8F, 0xE2, 1.0f);
	style.Colors[ImGuizmo::PLANE_X] = LinearColor(0xE5, 0x4B, 0x4B, 0.4f);
	style.Colors[ImGuizmo::PLANE_Y] = LinearColor(0x6C, 0xC2, 0x4A, 0.4f);
	style.Colors[ImGuizmo::PLANE_Z] = LinearColor(0x4A, 0x8F, 0xE2, 0.4f);
	style.Colors[ImGuizmo::SELECTION] = LinearColor(0xF5, 0xC5, 0x42, 0.9f);
	style.Colors[ImGuizmo::INACTIVE] = LinearColor(0x99, 0x99, 0x99, 0.6f);
	style.Colors[ImGuizmo::TRANSLATION_LINE] = LinearColor(0xAA, 0xAA, 0xAA, 0.7f);
	style.Colors[ImGuizmo::SCALE_LINE] = LinearColor(0x40, 0x40, 0x40, 1.0f);
	style.Colors[ImGuizmo::ROTATION_USING_BORDER] = LinearColor(0xF5, 0xC5, 0x42, 1.0f);
	style.Colors[ImGuizmo::ROTATION_USING_FILL] = LinearColor(0xF5, 0xC5, 0x42, 0.4f);
}

// ツールバーの絵のボタン
enum class ToolIcon {
	kPlay,  // ▶
	kPause, // ❚❚
	kStep,  // ▶❚
	kStop,  // ■
};

// 絵のボタン（フォントに記号がなくても描けるよう、図形で描く）。highlighted なら、アクセントの色で塗る
bool IconButton(const char* id, ToolIcon icon, bool highlighted) {
	const float height = ImGui::GetFrameHeight();
	const ImVec2 size(height * 1.4f, height);
	const ImVec2 pos = ImGui::GetCursorScreenPos();
	const bool pressed = ImGui::InvisibleButton(id, size);
	const bool hovered = ImGui::IsItemHovered();
	const bool held = ImGui::IsItemActive();
	const bool disabled = (ImGui::GetItemFlags() & ImGuiItemFlags_Disabled) != 0;

	ImGuiCol background = ImGuiCol_Button;
	if (highlighted) {
		background = ImGuiCol_CheckMark;
	} else if (held && !disabled) {
		background = ImGuiCol_ButtonActive;
	} else if (hovered && !disabled) {
		background = ImGuiCol_ButtonHovered;
	}
	ImDrawList* drawList = ImGui::GetWindowDrawList();
	// （変数名を min / max にしない: Windows.h の min / max マクロに置き換えられてしまうため）
	const ImVec2 rectMax(pos.x + size.x, pos.y + size.y);
	drawList->AddRectFilled(pos, rectMax, ImGui::GetColorU32(background), ImGui::GetStyle().FrameRounding);

	const ImU32 color = ImGui::GetColorU32(highlighted ? ImGuiCol_WindowBg : (disabled ? ImGuiCol_TextDisabled : ImGuiCol_Text));
	const ImVec2 center(pos.x + size.x * 0.5f, pos.y + size.y * 0.5f);
	const float r = height * 0.25f; // 絵の大きさ（半分）
	switch (icon) {
	case ToolIcon::kPlay:
		drawList->AddTriangleFilled(ImVec2(center.x - r * 0.8f, center.y - r), ImVec2(center.x - r * 0.8f, center.y + r), ImVec2(center.x + r, center.y), color);
		break;
	case ToolIcon::kPause:
		drawList->AddRectFilled(ImVec2(center.x - r * 0.8f, center.y - r), ImVec2(center.x - r * 0.25f, center.y + r), color);
		drawList->AddRectFilled(ImVec2(center.x + r * 0.25f, center.y - r), ImVec2(center.x + r * 0.8f, center.y + r), color);
		break;
	case ToolIcon::kStop:
		drawList->AddRectFilled(ImVec2(center.x - r * 0.8f, center.y - r * 0.8f), ImVec2(center.x + r * 0.8f, center.y + r * 0.8f), color);
		break;
	case ToolIcon::kStep:
		drawList->AddTriangleFilled(ImVec2(center.x - r, center.y - r), ImVec2(center.x - r, center.y + r), ImVec2(center.x + r * 0.5f, center.y), color);
		drawList->AddRectFilled(ImVec2(center.x + r * 0.55f, center.y - r), ImVec2(center.x + r, center.y + r), color);
		break;
	}
	return pressed;
}

// 拡大 × 回転 × 平行移動 の行列から、拡大を取り出す（行の長さ）
Vector3 ExtractScale(const Matrix4x4& m) {
	return {
		Length(Vector3{ m.m[0][0], m.m[0][1], m.m[0][2] }),
		Length(Vector3{ m.m[1][0], m.m[1][1], m.m[1][2] }),
		Length(Vector3{ m.m[2][0], m.m[2][1], m.m[2][2] }),
	};
}

// angle に 2π の倍数を足して、reference に一番近い値にする
float Unwrap(float angle, float reference) {
	constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;
	return angle + kTwoPi * std::round((reference - angle) / kTwoPi);
}

// 拡大 × 回転 × 平行移動 の行列から、回転（MakeAffineMatrix と同じ X → Y → Z の順のオイラー角）を取り出す。
// 同じ回転を表す角度は2通りあるので、今の角度（previous）に近い方を選ぶ（ドラッグ中に値が飛ばないように）
Vector3 ExtractRotation(const Matrix4x4& m, const Vector3& previous) {
	// 各行を正規化して、拡大を除いた回転行列 R = Rx・Ry・Rz にする
	float r[3][3];
	for (int row = 0; row < 3; ++row) {
		const float length = Length(Vector3{ m.m[row][0], m.m[row][1], m.m[row][2] });
		for (int col = 0; col < 3; ++col) {
			r[row][col] = length > 0.0f ? m.m[row][col] / length : 0.0f;
		}
	}
	// R[0][2] = -sin(y), R[1][2] = sin(x)cos(y), R[2][2] = cos(x)cos(y), R[0][1] = cos(y)sin(z), R[0][0] = cos(y)cos(z)
	const float sinY = (std::clamp)(-r[0][2], -1.0f, 1.0f);
	const float cosY = std::sqrt(r[0][0] * r[0][0] + r[0][1] * r[0][1]); // |cos(y)|
	Vector3 a;
	a.y = std::atan2(sinY, cosY);
	if (cosY > 1e-5f) {
		a.x = std::atan2(r[1][2], r[2][2]);
		a.z = std::atan2(r[0][1], r[0][0]);
	} else {
		// 真上・真下を向いている（ジンバルロック）: Z の回転を今のままにして、X で表す
		a.z = previous.z;
		const float sinZ = std::sin(a.z);
		const float cosZ = std::cos(a.z);
		// R[1][0] = sin(x)sin(y)cos(z) - cos(x)sin(z), R[1][1] = sin(x)sin(y)sin(z) + cos(x)cos(z)
		const float sx = sinY * (r[1][0] * cosZ + r[1][1] * sinZ);
		const float cx = r[1][1] * cosZ - r[1][0] * sinZ;
		a.x = std::atan2(sx, cx);
	}
	// もう1つの答え（x + π, π - y, z + π）と比べて、今の角度に近い方にする
	constexpr float kPi = std::numbers::pi_v<float>;
	const Vector3 first = { Unwrap(a.x, previous.x), Unwrap(a.y, previous.y), Unwrap(a.z, previous.z) };
	const Vector3 second = { Unwrap(a.x + kPi, previous.x), Unwrap(kPi - a.y, previous.y), Unwrap(a.z + kPi, previous.z) };
	auto distance = [&](const Vector3& v) {
		return std::fabs(v.x - previous.x) + std::fabs(v.y - previous.y) + std::fabs(v.z - previous.z);
	};
	return distance(first) <= distance(second) ? first : second;
}
#endif

} // namespace

void EditorManager::Initialize([[maybe_unused]] DirectXCommon* dxCommon, [[maybe_unused]] SrvManager* srvManager,
	[[maybe_unused]] CameraManager* cameraMgr, [[maybe_unused]] Input* input, [[maybe_unused]] DebugDraw* debugDraw,
	[[maybe_unused]] uint32_t width, [[maybe_unused]] uint32_t height) {
#ifdef USE_IMGUI
	dxCommon_ = dxCommon;
	cameraMgr_ = cameraMgr;
	input_ = input;
	debugDraw_ = debugDraw;
	ApplyGizmoStyle();

	// ログを、ログウィンドウにも出す（ラムダ式で「ログを受け取ったら log_ に追加する」関数を渡す。起動直後のログも、まとめて届く）
	DebugUtil::SetLogListener([this](const std::string& message) { log_.Add(message); });

	// アウトライナ: 置いた物の名前を、詳細パネルで変える / 右クリックのメニュー
	outliner_.SetRenameHandler([this](IInspectable* target, const std::string& newName) {
		if (placement_ != nullptr && placement_->Contains(target)) {
			placement_->Rename(target, newName);
		}
	});
	outliner_.SetContextMenuHandler([this](IInspectable*) {
		if (ImGui::MenuItem("カメラを寄せる", "F")) {
			cameraMgr_->SetDebugCamera(true);
			FocusSelected();
		}
		ImGui::Separator();
		DrawEditMenuItems();
	});
	gameAspect_ = static_cast<float>(width) / static_cast<float>(height);
	sceneTexture_.Initialize(dxCommon->GetDevice(), srvManager, width, height, Vector4{ 0.0f, 0.0f, 0.0f, 1.0f }, // 画面のクリア色と同じ
		dxCommon->GetSampleCount()); // MSAA の数は、画面（パイプライン）と同じ
#endif
}

EditorManager::~EditorManager() {
#ifdef USE_IMGUI
	DebugUtil::SetLogListener(nullptr); // Finalize を呼ばずに破棄された場合も、破棄した log_ にログを渡さないように
#endif
}

void EditorManager::InitializeAssets([[maybe_unused]] TextureManager* textureManager, [[maybe_unused]] AudioManager* audio, [[maybe_unused]] SoundLoader* soundLoader) {
#ifdef USE_IMGUI
	content_.Initialize(textureManager, audio, soundLoader);
	// アニメーションの切り替え: ダブルクリックで、編集のウィンドウで開く。何もないところの右クリックで、新しく作る
	content_.SetOpenHandler(AssetKind::kAnimationController, [this](const std::string& path) { controllerEditor_.Open(path); });
	// コンテンツブラウザで、名前を変える・フォルダへ動かす（一緒に動かすファイル・パスの書き換えも）
	content_.SetMoveHandler([this](const std::string& from, const std::string& to, std::string& message) { return MoveAsset(from, to, message); });
	// アニメーションの切り替えの状態の「表情」: その状態のアニメーションの、表情のタイムラインを開く
	controllerEditor_.SetExpressionTimelineOpener([this](const std::string& modelPath, const std::string& previewModel, const std::string& file, const std::string& clip) {
		timelineEditor_.Open(modelPath, previewModel, file, clip, true);
	});
	content_.AddCreateMenuItem("新しいアニメーションの切り替え", [this](const std::string& folder) { return controllerEditor_.CreateNew(folder); });
#endif
}

void EditorManager::Finalize() {
#ifdef USE_IMGUI
	DebugUtil::SetLogListener(nullptr); // この後のログは、ログウィンドウ（log_）に渡さない
	content_.Finalize(); // 試し聞きの音を止める（オーディオの終了より前）
	sceneTexture_.Finalize();
#endif
}

bool EditorManager::IsEnabled() const {
#ifdef USE_IMGUI
	return enabled_ && sceneTexture_.IsInitialized();
#else
	return false;
#endif
}

void EditorManager::SetEnabled(bool enabled) {
	enabled_ = enabled;
	if (!enabled_) {
		ResetViewportState();
		SetPaused(false); // ゲーム画面だけにしたときは、止めたままにしない
	}
}

void EditorManager::SetPaused(bool paused) {
	paused_ = paused;
	stepRequested_ = false;
	if (!paused) {
		stopped_ = false; // 再生した
	}
}

void EditorManager::StopAtStart() {
	SetPaused(true);
	stopped_ = true;
}

bool EditorManager::ConsumeRestartRequest() {
	const bool requested = restartRequested_;
	restartRequested_ = false;
	return requested;
}

bool EditorManager::ConsumeStepRequest() {
	const bool requested = stepRequested_ && IsPaused();
	stepRequested_ = false;
	if (requested) {
		stopped_ = false; // 1コマ進めた（もう最初の状態ではない）
	}
	return requested;
}

void EditorManager::ResetViewportState() {
	viewportHovered_ = false;
	viewportCaptured_ = false;
	if (input_) {
		input_->ClearMouseScreenRect(); // ゲーム画面は、ウィンドウの中（縦横比を保った範囲）に戻る
	}
}

void EditorManager::BeginFrame() {
#ifdef USE_IMGUI
	ImGuizmo::BeginFrame();

	// F2 で、エディタとゲーム画面だけの表示を切り替える
	if (ImGui::IsKeyPressed(ImGuiKey_F2, false)) {
		SetEnabled(!enabled_);
	}
	// Ctrl+S で、上書きと置いた物を保存する（エディタを閉じていても）
	if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S)) {
		SaveAll();
	}
	// 置いた物の編集（入力欄に文字を入れている間は、入力欄の方が使う）
	// Delete: 消す / Ctrl+D: 複製 / Ctrl+C: コピー / Ctrl+V: 貼り付け
	if (enabled_ && !ImGui::GetIO().WantTextInput) {
		if (ImGui::IsKeyPressed(ImGuiKey_Delete, false)) {
			DeleteSelected();
		}
		if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_D)) {
			DuplicateSelected();
		}
		if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_C)) {
			CopySelected();
		}
		if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_V)) {
			PasteClipboard();
		}
	}
	// F5 で一時停止・再開、Shift+F5 で停止（最初の状態に戻す）、F6 で1コマ送り（一時停止中だけ）
	if (enabled_ && ImGui::IsKeyChordPressed(ImGuiKey_F5)) {
		SetPaused(!paused_);
	}
	if (enabled_ && ImGui::IsKeyChordPressed(ImGuiMod_Shift | ImGuiKey_F5)) {
		StopAtStart();
		restartRequested_ = true;
	}
	if (enabled_ && paused_ && ImGui::IsKeyPressed(ImGuiKey_F6, true)) {
		stepRequested_ = true;
	}
	// Ctrl+Z で元に戻す、Ctrl+Y / Ctrl+Shift+Z でやり直す（入力欄に文字を入れている間は、入力欄の方が使う）
	if (enabled_ && !ImGui::GetIO().WantTextInput) {
		// アニメーションの切り替えのウィンドウを選んでいる間は、そのウィンドウの変更を戻す
		const bool controllerFocused = controllerEditor_.IsFocused();
		const bool timelineFocused = timelineEditor_.IsFocused(); // 表情のタイムラインも、そのウィンドウの変更を戻す
		if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Z, ImGuiInputFlags_Repeat, ImGuiKeyOwner_Any)) {
			if (timelineFocused) {
				timelineEditor_.Undo();
			} else if (controllerFocused) {
				controllerEditor_.Undo();
			} else {
				outliner_.Undo();
			}
		}
		if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Y, ImGuiInputFlags_Repeat, ImGuiKeyOwner_Any) ||
			ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z, ImGuiInputFlags_Repeat, ImGuiKeyOwner_Any)) {
			if (timelineFocused) {
				timelineEditor_.Redo();
			} else if (controllerFocused) {
				controllerEditor_.Redo();
			} else {
				outliner_.Redo();
			}
		}
	}

	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	dockspaceId_ = ImGui::GetID("EditorDockSpace");
	if (!IsEnabled()) {
		// エディタを閉じている間も、ドッキングの場所は毎フレーム「残す」と伝える（表示はしない）。
		// 1フレームでも出さないと、ドッキングしていたウィンドウがすべて外れて、配置がばらばらになる（その状態が imgui.ini にも保存される）。
		// DockSpaceOverViewport は使わない（画面全体を覆う土台のウィンドウを、背景色で塗ってしまい、ゲーム画面が隠れるため）。
		// DockSpace に KeepAliveOnly を付けると、ウィンドウを作らずに、場所を残すことだけができる
		ImGui::DockSpace(dockspaceId_, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_KeepAliveOnly);
		return;
	}

	DrawMenuBar();
	CheckNewWindows();

	// 画面全体を、ウィンドウをドッキングできる場所にする（初めて開いたとき・Reset Layout のときは、既定の配置にする）
	if (resetLayoutRequested_ || ImGui::DockBuilderGetNode(dockspaceId_) == nullptr) {
		BuildDefaultLayout(dockspaceId_);
		resetLayoutRequested_ = false;
	}
	ImGui::DockSpaceOverViewport(dockspaceId_, viewport);
#endif
}

void EditorManager::BuildDefaultLayout([[maybe_unused]] unsigned int dockspaceId) {
#ifdef USE_IMGUI
	// 左: アウトライナ / 中央: ビューポート / 中央の下: ログ / 右上: 詳細パネル / 右下: ゲームやシーンのウィンドウ
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	ImGui::DockBuilderRemoveNode(dockspaceId);
	ImGui::DockBuilderAddNode(dockspaceId, ImGuiDockNodeFlags_DockSpace);
	ImGui::DockBuilderSetNodeSize(dockspaceId, viewport->WorkSize);

	ImGuiID center = dockspaceId;
	ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.25f, nullptr, &center);
	const ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.2f, nullptr, &center);
	const ImGuiID rightTop = ImGui::DockBuilderSplitNode(right, ImGuiDir_Up, 0.45f, nullptr, &right);
	const ImGuiID bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.25f, nullptr, &center);
	ImGui::DockBuilderDockWindow(LogWindow::kWindowName, bottom);
	ImGui::DockBuilderDockWindow(StatsWindow::kWindowName, bottom); // ログと同じ場所に、タブで並べる
	ImGui::DockBuilderDockWindow(ContentBrowser::kWindowName, bottom);
	ImGui::DockBuilderDockWindow(kViewportWindowName, center);
	ImGui::DockBuilderDockWindow(Outliner::kOutlinerWindowName, left);
	ImGui::DockBuilderDockWindow(Outliner::kDetailsWindowName, rightTop);
	for (const std::string& name : rightPanelWindows_) {
		ImGui::DockBuilderDockWindow(name.c_str(), right);
	}
	ImGui::DockBuilderFinish(dockspaceId);
#endif
}

void EditorManager::DrawMenuBar() {
#ifdef USE_IMGUI
	if (!ImGui::BeginMainMenuBar()) {
		return;
	}
	if (ImGui::BeginMenu("エディタ")) {
		if (ImGui::MenuItem("エディタを表示", "F2", enabled_)) {
			SetEnabled(!enabled_);
		}
		if (winApp_ != nullptr && ImGui::MenuItem("全画面", "F11", winApp_->IsFullscreen())) {
			winApp_->ToggleFullscreen();
		}
		ImGui::MenuItem("起動したときに、前のシーンを開く", nullptr, &reopenLastScene_);
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("オンなら、終了したときのシーンから始める（エディタの設定は %s に保存される）", kSettingsPath);
		}
		if (ImGui::MenuItem("配置を元に戻す")) {
			resetLayoutRequested_ = true; // 次のフレームの最初に、既定の配置に戻す
		}
		ImGui::Separator();
		if (ImGui::MenuItem("保存（上書き・置いた物・アニメーションの切り替え・揺れもの）", "Ctrl+S", false, HasUnsavedChanges())) {
			SaveAll();
		}
		if (ImGui::MenuItem("保存した状態に戻す（上書き・置いた物）")) {
			if (GetRevertTargets().empty()) {
				RevertToSaved(); // 捨てる変更がない: ファイルから読み直すだけ
			} else {
				revertPopupRequested_ = true; // 次のフレームで、確かめる
			}
		}
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("保存していない、詳細パネルの上書きと置いた物の変更を捨てて、保存したファイルから読み直す\n"
				"（今のシーンは作り直して、止まった状態から始める。アニメーションの切り替えは、そのウィンドウの「リセット」で戻す）");
		}
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("編集")) {
		const std::string undoLabel = outliner_.GetUndoLabel();
		const std::string redoLabel = outliner_.GetRedoLabel();
		const std::string undoText = undoLabel.empty() ? std::string("元に戻す") : "元に戻す: " + undoLabel;
		const std::string redoText = redoLabel.empty() ? std::string("やり直す") : "やり直す: " + redoLabel;
		if (ImGui::MenuItem(undoText.c_str(), "Ctrl+Z", false, outliner_.CanUndo())) {
			outliner_.Undo();
		}
		if (ImGui::MenuItem(redoText.c_str(), "Ctrl+Y", false, outliner_.CanRedo())) {
			outliner_.Redo();
		}
		ImGui::EndMenu();
	}
	DrawSceneMenu();
	if (ImGui::BeginMenu("配置")) {
		if (ImGui::BeginMenu("置く（ビューポートの中央に）", placement_ != nullptr)) {
			DrawPlaceMenuItems();
			ImGui::EndMenu();
		}
		ImGui::Separator();
		DrawEditMenuItems();
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("表示")) {
		ImGui::MenuItem("グリッド（エディタカメラ）", nullptr, &showGrid_);
		if (ImGui::MenuItem("エディタカメラをリセット")) {
			ResetEditorCamera();
		}
		ImGui::Separator();
		bool controllerOpen = controllerEditor_.IsOpen();
		if (ImGui::MenuItem("アニメーションの切り替え", nullptr, &controllerOpen)) {
			controllerEditor_.SetOpen(controllerOpen);
		}
		bool springOpen = springEditor_.IsOpen();
		if (ImGui::MenuItem("揺れものの設定", nullptr, &springOpen)) {
			springEditor_.SetOpen(springOpen);
		}
		bool timelineOpen = timelineEditor_.IsOpen();
		if (ImGui::MenuItem("表情のタイムライン", nullptr, &timelineOpen)) {
			timelineEditor_.SetOpen(timelineOpen);
		}
		ImGui::EndMenu();
	}
	DrawUnsavedIndicator();
	ImGui::EndMainMenuBar();
	DrawNewScenePopup(); // メニューの外で（メニューの中で開くと、閉じたときに一緒に消えるため）
	DrawManageScenesPopup();
	DrawRevertPopup();
#endif
}

void EditorManager::DrawUI() {
#ifdef USE_IMGUI
	if (!IsEnabled()) {
		ResetViewportState();
		outliner_.UpdatePendingEdit(false);
		return;
	}
	DrawViewport();
	outliner_.DrawOutlinerWindow();
	outliner_.DrawDetailsWindow();
	log_.Draw();
	stats_.Draw();
	content_.Draw();
	controllerEditor_.Draw(placement_);
	springEditor_.Draw(placement_);
	timelineEditor_.Draw(placement_);
	DrawPlacementMarkers();
	DrawSelectionBounds();

	// 項目やギズモを離したら、そこまでの変更を1つの操作として記録する
	outliner_.UpdatePendingEdit(ImGui::IsAnyItemActive() || ImGuizmo::IsUsing());
#endif
}

void EditorManager::DrawSelectionBounds() {
#ifdef USE_IMGUI
	// 選んだものの枠を、ビューポートに線で出す（箱の8つの角をワールドへ移し、12本の辺を結ぶ）。
	// 複数を選んでいるときは、詳細パネルに出しているもの以外を、少し暗く
	if (debugDraw_ == nullptr) {
		return;
	}
	const IInspectable* primary = outliner_.GetSelected();
	for (const IInspectable* selected : outliner_.GetSelection()) {
		const std::optional<InspectorBounds> bounds = selected->GetInspectorBounds();
		if (!bounds) {
			continue;
		}
		Vector4 color = kSelectionColor;
		if (selected != primary) {
			color = { color.x * 0.6f, color.y * 0.6f, color.z * 0.6f, color.w };
		}
		Vector3 corners[8];
		for (int i = 0; i < 8; ++i) {
			const Vector3 local = {
				(i & 1) ? bounds->max.x : bounds->min.x,
				(i & 2) ? bounds->max.y : bounds->min.y,
				(i & 4) ? bounds->max.z : bounds->min.z,
			};
			corners[i] = Transform(local, bounds->world);
		}
		// 角の番号の、1ビットだけ違うもの同士が、辺でつながる
		for (int i = 0; i < 8; ++i) {
			for (int bit = 1; bit < 8; bit <<= 1) {
				if ((i & bit) == 0) {
					debugDraw_->Line(corners[i], corners[i | bit], color);
				}
			}
		}
	}
#endif
}

void EditorManager::DrawPlacementMarkers() {
#ifdef USE_IMGUI
	// 何も描かない置いた物（敵の出る位置など）に、目印の枠と、上向きの線を出す（選んでいるものは、選択の枠が出るので除く）
	if (debugDraw_ == nullptr || placement_ == nullptr) {
		return;
	}
	for (const PlacedObject* object : placement_->GetObjects()) {
		if (!object->ShowsMarker() || outliner_.IsSelected(object)) {
			continue;
		}
		const std::optional<InspectorBounds> bounds = object->GetInspectorBounds();
		if (!bounds) {
			continue;
		}
		const Vector4 color = object->GetMarkerColor();
		Vector3 corners[8];
		for (int i = 0; i < 8; ++i) {
			const Vector3 local = {
				(i & 1) ? bounds->max.x : bounds->min.x,
				(i & 2) ? bounds->max.y : bounds->min.y,
				(i & 4) ? bounds->max.z : bounds->min.z,
			};
			corners[i] = Transform(local, bounds->world);
		}
		for (int i = 0; i < 8; ++i) {
			for (int bit = 1; bit < 8; bit <<= 1) {
				if ((i & bit) == 0) {
					debugDraw_->Line(corners[i], corners[i | bit], color);
				}
			}
		}
		// 上向きの線と、前（ローカルの +Z）向きの線（カメラ・出る位置などの向きが分かるように）
		const Vector3& position = object->GetPosition();
		debugDraw_->Line(position, { position.x, position.y + 1.0f, position.z }, color);
		debugDraw_->Line(Transform({ 0.0f, 0.0f, 0.5f }, bounds->world), Transform({ 0.0f, 0.0f, 1.5f }, bounds->world), color);
	}
#endif
}

void EditorManager::DrawViewport() {
#ifdef USE_IMGUI
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	const bool visible = ImGui::Begin(kViewportWindowName, nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
	ImGui::PopStyleVar();
	CheckViewportDocked();
	if (!visible) {
		// タブの裏に隠れているなど、表示されていない
		ResetViewportState();
		gizmoActive_ = false;
		ImGui::End();
		return;
	}

	// ツールバー: ウィンドウの幅が足りないときは、ホイール（または横のスクロールバー）で左右に動かせる。
	// 横のスクロールバーが出ても、下の画像が動かないよう、その分の高さを先に取っておく
	{
		const ImGuiStyle& style = ImGui::GetStyle();
		const float toolbarHeight = ImGui::GetFrameHeight() + 8.0f + style.ScrollbarSize;
		if (ImGui::BeginChild("##ViewportToolbar", ImVec2(0.0f, toolbarHeight), ImGuiChildFlags_None,
			ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
			DrawViewportToolbar();
			const ImGuiIO& io = ImGui::GetIO();
			const float wheel = io.MouseWheel != 0.0f ? io.MouseWheel : io.MouseWheelH;
			if (wheel != 0.0f && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows)) {
				constexpr float kScrollStep = 60.0f; // ホイール1回で動かす幅（ピクセル）
				ImGui::SetScrollX(ImGui::GetScrollX() - wheel * kScrollStep);
			}
		}
		ImGui::EndChild();
	}
	const bool editorCamera = cameraMgr_->IsDebugCamera();

	// シーンの画像を、ゲームの縦横比を保ったまま、残りの領域の中央に、できるだけ大きく表示する。
	// シーンは、表示する大きさ（ピクセル）そのままで描く（拡大して表示すると、ぼやけて解像度が下がって見えるため）
	const ImVec2 avail = ImGui::GetContentRegionAvail();
	const float scale = (std::min)(avail.x / gameAspect_, avail.y);
	if (scale < 1.0f) {
		ResetViewportState();
		gizmoActive_ = false;
		ImGui::End();
		return;
	}
	const ImVec2 imageSize(std::floor(gameAspect_ * scale), std::floor(scale));
	{
		const ImVec2 framebufferScale = ImGui::GetIO().DisplayFramebufferScale; // 画面の拡大率（ふつうは 1）
		constexpr float kMaxSize = 4096.0f; // とても大きな画面でも、これより大きくしない
		requestedSceneWidth_ = static_cast<uint32_t>(std::clamp(imageSize.x * framebufferScale.x, 16.0f, kMaxSize));
		requestedSceneHeight_ = static_cast<uint32_t>(std::clamp(imageSize.y * framebufferScale.y, 16.0f, kMaxSize));
	}
	const ImVec2 cursor = ImGui::GetCursorPos();
	ImGui::SetCursorPos(ImVec2(cursor.x + (avail.x - imageSize.x) * 0.5f, cursor.y + (avail.y - imageSize.y) * 0.5f));
	ImGui::Image(ImTextureRef(static_cast<ImTextureID>(sceneTexture_.GetSrvGpuHandle().ptr)), imageSize);

	const ImVec2 imageMin = ImGui::GetItemRectMin();
	const bool hovered = ImGui::IsItemHovered();
	imageRect_[0] = imageMin.x;
	imageRect_[1] = imageMin.y;
	imageRect_[2] = imageSize.x;
	imageRect_[3] = imageSize.y;
	AcceptViewportDrop(imageMin.x, imageMin.y, imageSize.x, imageSize.y); // コンテンツブラウザからモデルを落とすと、置く
	if (paused_) {
		DrawPausedOverlay(imageMin.x, imageMin.y);
	}
	viewportHovered_ = hovered;

	// ゲームのカーソル位置は、この画像の範囲を、ゲームの画面として扱う
	input_->SetMouseScreenRect(imageMin.x, imageMin.y, imageSize.x, imageSize.y);

	// エディタカメラのときは、床（XZ 平面）のグリッド・ギズモを出し、クリックで選べる（ImGuizmo）
	gizmoActive_ = false;
	if (editorCamera) {
		const Camera* camera = cameraMgr_->GetActiveCamera();
		ImGuizmo::SetDrawlist();
		ImGuizmo::SetRect(imageMin.x, imageMin.y, imageSize.x, imageSize.y);
		ImGuizmo::SetOrthographic(camera->GetProjectionType() == ProjectionType::kOrthographic);
		if (showGrid_) {
			// ImGuizmo::DrawGrid の色（0x80 の灰色など）は、sRGB の描画先では明るく（白っぽく）出てしまうので、
			// リニアにした、暗めで少し透ける色を渡す。線は、シーンの画像の範囲の外に出さない
			const Matrix4x4 identity = MakeIdentity4x4();
			const ImU32 minorColor = ImGui::ColorConvertFloat4ToU32(LinearColor(0x4A, 0x50, 0x56, 0.6f));
			const ImU32 majorColor = ImGui::ColorConvertFloat4ToU32(LinearColor(0x66, 0x6E, 0x76, 0.8f));
			const ImU32 centerColor = ImGui::ColorConvertFloat4ToU32(LinearColor(0x8A, 0x92, 0x9A, 0.9f));
			ImDrawList* drawList = ImGui::GetWindowDrawList();
			drawList->PushClipRect(imageMin, ImVec2(imageMin.x + imageSize.x, imageMin.y + imageSize.y), true);
			// 1 刻みの線を ±10 の範囲に（10 ごとの線と、原点を通る線は、少し太く明るく）
			ImGuizmo::DrawGridCustomColor(&camera->GetViewMatrix().m[0][0], &camera->GetProjectionMatrix().m[0][0], &identity.m[0][0],
				10.0f, 10.0f, 10, majorColor, minorColor, centerColor);
			drawList->PopClipRect();
		}
		DrawGizmo(imageMin.x, imageMin.y, imageSize.x, imageSize.y);

		// ギズモの外を左クリックしたら、その位置にあるものを選ぶ（何もなければ、選択を外す）。ドラッグなら、範囲で選ぶ
		HandleViewportSelection(imageMin.x, imageMin.y, imageSize.x, imageSize.y, hovered);
	} else {
		selectPressed_ = false;
		boxSelecting_ = false;
	}
	HandleViewportShortcuts(editorCamera);

	// ビューポートの上で押したボタンは、離すまでビューポートの操作とみなす（ドラッグ中に外へ出ても、カメラが止まらないように）。
	// ギズモをつかんだときは除く
	if (hovered && !gizmoActive_ && (ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsMouseClicked(ImGuiMouseButton_Right) || ImGui::IsMouseClicked(ImGuiMouseButton_Middle))) {
		viewportCaptured_ = true;
	}
	if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::IsMouseDown(ImGuiMouseButton_Right) && !ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
		viewportCaptured_ = false;
	}

	ImGui::End();
#endif
}

void EditorManager::DrawViewportToolbar() {
#ifdef USE_IMGUI
	// 再生・一時停止・1コマ送り / ゲームのカメラ・エディタカメラ（デバッグカメラ）の切り替え / グリッド / ギズモの設定
	ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + 6.0f, ImGui::GetCursorPosY() + 4.0f));
	DrawPlayControls();
	ImGui::SameLine(0.0f, 16.0f);
	const bool editorCamera = cameraMgr_->IsDebugCamera();
	if (ImGui::RadioButton("ゲームカメラ", !editorCamera)) {
		cameraMgr_->SetDebugCamera(false);
	}
	ImGui::SameLine();
	if (ImGui::RadioButton("エディタカメラ (F1)", editorCamera)) {
		cameraMgr_->SetDebugCamera(true);
	}
	ImGui::SameLine();
	if (ImGui::Button("リセット##ResetEditorCamera")) {
		ResetEditorCamera();
	}
	if (ImGui::IsItemHovered()) {
		ImGui::SetTooltip("エディタカメラを、初めの位置と向きに戻す\n（エディタカメラの位置は、シーンごとに覚えている）");
	}
	ImGui::SameLine();
	ImGui::Checkbox("グリッド", &showGrid_);

	// 置く: 登録した型の一覧から選んで、ビューポートの中央に置く
	ImGui::SameLine(0.0f, 16.0f);
	ImGui::BeginDisabled(placement_ == nullptr);
	if (ImGui::Button("＋ 置く")) {
		ImGui::OpenPopup("##PlaceMenu");
	}
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
		ImGui::SetTooltip("登録した型を、ビューポートの中央（の先の床）に置く\n（モデルは、コンテンツブラウザからビューポートへドラッグしても置ける）");
	}
	if (ImGui::BeginPopup("##PlaceMenu")) {
		DrawPlaceMenuItems();
		ImGui::EndPopup();
	}

	ImGui::SameLine(0.0f, 16.0f);
	ImGui::BeginDisabled(!editorCamera); // ギズモは、エディタカメラのときだけ使う
	if (ImGui::RadioButton("移動 (W)", gizmoOperation_ == GizmoOperation::kTranslate)) {
		gizmoOperation_ = GizmoOperation::kTranslate;
	}
	ImGui::SameLine();
	if (ImGui::RadioButton("回転 (E)", gizmoOperation_ == GizmoOperation::kRotate)) {
		gizmoOperation_ = GizmoOperation::kRotate;
	}
	ImGui::SameLine();
	if (ImGui::RadioButton("拡大 (R)", gizmoOperation_ == GizmoOperation::kScale)) {
		gizmoOperation_ = GizmoOperation::kScale;
	}
	ImGui::SameLine();
	if (ImGui::Button(gizmoWorld_ ? "ワールド" : "ローカル")) {
		gizmoWorld_ = !gizmoWorld_;
	}
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
		ImGui::SetTooltip("ギズモの軸の向き（クリックで切り替え。拡大は常にローカル）");
	}
	ImGui::SameLine();
	if (ImGui::Button(pivotCenter_ ? "中心: まとめて" : "中心: それぞれ")) {
		pivotCenter_ = !pivotCenter_;
	}
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
		ImGui::SetTooltip("複数を選んでいるときの、回転・拡大の中心（クリックで切り替え）\n"
			"まとめて: 選んだものの真ん中を中心に、全体を回す・広げる（並びごと動く）\n"
			"それぞれ: それぞれの場所で回す・大きくする");
	}
	ImGui::SameLine();
	ImGui::Checkbox("スナップ", &snapEnabled_);
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
		ImGui::SetTooltip("移動 %.1f / 回転 %.0f° / 拡大 %.1f 刻み（Ctrl を押している間は、逆になる）", kSnapTranslate, kSnapRotateDegrees, kSnapScale);
	}
	ImGui::EndDisabled();

	ImGui::SameLine();
	ImGui::TextDisabled("(?)");
	if (ImGui::IsItemHovered()) {
		ImGui::SetTooltip(
			"エディタカメラの操作\n"
			"  右ドラッグ: 回転\n"
			"  右ドラッグ + WASD: 移動\n"
			"  ホイール: 前後に移動\n"
			"  中ボタンでドラッグ: 平行移動\n"
			"\n"
			"選択とギズモ（エディタカメラのとき）\n"
			"  左クリック: 選ぶ（何もないところで、選択を外す）\n"
			"  W / E / R: 移動 / 回転 / 拡大\n"
			"  F: 選んだものにカメラを寄せる（アウトライナのダブルクリックでも）\n"
			"  Ctrl を押しながらドラッグ: スナップの切り替え\n"
			"  Ctrl+クリック: 選んでいるものに足す・外す（まとめて動かせる）\n"
			"  左ドラッグ（何もないところから）: 四角の範囲で選ぶ（Ctrl を押しながらで、足す）\n"
			"  Ctrl+A: すべて選ぶ / Esc: 選択を外す\n"
			"\n"
			"置いた物\n"
			"  Delete: 消す / Ctrl+D: 複製 / Ctrl+C, Ctrl+V: コピー, 貼り付け\n"
			"  名前は、詳細パネルの上で変えられる\n"
			"\n"
			"再生\n"
			"  F5: 一時停止 / 再開\n"
			"  Shift+F5: 停止（シーンを最初の状態に戻す）\n"
			"  F6: 1コマ送り（一時停止中）");
	}
#endif
}

void EditorManager::DrawPlayControls() {
#ifdef USE_IMGUI
	// 再生中: 一時停止ボタン / 一時停止中: 再生ボタン（アクセントの色で、止まっていることを示す）と、1コマ送りボタン
	if (IconButton("##PlayPause", paused_ ? ToolIcon::kPlay : ToolIcon::kPause, paused_)) {
		SetPaused(!paused_);
	}
	if (ImGui::IsItemHovered()) {
		ImGui::SetTooltip(paused_ ? "再開 (F5)" : "一時停止 (F5)");
	}
	ImGui::SameLine(0.0f, 4.0f);
	ImGui::BeginDisabled(!paused_);
	if (IconButton("##Step", ToolIcon::kStep, false)) {
		stepRequested_ = true;
	}
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
		ImGui::SetTooltip("1コマ送り (F6。一時停止中だけ)");
	}
	ImGui::EndDisabled();
	ImGui::SameLine(0.0f, 4.0f);
	if (IconButton("##Stop", ToolIcon::kStop, false)) {
		StopAtStart();
		restartRequested_ = true;
	}
	if (ImGui::IsItemHovered()) {
		ImGui::SetTooltip("停止 (Shift+F5): シーンを最初の状態に戻して、一時停止する\n（▶ で、最初から遊べる。詳細パネルやギズモで変えた値は、上書きとして残る）");
	}
#endif
}

void EditorManager::DrawPausedOverlay([[maybe_unused]] float x, [[maybe_unused]] float y) {
#ifdef USE_IMGUI
	// ビューポートの左上に「停止中」（最初の状態のまま）か「一時停止中」と出す
	const char* text = stopped_ ? "停止中（F5 で再生）" : "一時停止中";
	ImDrawList* drawList = ImGui::GetWindowDrawList();
	const ImVec2 padding(8.0f, 4.0f);
	const ImVec2 textSize = ImGui::CalcTextSize(text);
	const ImVec2 rectMin(x + 8.0f, y + 8.0f);
	const ImVec2 rectMax(rectMin.x + textSize.x + padding.x * 2.0f, rectMin.y + textSize.y + padding.y * 2.0f);
	drawList->AddRectFilled(rectMin, rectMax, ImGui::GetColorU32(ImGuiCol_CheckMark), ImGui::GetStyle().FrameRounding);
	drawList->AddText(ImVec2(rectMin.x + padding.x, rectMin.y + padding.y), ImGui::GetColorU32(ImGuiCol_WindowBg), text);
#endif
}

void EditorManager::HandleViewportShortcuts([[maybe_unused]] bool editorCamera) {
#ifdef USE_IMGUI
	// アウトライナのダブルクリック: エディタカメラにして、選んだものに寄せる
	if (outliner_.ConsumeFocusRequest()) {
		cameraMgr_->SetDebugCamera(true);
		FocusSelected();
	}

	// キー操作は、カーソルがビューポートの上にあり、エディタカメラを右ドラッグで動かしていない（WASD で移動中でない）ときだけ
	if (!editorCamera || !viewportHovered_ || ImGui::IsMouseDown(ImGuiMouseButton_Right) || ImGui::GetIO().WantTextInput) {
		return;
	}
	if (ImGui::IsKeyPressed(ImGuiKey_W, false)) {
		gizmoOperation_ = GizmoOperation::kTranslate;
	}
	if (ImGui::IsKeyPressed(ImGuiKey_E, false)) {
		gizmoOperation_ = GizmoOperation::kRotate;
	}
	if (ImGui::IsKeyPressed(ImGuiKey_R, false)) {
		gizmoOperation_ = GizmoOperation::kScale;
	}
	if (ImGui::IsKeyPressed(ImGuiKey_F, false)) {
		FocusSelected();
	}
	// Ctrl+A: ビューポートで選べるものを、すべて選ぶ / Esc: 選択を外す
	if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_A)) {
		outliner_.SelectAll(true);
	}
	if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !boxSelecting_) {
		outliner_.ClearSelection();
	}
#endif
}

void EditorManager::DrawGizmo([[maybe_unused]] float x, [[maybe_unused]] float y, [[maybe_unused]] float width, [[maybe_unused]] float height) {
#ifdef USE_IMGUI
	// ギズモは、詳細パネルに出しているもの（最後に選んだもの）に出す。複数を選んでいるときは、ほかのものも同じだけ動かす
	IInspectable* selected = outliner_.GetSelected();
	if (selected == nullptr) {
		return;
	}
	const uint32_t supported = selected->GetGizmoOperations();
	if (supported == GizmoOperation::kNone) {
		return;
	}
	// 選んだ操作ができないもの（エミッタの回転など）は、できる操作のうち最初のものにする
	uint32_t operation = gizmoOperation_;
	if ((supported & operation) == 0) {
		operation = (supported & GizmoOperation::kTranslate) ? GizmoOperation::kTranslate
			: (supported & GizmoOperation::kRotate) ? GizmoOperation::kRotate : GizmoOperation::kScale;
	}

	ImGuizmo::OPERATION imguizmoOperation = ImGuizmo::TRANSLATE;
	float snap[3] = { kSnapTranslate, kSnapTranslate, kSnapTranslate };
	if (operation == GizmoOperation::kRotate) {
		imguizmoOperation = ImGuizmo::ROTATE;
		snap[0] = snap[1] = snap[2] = kSnapRotateDegrees;
	} else if (operation == GizmoOperation::kScale) {
		imguizmoOperation = ImGuizmo::SCALE;
		snap[0] = snap[1] = snap[2] = kSnapScale;
	}
	const ImGuizmo::MODE mode = (gizmoWorld_ && operation != GizmoOperation::kScale) ? ImGuizmo::WORLD : ImGuizmo::LOCAL;
	const bool snapping = snapEnabled_ != ImGui::GetIO().KeyCtrl;

	// 複数を選んでいて「中心: まとめて」なら、選んだものの真ん中にギズモを出し、全体を 1 つの物のように動かす
	std::vector<IInspectable*> group;
	for (IInspectable* target : outliner_.GetSelection()) {
		if ((target->GetGizmoOperations() & operation) != 0) {
			group.push_back(target);
		}
	}
	if (pivotCenter_ && group.size() > 1) {
		DrawGroupGizmo(selected, group, operation, static_cast<int>(imguizmoOperation), static_cast<int>(mode), snapping ? snap : nullptr);
		return;
	}
	groupGizmoScale_ = { 1.0f, 1.0f, 1.0f };

	const InspectorTransform before = selected->GetGizmoTransform();
	InspectorTransform transform = before;
	Matrix4x4 matrix = MakeAffineMatrix(transform.scale, transform.rotate, transform.translate);
	const Camera* camera = cameraMgr_->GetActiveCamera();
	const bool changed = ImGuizmo::Manipulate(&camera->GetViewMatrix().m[0][0], &camera->GetProjectionMatrix().m[0][0],
		imguizmoOperation, mode, &matrix.m[0][0], nullptr, snapping ? snap : nullptr);
	gizmoActive_ = ImGuizmo::IsOver() || ImGuizmo::IsUsing();
	if (!changed) {
		return;
	}

	// 動かした行列から、今の操作の成分だけを取り出す（ほかの成分は、計算の誤差で変わらないよう、元のまま）
	if (operation == GizmoOperation::kTranslate) {
		transform.translate = { matrix.m[3][0], matrix.m[3][1], matrix.m[3][2] };
	} else if (operation == GizmoOperation::kScale) {
		transform.scale = ExtractScale(matrix);
	} else {
		transform.rotate = ExtractRotation(matrix, transform.rotate);
	}
	static constexpr const char* kActionNames[] = { "移動", "回転", "拡大" };
	outliner_.BeginSelectedEdit(kActionNames[operation == GizmoOperation::kTranslate ? 0 : operation == GizmoOperation::kRotate ? 1 : 2]);
	selected->SetGizmoTransform(transform);

	// ほかに選んでいるもの: 同じだけ動かす（移動は足す、回転は角度を足す（それぞれの場所で回る）、拡大は倍率を掛ける）
	auto ratio = [](float now, float old) { return std::fabs(old) > 1e-6f ? now / old : 1.0f; };
	for (IInspectable* other : outliner_.GetSelection()) {
		if (other == selected || (other->GetGizmoOperations() & operation) == 0) {
			continue;
		}
		InspectorTransform otherTransform = other->GetGizmoTransform();
		if (operation == GizmoOperation::kTranslate) {
			otherTransform.translate = otherTransform.translate + (transform.translate - before.translate);
		} else if (operation == GizmoOperation::kRotate) {
			otherTransform.rotate = otherTransform.rotate + (transform.rotate - before.rotate);
		} else {
			otherTransform.scale = {
				otherTransform.scale.x * ratio(transform.scale.x, before.scale.x),
				otherTransform.scale.y * ratio(transform.scale.y, before.scale.y),
				otherTransform.scale.z * ratio(transform.scale.z, before.scale.z),
			};
		}
		other->SetGizmoTransform(otherTransform);
	}
	outliner_.NotifySelectedChanged(); // 上書きとして記録する（選んでいるものすべて）
#endif
}

bool EditorManager::MouseRay([[maybe_unused]] float x, [[maybe_unused]] float y, [[maybe_unused]] float width, [[maybe_unused]] float height,
	[[maybe_unused]] Vector3& outOrigin, [[maybe_unused]] Vector3& outDirection) const {
#ifdef USE_IMGUI
	// カーソルの位置を、ゲーム画面のピクセル座標にして、そこを通る視線を作る
	if (width <= 0.0f || height <= 0.0f || cameraMgr_->GetActiveCamera() == nullptr) {
		return false;
	}
	const ImVec2 mouse = ImGui::GetMousePos();
	const Vector2 screen = {
		(mouse.x - x) / width * static_cast<float>(WinApp::kClientWidth),
		(mouse.y - y) / height * static_cast<float>(WinApp::kClientHeight),
	};
	const Ray ray = cameraMgr_->GetActiveCamera()->ScreenToRay(screen);
	outOrigin = ray.origin;
	outDirection = ray.direction;
	return true;
#else
	return false;
#endif
}

void EditorManager::AcceptViewportDrop([[maybe_unused]] float x, [[maybe_unused]] float y, [[maybe_unused]] float width, [[maybe_unused]] float height) {
#ifdef USE_IMGUI
	if (placement_ == nullptr || !ImGui::BeginDragDropTarget()) {
		return;
	}
	if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(AssetCatalog::kDragPayloadType)) {
		const std::string path(static_cast<const char*>(payload->Data));
		if (AssetCatalog::KindOf(AssetCatalog::ToPath(path)) == AssetKind::kModel) {
			// 置く位置: カーソルの先の、床（高さ 0 の面）。床に向いていなければ、カメラの前 10 の位置
			Vector3 origin{};
			Vector3 direction{};
			Vector3 position = { 0.0f, 0.0f, 0.0f };
			if (MouseRay(x, y, width, height, origin, direction)) {
				const float t = std::fabs(direction.y) > 1e-4f ? -origin.y / direction.y : -1.0f;
				position = (t > 0.0f && t < 1000.0f) ? origin + direction * t : origin + direction * 10.0f;
			}
			PlacedObject* placed = placement_->AddModel(path, position);
			outliner_.SetSelected(placed);
			DebugUtil::Log("[Editor] 置きました: " + placed->GetName() + "（" + path + "）\n");
		} else {
			DebugUtil::Log("[Editor] ビューポートに置けるのは、モデル（.obj / .gltf / .glb / .vrm）だけです: " + path + "\n");
		}
	}
	ImGui::EndDragDropTarget();
#endif
}

void EditorManager::SetPlacement(ScenePlacement* placement) {
	// シーンを出るとき: エディタカメラの位置を、そのシーンのものとして覚える / 入るとき: そのシーンの位置に戻す
	if (placement_ != nullptr && placement_ != placement) {
		StoreEditorCameraPose(placement_->GetSceneName());
	}
	placement_ = placement;
	if (placement_ != nullptr) {
		RestoreEditorCameraPose(placement_->GetSceneName());
		// 消した・名前を変えたシーンの位置は、もう使わないので捨てる
		if (sceneManager_ != nullptr) {
			std::erase_if(cameraPoses_, [this](const auto& item) { return !sceneManager_->IsRegistered(item.first); });
		}
	}
}

void EditorManager::StoreEditorCameraPose(const std::string& scene) {
	if (scene.empty() || cameraMgr_ == nullptr || cameraMgr_->GetDebugCamera() == nullptr) {
		return;
	}
	const Camera& camera = cameraMgr_->GetDebugCamera()->GetCamera();
	cameraPoses_[scene] = CameraPose{ camera.GetTranslate(), camera.GetRotate() };
}

void EditorManager::RestoreEditorCameraPose(const std::string& scene) {
	if (cameraMgr_ == nullptr || cameraMgr_->GetDebugCamera() == nullptr) {
		return;
	}
	auto found = cameraPoses_.find(scene);
	if (found != cameraPoses_.end()) {
		cameraMgr_->GetDebugCamera()->SetPose(found->second.translate, found->second.rotate);
	} else {
		cameraMgr_->GetDebugCamera()->ResetPose(); // まだ覚えていないシーン: 初めの位置
	}
}

void EditorManager::ResetEditorCamera() {
	if (cameraMgr_ != nullptr && cameraMgr_->GetDebugCamera() != nullptr) {
		cameraMgr_->GetDebugCamera()->ResetPose();
		DebugUtil::Log("[Editor] エディタカメラを、初めの位置に戻しました\n");
	}
}

std::vector<IInspectable*> EditorManager::GetSelectedPlaced() const {
	std::vector<IInspectable*> result;
	if (placement_ == nullptr) {
		return result;
	}
	for (IInspectable* target : outliner_.GetSelection()) {
		if (placement_->Contains(target)) {
			result.push_back(target);
		}
	}
	return result;
}

void EditorManager::DeleteSelected() {
	const std::vector<IInspectable*> targets = GetSelectedPlaced();
	if (targets.empty()) {
		return; // 消せるのは、エディタで置いた物だけ（コードで作ったものは、コードが持つ）
	}
	const size_t count = placement_->RemoveMany(targets);
	DebugUtil::Log("[Editor] 置いた物を " + std::to_string(count) + " 個消しました（Ctrl+Z で元に戻せます。Ctrl+S で、配置のファイルにも反映します）\n");
}

void EditorManager::DuplicateSelected() {
	const std::vector<IInspectable*> targets = GetSelectedPlaced();
	if (targets.empty()) {
		return;
	}
	const std::vector<PlacedObject*> added = placement_->Duplicate(targets);
	std::vector<const IInspectable*> select(added.begin(), added.end());
	outliner_.SetSelection(select);
}

void EditorManager::CopySelected() {
	const std::vector<IInspectable*> targets = GetSelectedPlaced();
	if (targets.empty()) {
		return;
	}
	clipboard_ = placement_->Capture(targets);
	pasteCount_ = 0;
	DebugUtil::Log("[Editor] 置いた物を " + std::to_string(clipboard_.size()) + " 個コピーしました（Ctrl+V で貼り付け）\n");
}

void EditorManager::PasteClipboard() {
	if (placement_ == nullptr || clipboard_.empty()) {
		return;
	}
	// 貼るたびに、少しずつずらす（同じ場所に重ならないように）
	++pasteCount_;
	const Vector3 offset = { static_cast<float>(pasteCount_), 0.0f, 0.0f };
	const std::string label = clipboard_.size() == 1 ? clipboard_.front().name + " を貼り付け" : std::to_string(clipboard_.size()) + " 個を貼り付け";
	const std::vector<PlacedObject*> added = placement_->AddFromData(clipboard_, offset, label);
	std::vector<const IInspectable*> select(added.begin(), added.end());
	outliner_.SetSelection(select);
}

Vector3 EditorManager::ViewportCenterPoint() const {
	// ビューポートの中央を通る視線が、床（高さ 0 の面）に当たる位置。床に向いていなければ、カメラの前 10 の位置
	const Camera* camera = cameraMgr_ != nullptr ? cameraMgr_->GetActiveCamera() : nullptr;
	if (camera == nullptr) {
		return { 0.0f, 0.0f, 0.0f };
	}
	const Ray ray = camera->ScreenToRay({ static_cast<float>(WinApp::kClientWidth) * 0.5f, static_cast<float>(WinApp::kClientHeight) * 0.5f });
	const float t = std::fabs(ray.direction.y) > 1e-4f ? -ray.origin.y / ray.direction.y : -1.0f;
	return (t > 0.0f && t < 1000.0f) ? ray.origin + ray.direction * t : ray.origin + ray.direction * 10.0f;
}

void EditorManager::PlaceType(const std::string& typeName) {
	if (placement_ == nullptr) {
		return;
	}
	PlacedObject* placed = placement_->Add(typeName, ViewportCenterPoint());
	outliner_.SetSelected(placed);
	DebugUtil::Log("[Editor] 置きました: " + placed->GetName() + "（" + typeName + "）\n");
}

void EditorManager::DrawPlaceMenuItems() {
#ifdef USE_IMGUI
	if (registry_ == nullptr || registry_->GetTypes().empty()) {
		ImGui::TextDisabled("置ける型がありません（RegisterPlaceable で登録する）");
		return;
	}
	for (const PlaceableRegistry::TypeInfo& info : registry_->GetTypes()) {
		const std::string label = info.displayName + "##" + info.typeName;
		if (ImGui::MenuItem(label.c_str())) {
			PlaceType(info.typeName);
		}
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("型: %s", info.typeName.c_str());
		}
	}
#endif
}

void EditorManager::DrawEditMenuItems() {
#ifdef USE_IMGUI
	const bool hasPlaced = !GetSelectedPlaced().empty();
	if (ImGui::MenuItem("複製", "Ctrl+D", false, hasPlaced)) {
		DuplicateSelected();
	}
	if (ImGui::MenuItem("コピー", "Ctrl+C", false, hasPlaced)) {
		CopySelected();
	}
	if (ImGui::MenuItem("貼り付け", "Ctrl+V", false, placement_ != nullptr && !clipboard_.empty())) {
		PasteClipboard();
	}
	if (ImGui::MenuItem("消す", "Delete", false, hasPlaced)) {
		DeleteSelected();
	}
	if (!hasPlaced && outliner_.GetSelected() != nullptr) {
		ImGui::TextDisabled("（コードで作ったものは、複製・消すはできません）");
	}
#endif
}

void EditorManager::SaveAll() {
	outliner_.SaveOverrides();
	if (placement_ != nullptr) {
		placement_->Save();
	}
	if (controllerEditor_.HasUnsavedChanges()) {
		(void)controllerEditor_.Save();
	}
	if (springEditor_.HasUnsavedChanges()) {
		(void)springEditor_.Save();
	}
	if (timelineEditor_.HasUnsavedChanges()) {
		(void)timelineEditor_.Save();
	}
}

void EditorManager::OpenSpringBoneEditor([[maybe_unused]] const std::string& modelPath) {
#ifdef USE_IMGUI
	SetEnabled(true);
	springEditor_.Open(modelPath);
#endif
}

bool EditorManager::MoveAsset(const std::string& from, const std::string& to, std::string& message) {
	if (HasUnsavedChanges()) {
		message = "保存していない変更があります。先に保存してください（Ctrl+S）。\n"
			"（シーンの配置などに書いてあるパスも書き換えるため）";
		return false;
	}
	// .gltf・.obj は、一緒に使うファイル（.bin・.mtl・画像）を、同じフォルダから読む
	auto folderOf = [](const std::string& path) {
		const size_t slash = path.find_last_of('/');
		return slash == std::string::npos ? std::string() : path.substr(0, slash);
	};
	auto lowerExtension = [](const std::string& path) {
		const size_t dot = path.find_last_of('.');
		std::string extension = dot == std::string::npos ? std::string() : path.substr(dot);
		for (char& c : extension) {
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		}
		return extension;
	};
	const std::string extension = lowerExtension(from);
	if ((extension == ".gltf" || extension == ".obj") && folderOf(from) != folderOf(to)) {
		message = extension + " は、一緒に使うファイル（.bin・.mtl・画像）を同じフォルダから読むので、ここでは別のフォルダへ動かせません。\n"
			"エクスプローラーで、まとめて動かしてください（名前を変えるのはできます）";
		return false;
	}
	if (lowerExtension(to) != extension) {
		message = "拡張子は変えられません（" + extension + " のままにしてください）";
		return false;
	}
	std::vector<std::pair<std::string, std::string>> moved;
	std::string error;
	if (!AssetCatalog::MoveWithCompanions(from, to, moved, error)) {
		message = error;
		return false;
	}
	// Resource の中の .json に書いてあるパスを書き換える
	int changedFiles = 0;
	for (const auto& [before, after] : moved) {
		changedFiles += AssetCatalog::ReplacePathInJsonFiles(AssetCatalog::kRootDirectory, before, after);
	}
	// 開いている編集のウィンドウも、新しいファイルを開き直す（保存していない変更がないので、そのまま読み直せる）
	for (const auto& [before, after] : moved) {
		if (timelineEditor_.GetModelPath() == before) {
			timelineEditor_.Open(after);
		}
		if (springEditor_.GetModelPath() == before) {
			springEditor_.Open(after);
		}
		if (controllerEditor_.GetPath() == before) {
			controllerEditor_.Open(after);
		}
	}
	// 書き換えた配置・上書きを読み直すため、シーンを最初からにする
	StopAtStart();
	restartRequested_ = true;
	std::string log = "[Editor] 動かしました: " + from + " → " + to;
	for (size_t i = 1; i < moved.size(); ++i) {
		log += "（一緒に: " + AssetCatalog::FileNameOf(moved[i].second) + "）";
	}
	DebugUtil::Log(log + "。パスを書き換えたファイル: " + std::to_string(changedFiles) + " 個\n");
	return true;
}

void EditorManager::OpenExpressionTimeline([[maybe_unused]] const std::string& modelPath, [[maybe_unused]] const std::string& previewModel,
	[[maybe_unused]] const std::string& file, [[maybe_unused]] const std::string& clip, [[maybe_unused]] bool selectAnimation) {
#ifdef USE_IMGUI
	SetEnabled(true);
	timelineEditor_.Open(modelPath, previewModel, file, clip, selectAnimation);
#endif
}

void EditorManager::AddUnsavedChangesSource(const std::string& label, std::function<bool()> hasUnsavedChanges) {
	unsavedSources_.push_back({ label, std::move(hasUnsavedChanges) });
}

std::vector<std::string> EditorManager::GetRevertTargets() const {
	std::vector<std::string> targets;
	if (outliner_.HasUnsavedChanges()) {
		targets.emplace_back("詳細パネルの上書き");
	}
	if (placement_ != nullptr && placement_->HasUnsavedChanges()) {
		targets.emplace_back("置いた物（" + placement_->GetSceneName() + "）");
	}
	if (unsavedPlacements_ != nullptr) {
		for (const std::string& name : unsavedPlacements_->GetSceneNames()) {
			targets.emplace_back("置いた物（" + name + "）");
		}
	}
	return targets;
}

void EditorManager::RevertToSaved() {
	outliner_.ReloadOverrides(); // 上書き: すべてのシーンの分を、ファイルから読み直す
	if (unsavedPlacements_ != nullptr) {
		unsavedPlacements_->DiscardAll(); // 置いた物: 保存していない分を捨てる
	}
	// 今のシーンを作り直す（置いた物を、保存したファイルから作る）。止まった状態から始める
	StopAtStart();
	restartRequested_ = true;
	DebugUtil::Log("[Editor] 保存した状態に戻しました（上書き・置いた物）\n");
}

void EditorManager::DrawRevertPopup() {
#ifdef USE_IMGUI
	constexpr const char* kPopupName = "保存した状態に戻す###RevertToSaved";
	if (revertPopupRequested_) {
		ImGui::OpenPopup(kPopupName);
		revertPopupRequested_ = false;
	}
	if (!ImGui::BeginPopupModal(kPopupName, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		return;
	}
	ImGui::TextUnformatted("保存していない、次の変更を捨てて、保存した状態に戻しますか？（元に戻せません）");
	for (const std::string& target : GetRevertTargets()) {
		ImGui::BulletText("%s", target.c_str());
	}
	ImGui::TextDisabled("今のシーンは作り直して、止まった状態から始めます");
	ImGui::Spacing();
	if (ImGui::Button("戻す")) {
		RevertToSaved();
		ImGui::CloseCurrentPopup();
	}
	ImGui::SameLine();
	if (ImGui::Button("やめる") || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
#endif
}

void EditorManager::DrawUnsavedIndicator() {
#ifdef USE_IMGUI
	// 何に、保存していない変更があるか
	std::vector<std::string> labels;
	if (outliner_.HasUnsavedChanges()) {
		labels.emplace_back("詳細パネルの上書き");
	}
	if (placement_ != nullptr && placement_->HasUnsavedChanges()) {
		labels.emplace_back("置いた物（" + placement_->GetSceneName() + "）");
	}
	if (controllerEditor_.HasUnsavedChanges()) {
		labels.emplace_back("アニメーションの切り替え（" + AssetCatalog::FileNameOf(controllerEditor_.GetPath()) + "）");
	}
	if (springEditor_.HasUnsavedChanges()) {
		labels.emplace_back("揺れものの設定（" + AssetCatalog::FileNameOf(springEditor_.GetProfilePath()) + "）");
	}
	if (timelineEditor_.HasUnsavedChanges()) {
		labels.emplace_back("表情のタイムライン（" + AssetCatalog::FileNameOf(timelineEditor_.GetTimelinePath()) + "）");
	}
	bool onlyCtrlS = true; // Ctrl+S で、すべて保存できるか
	if (unsavedPlacements_ != nullptr) {
		for (const std::string& name : unsavedPlacements_->GetSceneNames()) {
			labels.push_back("置いた物（" + name + "。そのシーンを開いて保存）");
			onlyCtrlS = false;
		}
	}
	for (const UnsavedSource& source : unsavedSources_) {
		if (source.hasUnsavedChanges && source.hasUnsavedChanges()) {
			labels.push_back(source.label + "（その画面で保存）");
			onlyCtrlS = false;
		}
	}
	if (labels.empty()) {
		return;
	}
	// メニューバーの、最後のメニュー（表示）のすぐ右に出す
	const char* text = "(未保存の変更があります)";
	ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetStyle().ItemSpacing.x);
	ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.35f, 1.0f), "%s", text);
	if (ImGui::IsItemHovered()) {
		std::string tooltip = "保存していない変更:\n";
		for (const std::string& label : labels) {
			tooltip += "  ・" + label + "\n";
		}
		tooltip += onlyCtrlS ? "Ctrl+S で、すべて保存します" : "Ctrl+S で、エディタの分を保存します";
		ImGui::SetTooltip("%s", tooltip.c_str());
	}
#endif
}

void EditorManager::OpenAnimationController([[maybe_unused]] const std::string& path, [[maybe_unused]] const std::string& previewModel) {
#ifdef USE_IMGUI
	SetEnabled(true);
	controllerEditor_.Open(path, previewModel);
#endif
}

bool EditorManager::HasUnsavedChanges() const {
	if (outliner_.HasUnsavedChanges() || (placement_ != nullptr && placement_->HasUnsavedChanges()) || controllerEditor_.HasUnsavedChanges() ||
		springEditor_.HasUnsavedChanges() || timelineEditor_.HasUnsavedChanges()) {
		return true;
	}
	if (unsavedPlacements_ != nullptr && !unsavedPlacements_->IsEmpty()) {
		return true;
	}
	for (const UnsavedSource& source : unsavedSources_) {
		if (source.hasUnsavedChanges && source.hasUnsavedChanges()) {
			return true;
		}
	}
	return false;
}

void EditorManager::DrawGroupGizmo([[maybe_unused]] IInspectable* primary, [[maybe_unused]] const std::vector<IInspectable*>& group,
	[[maybe_unused]] uint32_t operation, [[maybe_unused]] int imguizmoOperation, [[maybe_unused]] int mode, [[maybe_unused]] const float* snap) {
#ifdef USE_IMGUI
	// ギズモの場所: 選んだものの位置の真ん中。向きは、詳細パネルに出しているもの（ローカルのとき）
	Vector3 pivot = { 0.0f, 0.0f, 0.0f };
	for (IInspectable* target : group) {
		pivot = pivot + target->GetGizmoTransform().translate;
	}
	pivot = pivot * (1.0f / static_cast<float>(group.size()));
	const Vector3 axesRotate = primary->GetGizmoTransform().rotate;

	// 拡大は、ドラッグを始めてからの倍率をギズモに持たせる（ImGuizmo は、ドラッグの始めからの倍率を返すため）
	if (!ImGuizmo::IsUsing()) {
		groupGizmoScale_ = { 1.0f, 1.0f, 1.0f };
	}
	const Matrix4x4 before = MakeAffineMatrix(groupGizmoScale_, axesRotate, pivot);
	Matrix4x4 matrix = before;
	const Camera* camera = cameraMgr_->GetActiveCamera();
	const bool changed = ImGuizmo::Manipulate(&camera->GetViewMatrix().m[0][0], &camera->GetProjectionMatrix().m[0][0],
		static_cast<ImGuizmo::OPERATION>(imguizmoOperation), static_cast<ImGuizmo::MODE>(mode), &matrix.m[0][0], nullptr, snap);
	gizmoActive_ = ImGuizmo::IsOver() || ImGuizmo::IsUsing();
	if (!changed) {
		return;
	}
	static constexpr const char* kActionNames[] = { "移動", "回転", "拡大" };
	outliner_.BeginSelectedEdit(kActionNames[operation == GizmoOperation::kTranslate ? 0 : operation == GizmoOperation::kRotate ? 1 : 2]);

	if (operation == GizmoOperation::kTranslate) {
		// 移動: みんな同じだけ動かす
		const Vector3 delta = { matrix.m[3][0] - pivot.x, matrix.m[3][1] - pivot.y, matrix.m[3][2] - pivot.z };
		for (IInspectable* target : group) {
			InspectorTransform transform = target->GetGizmoTransform();
			transform.translate = transform.translate + delta;
			target->SetGizmoTransform(transform);
		}
	} else if (operation == GizmoOperation::kRotate) {
		// 回転: 真ん中を中心に、全体を回す（位置も向きも。このフレームで回した分 = 前の行列の逆 × 今の行列）
		const Matrix4x4 delta = Multiply(Inverse(before), matrix);
		for (IInspectable* target : group) {
			InspectorTransform transform = target->GetGizmoTransform();
			const Matrix4x4 moved = Multiply(MakeAffineMatrix(transform.scale, transform.rotate, transform.translate), delta);
			transform.translate = { moved.m[3][0], moved.m[3][1], moved.m[3][2] };
			transform.rotate = ExtractRotation(moved, transform.rotate);
			target->SetGizmoTransform(transform);
		}
	} else {
		// 拡大: 真ん中からの距離を、ギズモの軸の向きで広げ、それぞれの大きさにも同じ倍率を掛ける
		const Vector3 scale = ExtractScale(matrix);
		auto ratio = [](float now, float old) { return std::fabs(old) > 1e-6f ? now / old : 1.0f; };
		const Vector3 factor = { ratio(scale.x, groupGizmoScale_.x), ratio(scale.y, groupGizmoScale_.y), ratio(scale.z, groupGizmoScale_.z) };
		groupGizmoScale_ = scale;
		const Matrix4x4 axes = MakeAffineMatrix({ 1.0f, 1.0f, 1.0f }, axesRotate, { 0.0f, 0.0f, 0.0f }); // 行 = ギズモの軸（ワールドでの向き）
		for (IInspectable* target : group) {
			InspectorTransform transform = target->GetGizmoTransform();
			const Vector3 offset = transform.translate - pivot;
			Vector3 moved = pivot;
			for (int axis = 0; axis < 3; ++axis) {
				const Vector3 direction = { axes.m[axis][0], axes.m[axis][1], axes.m[axis][2] };
				const float along = offset.x * direction.x + offset.y * direction.y + offset.z * direction.z;
				const float f = axis == 0 ? factor.x : axis == 1 ? factor.y : factor.z;
				moved = moved + direction * (along * f);
			}
			transform.translate = moved;
			transform.scale = { transform.scale.x * factor.x, transform.scale.y * factor.y, transform.scale.z * factor.z };
			target->SetGizmoTransform(transform);
		}
	}
	outliner_.NotifySelectedChanged(); // 上書きとして記録する（選んでいるものすべて）
#endif
}

void EditorManager::HandleViewportSelection([[maybe_unused]] float x, [[maybe_unused]] float y, [[maybe_unused]] float width, [[maybe_unused]] float height, [[maybe_unused]] bool hovered) {
#ifdef USE_IMGUI
	const ImVec2 mouse = ImGui::GetMousePos();
	if (hovered && !gizmoActive_ && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
		selectPressed_ = true;
		boxSelecting_ = false;
		selectStart_[0] = mouse.x;
		selectStart_[1] = mouse.y;
	}
	if (!selectPressed_) {
		return;
	}
	if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
		// 少し動かしたら、範囲選択にする（四角を出す）
		constexpr float kDragThreshold = 4.0f;
		if (!boxSelecting_ && (std::fabs(mouse.x - selectStart_[0]) > kDragThreshold || std::fabs(mouse.y - selectStart_[1]) > kDragThreshold)) {
			boxSelecting_ = true;
		}
		if (boxSelecting_) {
			ImDrawList* drawList = ImGui::GetWindowDrawList();
			drawList->PushClipRect(ImVec2(x, y), ImVec2(x + width, y + height), true);
			const ImVec2 a(selectStart_[0], selectStart_[1]);
			const ImVec4 accent = ImGui::GetStyleColorVec4(ImGuiCol_CheckMark);
			drawList->AddRectFilled(a, mouse, ImGui::ColorConvertFloat4ToU32(ImVec4(accent.x, accent.y, accent.z, 0.12f)));
			drawList->AddRect(a, mouse, ImGui::ColorConvertFloat4ToU32(ImVec4(accent.x, accent.y, accent.z, 0.9f)));
			drawList->PopClipRect();
		}
		return;
	}
	// 離した: ドラッグしていたら範囲で、していなければ、その位置のもので選ぶ（Ctrl なら、今の選択に足す）
	const bool additive = ImGui::GetIO().KeyCtrl;
	if (boxSelecting_) {
		BoxSelect(x, y, width, height,
			(std::min)(selectStart_[0], mouse.x), (std::min)(selectStart_[1], mouse.y),
			(std::max)(selectStart_[0], mouse.x), (std::max)(selectStart_[1], mouse.y), additive);
	} else {
		PickInViewport(x, y, width, height);
	}
	selectPressed_ = false;
	boxSelecting_ = false;
#endif
}

void EditorManager::BoxSelect([[maybe_unused]] float x, [[maybe_unused]] float y, [[maybe_unused]] float width, [[maybe_unused]] float height,
	[[maybe_unused]] float minX, [[maybe_unused]] float minY, [[maybe_unused]] float maxX, [[maybe_unused]] float maxY, [[maybe_unused]] bool additive) {
#ifdef USE_IMGUI
	const Camera* camera = cameraMgr_->GetActiveCamera();
	if (camera == nullptr) {
		return;
	}
	const Matrix4x4& viewProjection = camera->GetViewProjectionMatrix();
	// 枠の中心を画面に写して、四角の中にあるか（カメラの後ろにあるものは選ばない）
	outliner_.SelectWhere([&](const InspectorBounds& bounds) {
		const Vector3 center = Transform((bounds.min + bounds.max) * 0.5f, bounds.world);
		const Matrix4x4& m = viewProjection;
		const float clipX = center.x * m.m[0][0] + center.y * m.m[1][0] + center.z * m.m[2][0] + m.m[3][0];
		const float clipY = center.x * m.m[0][1] + center.y * m.m[1][1] + center.z * m.m[2][1] + m.m[3][1];
		const float clipW = center.x * m.m[0][3] + center.y * m.m[1][3] + center.z * m.m[2][3] + m.m[3][3];
		if (clipW <= 1.0e-5f) {
			return false;
		}
		const float screenX = x + (clipX / clipW * 0.5f + 0.5f) * width;
		const float screenY = y + (0.5f - clipY / clipW * 0.5f) * height;
		return screenX >= minX && screenX <= maxX && screenY >= minY && screenY <= maxY;
	}, additive);
#endif
}

void EditorManager::PickInViewport([[maybe_unused]] float x, [[maybe_unused]] float y, [[maybe_unused]] float width, [[maybe_unused]] float height) {
#ifdef USE_IMGUI
	// カーソルの位置を通る視線で選ぶ（Ctrl+クリックなら、選んでいるものに足す・外す）
	Vector3 origin{};
	Vector3 direction{};
	if (MouseRay(x, y, width, height, origin, direction)) {
		outliner_.PickByRay(origin, direction, ImGui::GetIO().KeyCtrl);
	}
#endif
}

void EditorManager::FocusSelected() {
#ifdef USE_IMGUI
	// 選んだものの枠が収まる距離まで、エディタカメラを寄せる（向きはそのまま）
	const IInspectable* selected = outliner_.GetSelected();
	if (selected == nullptr || cameraMgr_->GetDebugCamera() == nullptr) {
		return;
	}
	const std::optional<InspectorBounds> bounds = selected->GetInspectorBounds();
	Vector3 center = { 0.0f, 0.0f, 0.0f };
	float radius = 1.0f;
	if (bounds) {
		const Vector3 localCenter = (bounds->min + bounds->max) * 0.5f;
		center = Transform(localCenter, bounds->world);
		radius = Length(Transform(bounds->max, bounds->world) - center);
	} else if (selected->GetGizmoOperations() != GizmoOperation::kNone) {
		center = selected->GetGizmoTransform().translate;
	} else {
		return;
	}
	cameraMgr_->GetDebugCamera()->Focus(center, (std::max)(radius * 2.5f, 1.0f));
#endif
}

void EditorManager::CheckNewWindows() {
#ifdef USE_IMGUI
	// 起動後に1度だけ: 前の版の配置（imgui.ini）に、アウトライナ・詳細パネルの記録がなければ、既定の配置にする
	// （記録のない新しいウィンドウは、ドッキングされずに浮いた状態で出てしまうため）
	if (newWindowsChecked_) {
		return;
	}
	newWindowsChecked_ = true;
	for (const char* name : { Outliner::kOutlinerWindowName, Outliner::kDetailsWindowName, LogWindow::kWindowName, StatsWindow::kWindowName, ContentBrowser::kWindowName }) {
		if (ImGui::FindWindowSettingsByID(ImHashStr(name)) == nullptr) {
			resetLayoutRequested_ = true;
		}
	}
#endif
}

void EditorManager::CheckViewportDocked() {
#ifdef USE_IMGUI
	// 起動後に1度だけ: ビューポートが、画面全体のドッキングの場所に入っていなければ（以前の配置がばらばらのまま保存されていたなど）、
	// 次のフレームで既定の配置に戻す（ビューポートの Begin の中で呼ぶ）
	if (layoutChecked_) {
		return;
	}
	layoutChecked_ = true;
	ImGuiDockNode* node = ImGui::DockBuilderGetNode(ImGui::GetWindowDockID());
	if (node == nullptr || ImGui::DockNodeGetRootNode(node)->ID != dockspaceId_) {
		resetLayoutRequested_ = true;
	}
#endif
}

void EditorManager::BeginSceneRender([[maybe_unused]] ID3D12GraphicsCommandList* commandList) {
#ifdef USE_IMGUI
	if (IsEnabled()) {
		// ビューポートの大きさが変わったら、シーンを描くテクスチャも、その大きさに作り直す（前のものを GPU が使い終わってから）
		if (requestedSceneWidth_ > 0 && requestedSceneHeight_ > 0 &&
			(requestedSceneWidth_ != sceneTexture_.GetWidth() || requestedSceneHeight_ != sceneTexture_.GetHeight())) {
			dxCommon_->WaitIdle();
			sceneTexture_.Resize(requestedSceneWidth_, requestedSceneHeight_);
		}
		sceneTexture_.BeginRender(commandList);
		dxCommon_->SetSceneHeight(static_cast<float>(sceneTexture_.GetHeight()));
	}
#endif
}

void EditorManager::EndSceneRender([[maybe_unused]] ID3D12GraphicsCommandList* commandList) {
#ifdef USE_IMGUI
	if (IsEnabled()) {
		sceneTexture_.EndRender(commandList);
		dxCommon_->BindBackBuffer(); // この後の ImGui は、画面に描く
	}
#endif
}

void EditorManager::DrawSceneMenu() {
#ifdef USE_IMGUI
	if (sceneManager_ == nullptr || !ImGui::BeginMenu("シーン")) {
		return;
	}
	// 登録したシーン（押すと切り替える。保存していない置いた物は、また入ったときに戻る）
	const std::string& current = sceneManager_->GetCurrentSceneName();
	for (const std::string& name : sceneManager_->GetSceneNames()) {
		const std::string label = dataSceneManager_->IsDataScene(name) ? name + "（データ）" : name;
		if (ImGui::MenuItem(label.c_str(), nullptr, name == current)) {
			sceneManager_->ChangeScene(name);
			StopAtStart(); // 切り替えたシーンは、止まった状態から始める
		}
	}
	ImGui::Separator();
	if (ImGui::MenuItem("新しいシーン...")) {
		newScenePopupRequested_ = true;
		newSceneName_[0] = '\0';
		newSceneError_.clear();
	}
	if (ImGui::IsItemHovered()) {
		ImGui::SetTooltip("コードを書かずに、置いた物だけで作るシーン（PlacementScene）を作る\n一覧は %s に保存される", DataSceneList::kFilePath);
	}
	const bool hasDataScene = !dataSceneManager_->GetSceneNames().empty();
	if (ImGui::MenuItem("データのシーンの名前を変える・消す...", nullptr, false, hasDataScene)) {
		manageScenesPopupRequested_ = true;
		manageSelected_ = dataSceneManager_->IsDataScene(current) ? current : std::string();
		snprintf(manageRenameBuffer_, sizeof(manageRenameBuffer_), "%s", manageSelected_.c_str());
		manageError_.clear();
	}
	ImGui::EndMenu();
#endif
}

void EditorManager::DrawNewScenePopup() {
#ifdef USE_IMGUI
	constexpr const char* kPopupName = "新しいシーン###NewScene";
	if (newScenePopupRequested_) {
		ImGui::OpenPopup(kPopupName);
		newScenePopupRequested_ = false;
	}
	if (!ImGui::BeginPopupModal(kPopupName, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		return;
	}
	ImGui::TextUnformatted("置いた物だけで作るシーンを作ります（作った後、そのシーンに切り替えます）");
	ImGui::TextDisabled("名前は、英数字と _ - だけ（ファイルの名前になります）");
	if (ImGui::IsWindowAppearing()) {
		ImGui::SetKeyboardFocusHere();
	}
	ImGui::SetNextItemWidth(260.0f);
	const bool entered = ImGui::InputTextWithHint("##name", "Stage1 など", newSceneName_, sizeof(newSceneName_), ImGuiInputTextFlags_EnterReturnsTrue);
	if (!newSceneError_.empty()) {
		ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "%s", newSceneError_.c_str());
	}
	ImGui::Spacing();
	if (ImGui::Button("作る") || entered) {
		const std::string name = newSceneName_;
		if (sceneManager_ != nullptr && dataSceneManager_->Create(name, &newSceneError_)) {
			DebugUtil::Log("[Editor] 新しいシーンを作りました: " + name + "（置いた物は Ctrl+S で保存）\n");
			sceneManager_->ChangeScene(name);
			StopAtStart(); // 作ったシーンも、止まった状態から始める
			ImGui::CloseCurrentPopup();
		}
	}
	ImGui::SameLine();
	if (ImGui::Button("やめる") || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
#endif
}

void EditorManager::DrawManageScenesPopup() {
#ifdef USE_IMGUI
	constexpr const char* kPopupName = "データのシーン###ManageScenes";
	constexpr const char* kConfirmName = "シーンを消す###ConfirmDeleteScene";
	if (manageScenesPopupRequested_) {
		ImGui::OpenPopup(kPopupName);
		manageScenesPopupRequested_ = false;
	}
	if (sceneManager_ == nullptr || !ImGui::BeginPopupModal(kPopupName, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		return;
	}
	ImGui::TextUnformatted("エディタで作った、データだけのシーン（コードのシーンは、ここでは変えられません）");
	ImGui::Separator();

	// 左: シーンの一覧
	if (ImGui::BeginChild("##scenes", ImVec2(220.0f, 200.0f), ImGuiChildFlags_Borders)) {
		for (const std::string& name : dataSceneManager_->GetSceneNames()) {
			const bool isCurrent = name == sceneManager_->GetCurrentSceneName();
			const std::string label = isCurrent ? name + "（今のシーン）" : name;
			if (ImGui::Selectable(label.c_str(), name == manageSelected_)) {
				manageSelected_ = name;
				snprintf(manageRenameBuffer_, sizeof(manageRenameBuffer_), "%s", name.c_str());
				manageError_.clear();
			}
		}
	}
	ImGui::EndChild();
	ImGui::SameLine();

	// 右: 選んだシーンの名前を変える・消す
	ImGui::BeginGroup();
	if (manageSelected_.empty() || !dataSceneManager_->IsDataScene(manageSelected_)) {
		ImGui::TextDisabled("左の一覧から、シーンを選んでください");
	} else {
		ImGui::Text("シーン: %s", manageSelected_.c_str());
		ImGui::Spacing();
		ImGui::SetNextItemWidth(220.0f);
		const bool entered = ImGui::InputText("##rename", manageRenameBuffer_, sizeof(manageRenameBuffer_), ImGuiInputTextFlags_EnterReturnsTrue);
		ImGui::SameLine();
		if (ImGui::Button("名前を変える") || entered) {
			const std::string from = manageSelected_;
			const std::string to = manageRenameBuffer_;
			const bool isCurrent = from == sceneManager_->GetCurrentSceneName();
			if (dataSceneManager_->Rename(from, to, &manageError_)) {
				// エディタカメラの位置も、新しい名前で覚える（今のシーンなら、今の位置）
				if (isCurrent) {
					StoreEditorCameraPose(to);
				} else if (auto pose = cameraPoses_.find(from); pose != cameraPoses_.end()) {
					cameraPoses_[to] = pose->second;
				}
				cameraPoses_.erase(from);
				DebugUtil::Log("[Editor] シーンの名前を変えました: " + from + " → " + to + "\n");
				manageSelected_ = to;
				manageError_.clear();
			}
		}
		ImGui::TextDisabled("ファイル（置いた物・上書き）の名前も変わります");
		ImGui::Spacing();
		if (ImGui::Button("このシーンを消す...")) {
			ImGui::OpenPopup(kConfirmName);
		}
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("今のシーンなら、ほかのシーンに切り替えてから消します");
		}

		// 消す前に、確かめる（元に戻せないため）
		if (ImGui::BeginPopupModal(kConfirmName, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			ImGui::Text("シーン「%s」を消しますか？", manageSelected_.c_str());
			ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "置いた物のファイル（%s）も消します。元に戻せません。",
				ScenePlacement::GetFilePath(manageSelected_).c_str());
			ImGui::Spacing();
			if (ImGui::Button("消す")) {
				const std::string name = manageSelected_;
				if (dataSceneManager_->Delete(name, &manageError_)) {
					cameraPoses_.erase(name);
					DebugUtil::Log("[Editor] シーンを消しました: " + name + "\n");
					manageSelected_.clear();
					manageError_.clear();
				}
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button("やめる") || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
	}
	if (!manageError_.empty()) {
		ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1.0f), "%s", manageError_.c_str());
	}
	ImGui::EndGroup();

	ImGui::Separator();
	if (ImGui::Button("閉じる")) {
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
#endif
}

std::string EditorManager::LoadSettings() {
#ifdef USE_IMGUI
	std::ifstream file(std::filesystem::path(kSettingsPath), std::ios::binary);
	if (!file) {
		return std::string(); // まだ保存していない（初めての起動）
	}
	std::stringstream buffer;
	buffer << file.rdbuf();
	const JsonParseResult parsed = ParseJson(buffer.str());
	if (!parsed.ok || !parsed.value.IsObject()) {
		DebugUtil::Log(std::string("[Editor] 設定を読めませんでした（既定の設定で始めます）: ") + kSettingsPath + "\n");
		return std::string();
	}
	const JsonValue& root = parsed.value;

	// エディタの表示・ギズモ
	InspectorJson::Read(root, "EditorVisible", enabled_);
	InspectorJson::Read(root, "ShowGrid", showGrid_);
	InspectorJson::Read(root, "Snap", snapEnabled_);
	InspectorJson::Read(root, "GizmoWorld", gizmoWorld_);
	uint32_t operation = gizmoOperation_;
	if (InspectorJson::Read(root, "GizmoOperation", operation) &&
		(operation == GizmoOperation::kTranslate || operation == GizmoOperation::kRotate || operation == GizmoOperation::kScale)) {
		gizmoOperation_ = operation;
	}
	InspectorJson::Read(root, "ReopenLastScene", reopenLastScene_);

	// エディタカメラ（使っていたか・位置と向き）
	if (cameraMgr_ != nullptr) {
		bool editorCamera = false;
		if (InspectorJson::Read(root, "EditorCamera", editorCamera)) {
			cameraMgr_->SetDebugCamera(editorCamera);
		}
		// シーンごとの位置と向き（シーンに入るときに、SetPlacement で戻す）
		if (const JsonValue* poses = root.Find("EditorCameras"); poses != nullptr && poses->IsObject()) {
			for (size_t i = 0; i < poses->Size(); ++i) {
				CameraPose pose;
				if (InspectorJson::Read(poses->ValueAt(i), "Translate", pose.translate) && InspectorJson::Read(poses->ValueAt(i), "Rotate", pose.rotate)) {
					cameraPoses_[poses->KeyAt(i)] = pose;
				}
			}
		}
	}

	// コンテンツブラウザ
	std::string folder;
	if (InspectorJson::Read(root, "ContentFolder", folder)) {
		content_.SetCurrentFolder(folder);
	}
	float thumbnailSize = 0.0f;
	if (InspectorJson::Read(root, "ContentThumbnailSize", thumbnailSize)) {
		content_.SetThumbnailSize(thumbnailSize);
	}

	// ウィンドウの位置・大きさ・最大化・全画面
	if (const JsonValue* window = root.Find("Window"); window != nullptr && window->IsObject() && winApp_ != nullptr) {
		WindowState state;
		int value = 0;
		if (InspectorJson::Read(*window, "Left", value)) { state.left = value; }
		if (InspectorJson::Read(*window, "Top", value)) { state.top = value; }
		if (InspectorJson::Read(*window, "Width", value)) { state.width = value; }
		if (InspectorJson::Read(*window, "Height", value)) { state.height = value; }
		InspectorJson::Read(*window, "Maximized", state.maximized);
		InspectorJson::Read(*window, "Fullscreen", state.fullscreen);
		winApp_->ApplyWindowState(state);
	}

	// 前に開いていたシーン（登録されているときだけ）
	std::string lastScene;
	if (reopenLastScene_ && InspectorJson::Read(root, "LastScene", lastScene) && sceneManager_ != nullptr && sceneManager_->IsRegistered(lastScene)) {
		DebugUtil::Log("[Editor] 前に開いていたシーンから始めます: " + lastScene + "（エディタのメニューで切り替えられます）\n");
		return lastScene;
	}
#endif
	return std::string();
}

void EditorManager::SaveSettings([[maybe_unused]] const std::string& currentScene) {
#ifdef USE_IMGUI
	JsonValue root = JsonValue::MakeObject();
	root.Set("version", JsonValue(1));
	InspectorJson::Write(root, "EditorVisible", enabled_);
	InspectorJson::Write(root, "ShowGrid", showGrid_);
	InspectorJson::Write(root, "Snap", snapEnabled_);
	InspectorJson::Write(root, "GizmoWorld", gizmoWorld_);
	InspectorJson::Write(root, "GizmoOperation", static_cast<int>(gizmoOperation_));
	InspectorJson::Write(root, "ReopenLastScene", reopenLastScene_);
	if (cameraMgr_ != nullptr) {
		InspectorJson::Write(root, "EditorCamera", cameraMgr_->IsDebugCamera());
		// シーンごとの位置と向き（今のシーンは、今の位置）
		if (placement_ != nullptr) {
			StoreEditorCameraPose(placement_->GetSceneName());
		}
		JsonValue poses = JsonValue::MakeObject();
		for (const auto& [scene, pose] : cameraPoses_) {
			JsonValue item = JsonValue::MakeObject();
			InspectorJson::Write(item, "Translate", pose.translate);
			InspectorJson::Write(item, "Rotate", pose.rotate);
			poses.Set(scene, std::move(item));
		}
		root.Set("EditorCameras", std::move(poses));
	}
	InspectorJson::Write(root, "ContentFolder", content_.GetCurrentFolder());
	InspectorJson::Write(root, "ContentThumbnailSize", content_.GetThumbnailSize());
	if (winApp_ != nullptr) {
		const WindowState state = winApp_->GetWindowState();
		JsonValue window = JsonValue::MakeObject();
		InspectorJson::Write(window, "Left", static_cast<int>(state.left));
		InspectorJson::Write(window, "Top", static_cast<int>(state.top));
		InspectorJson::Write(window, "Width", static_cast<int>(state.width));
		InspectorJson::Write(window, "Height", static_cast<int>(state.height));
		InspectorJson::Write(window, "Maximized", state.maximized);
		InspectorJson::Write(window, "Fullscreen", state.fullscreen);
		root.Set("Window", std::move(window));
	}
	if (!currentScene.empty()) {
		InspectorJson::Write(root, "LastScene", currentScene);
	}

	const std::string text = WriteJson(root) + "\n";
	std::ofstream file(std::filesystem::path(kSettingsPath), std::ios::binary | std::ios::trunc);
	if (file) {
		file.write(text.data(), static_cast<std::streamsize>(text.size()));
	}
	if (!file) {
		DebugUtil::Log(std::string("[Editor] 設定を保存できませんでした: ") + kSettingsPath + "\n");
	}
#endif
}

} // namespace Engine
