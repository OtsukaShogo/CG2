#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include <unordered_map>
#include <d3d12.h>

#include "Graphics/RenderTexture.h"
#include "Outliner.h"
#include "LogWindow.h"
#include "StatsWindow.h"
#include "ContentBrowser.h"
#include "AnimationControllerEditor.h"
#include "SpringBoneEditor.h"
#include "ExpressionTimelineEditor.h"
#include "Scene/ScenePlacement.h"

namespace Engine {

class DirectXCommon;
class SrvManager;
class CameraManager;
class Input;
class DebugDraw;
class PlaceableRegistry;
class SceneManager;
class DataSceneManager;
class UnsavedPlacements;
class WinApp;

/// <summary>
/// ImGui を使ったエディタ。画面全体をドッキングできる場所にし、シーンをオフスクリーンのテクスチャに描いて「Viewport」ウィンドウに表示する。
/// ビューポートの上では、マウスがゲームとエディタカメラ（デバッグカメラ）に渡る。F2 で、エディタとゲーム画面だけの表示を切り替える。
/// アウトライナ（GetOutliner）に登録したものは、アウトライナで選び、詳細パネルで編集し、上書きを保存できる（Ctrl+S）。
/// USE_IMGUI がないビルド（Release）では、画面に関わる関数は何もしない（呼び出し側に #ifdef は不要。保存した上書きの読み込みだけは行う）
/// </summary>
class EditorManager {
public:
	/// <summary>
	/// シーンを表示するウィンドウの名前（"###" から後ろが ID。表示名を変えても、配置の記録は同じウィンドウのまま）
	/// </summary>
	static constexpr const char* kViewportWindowName = "ビューポート###Viewport";

	EditorManager() = default;
	~EditorManager();

	EditorManager(const EditorManager&) = delete;
	EditorManager& operator=(const EditorManager&) = delete;

	/// <summary>
	/// シーンを描くテクスチャを作る
	/// </summary>
	/// <param name="dxCommon">デバイスの取得と、描画先をバックバッファに戻すのに使う</param>
	/// <param name="srvManager">テクスチャの SRV の確保元</param>
	/// <param name="cameraMgr">エディタカメラ（デバッグカメラ）の切り替えと、グリッドの表示に使う</param>
	/// <param name="input">ビューポートの上のカーソル位置を、ゲーム画面の座標にするのに使う</param>
	/// <param name="debugDraw">選んだものの枠を出すのに使う</param>
	/// <param name="width">シーンを描く解像度（ゲームの描画解像度）</param>
	/// <param name="height">シーンを描く解像度（ゲームの描画解像度）</param>
	void Initialize(DirectXCommon* dxCommon, SrvManager* srvManager, CameraManager* cameraMgr, Input* input, DebugDraw* debugDraw, uint32_t width, uint32_t height);

	/// <summary>
	/// テクスチャを解放する（GPU の処理が終わった後に呼ぶ）
	/// </summary>
	void Finalize();

	/// <summary>
	/// 素材を扱う機能（コンテンツブラウザ）に、テクスチャと音を渡す（テクスチャ・音の準備ができた後に呼ぶ）
	/// </summary>
	void InitializeAssets(TextureManager* textureManager, AudioManager* audio, SoundLoader* soundLoader);

	/// <summary>
	/// ウィンドウを渡す（メニューの「全画面」で使う）
	/// </summary>
	void SetWindow(WinApp* winApp) { winApp_ = winApp; }

	/// <summary>
	/// 置ける型の一覧を渡す（「置く」メニューに出す）
	/// </summary>
	void SetPlaceableRegistry(const PlaceableRegistry* registry) { registry_ = registry; }

	/// <summary>
	/// シーンの管理を渡す（メニューの「シーン」で、切り替え・新しいシーンを作る。3つとも、必ず一緒に渡す）
	/// </summary>
	/// <param name="sceneManager">シーンの切り替え</param>
	/// <param name="dataSceneManager">データだけのシーンを、作る・名前を変える・消す</param>
	/// <param name="unsavedPlacements">保存せずに出たシーンの配置</param>
	void SetSceneManagers(SceneManager* sceneManager, DataSceneManager* dataSceneManager, UnsavedPlacements* unsavedPlacements) {
		sceneManager_ = sceneManager;
		dataSceneManager_ = dataSceneManager;
		unsavedPlacements_ = unsavedPlacements;
	}

	/// <summary>
	/// ゲームやシーンが作る ImGui のウィンドウを、最初の配置で右下に並べるように登録する（Game::OnInitialize の中で呼ぶ）。
	/// 登録しないウィンドウは、ドッキングせずに浮いて出る
	/// </summary>
	/// <param name="windowName">ImGui::Begin に渡す名前（"###" 付きのウィンドウは、"###" から後ろ）</param>
	void AddRightPanelWindow(const std::string& windowName) { rightPanelWindows_.push_back(windowName); }

	/// <summary>
	/// 設定のファイル（作業フォルダ。imgui.ini と同じ場所）
	/// </summary>
	static constexpr const char* kSettingsPath = "EditorSettings.json";

	/// <summary>
	/// 前の起動で保存した設定を戻す（エディタの表示・グリッド・スナップ・ギズモ・エディタカメラ・コンテンツブラウザ・ウィンドウ）。
	/// シーンを登録した後、最初のシーンを作る前に呼ぶ（Framework が呼ぶ）
	/// </summary>
	/// <returns>起動したときに開くシーン（前に開いていたシーン。開かないときは空）</returns>
	[[nodiscard]] std::string LoadSettings();

	/// <summary>
	/// 設定を保存する（終了するときに Framework が呼ぶ）
	/// </summary>
	/// <param name="currentScene">今のシーン（次の起動で開く）</param>
	void SaveSettings(const std::string& currentScene);

	/// <summary>
	/// ImGui のフレーム開始の直後に呼ぶ（F2 の切り替え・メニューバー・画面全体のドッキング・ImGuizmo のフレーム開始）
	/// </summary>
	void BeginFrame();

	/// <summary>
	/// ImGui のウィンドウを作り終える直前（シーンの更新の後）に呼ぶ（ビューポート・アウトライナ・詳細パネルと、選んだものの枠）
	/// </summary>
	void DrawUI();

	/// <summary>
	/// シーンの描画の前に呼ぶ。エディタを開いていれば、描画先をビューポート用のテクスチャにする
	/// </summary>
	void BeginSceneRender(ID3D12GraphicsCommandList* commandList);

	/// <summary>
	/// シーンの描画の後（ImGui の描画の前）に呼ぶ。テクスチャを読める状態にして、描画先をバックバッファに戻す
	/// </summary>
	void EndSceneRender(ID3D12GraphicsCommandList* commandList);

	/// <summary>
	/// エディタを開いているか（開いている間、シーンはビューポートに表示される）
	/// </summary>
	[[nodiscard]] bool IsEnabled() const;

	/// <summary>
	/// エディタを開く・閉じる
	/// </summary>
	void SetEnabled(bool enabled);

	/// <summary>
	/// マウスでビューポートを操作中か（カーソルがビューポートの上にある、またはビューポートから始めたドラッグの途中。前のフレームの結果）。
	/// ギズモの上にカーソルがあるとき・ギズモをドラッグ中は false（マウスをゲームとエディタカメラに渡さない）
	/// </summary>
	[[nodiscard]] bool IsViewportActive() const { return (viewportHovered_ || viewportCaptured_) && !gizmoActive_; }

	/// <summary>
	/// エディタで扱うものの一覧（シーンが、ここに登録する）
	/// </summary>
	[[nodiscard]] Outliner& GetOutliner() { return outliner_; }

	/// <summary>
	/// ゲームを一時停止しているか（エディタを開いている間だけ。止めている間、Framework はシーンの Update を呼ばない）。
	/// エディタを起動したとき・メニューの「シーン」で切り替えたとき・停止したときは、止まった状態（停止中）から始まる
	/// </summary>
	[[nodiscard]] bool IsPaused() const { return paused_ && IsEnabled(); }

	/// <summary>
	/// 一時停止する・再開する（F5）
	/// </summary>
	void SetPaused(bool paused);

	/// <summary>
	/// 1コマ送りの要求があれば true を返して、要求を消す（一時停止中に、1フレームだけ進める。F6）
	/// </summary>
	[[nodiscard]] bool ConsumeStepRequest();

	/// <summary>
	/// 停止（シーンを最初の状態に戻す）の要求があれば true を返して、要求を消す（Framework が、今のシーンを作り直す。Shift+F5）
	/// </summary>
	[[nodiscard]] bool ConsumeRestartRequest();

	/// <summary>
	/// 統計のウィンドウ（Framework が、毎フレームの時間と数を渡す）
	/// </summary>
	[[nodiscard]] StatsWindow& GetStats() { return stats_; }

	/// <summary>
	/// 今のシーンの配置（エディタで置いた物）を渡す（SceneManager が、シーンを作ったとき・消すときに呼ぶ）
	/// </summary>
	void SetPlacement(ScenePlacement* placement);

	/// <summary>
	/// 今のシーンの配置（なければ nullptr）
	/// </summary>
	[[nodiscard]] ScenePlacement* GetPlacement() const { return placement_; }

	/// <summary>
	/// 保存していない変更（上書き・置いた物）を、すべて保存する（Ctrl+S）
	/// </summary>
	void SaveAll();

	/// <summary>
	/// 保存していない変更があるか（上書き・置いた物・アニメーションの切り替え）
	/// </summary>
	[[nodiscard]] bool HasUnsavedChanges() const;

	/// <summary>
	/// アニメーションの切り替え（*.controller.json）を、編集のウィンドウで開く
	/// </summary>
	/// <param name="path">"Resource/..." のファイル</param>
	/// <param name="previewModel">姿勢を確かめる、置いたモデルの名前（空なら、このファイルを使っているもの）</param>
	void OpenAnimationController(const std::string& path, const std::string& previewModel = std::string());

	/// <summary>
	/// 保存していない変更を持つものを足す（ゲームの調整の画面など。メニューバーの「未保存の変更があります」に含める）
	/// </summary>
	/// <param name="label">何の変更か（「未保存の変更があります」に乗せたときに出す名前）</param>
	/// <param name="hasUnsavedChanges">保存していない変更があれば true を返す関数</param>
	void AddUnsavedChangesSource(const std::string& label, std::function<bool()> hasUnsavedChanges);

	/// <summary>
	/// アニメーションの切り替えを編集するウィンドウ
	/// </summary>
	[[nodiscard]] AnimationControllerEditor& GetAnimationControllerEditor() { return controllerEditor_; }

	/// <summary>
	/// モデルの揺れものの設定（髪・胸・服ごと。モデルのファイルごとの .spring.json）を、編集のウィンドウで開く
	/// </summary>
	void OpenSpringBoneEditor(const std::string& modelPath);

	/// <summary>
	/// 素材のファイルの名前を変える・別のフォルダへ動かす（コンテンツブラウザが使う）。
	/// 表情のタイムライン・揺れものの設定も一緒に動かし、Resource の中の .json（シーンの配置・上書き・アニメーションの切り替えなど）に書いてあるパスも書き換えて、
	/// シーンを最初からにする（書き換えた配置を読み直すため）。保存していない変更があれば、動かさずに false
	/// </summary>
	bool MoveAsset(const std::string& from, const std::string& to, std::string& message);

	/// <summary>
	/// 表情のタイムライン（アニメーションの決まった時間に、表情を変える。モデルのファイルごと）の編集のウィンドウを開く
	/// </summary>
	/// <param name="modelPath">モデルのファイル</param>
	/// <param name="previewModel">確かめに使う、置いたモデルの名前（空なら、同じモデルを置いたもののどれか）</param>
	/// <param name="file">選ぶアニメーションのファイル（selectAnimation のときだけ）</param>
	/// <param name="clip">選ぶアニメーションの名前（selectAnimation のときだけ）</param>
	void OpenExpressionTimeline(const std::string& modelPath, const std::string& previewModel = std::string(),
		const std::string& file = std::string(), const std::string& clip = std::string(), bool selectAnimation = false);

private:
	void DrawMenuBar();
	void DrawViewport();
	void BuildDefaultLayout(unsigned int dockspaceId);
	void ResetViewportState();
	void CheckViewportDocked();
	void CheckNewWindows();
	void DrawSelectionBounds();
	void DrawViewportToolbar();
	void DrawPlayControls();
	void DrawPausedOverlay(float x, float y);
	void DrawUnsavedIndicator();   // メニューバーの「表示」のすぐ右に「(未保存の変更があります)」
	void StopAtStart();            // 止まった状態（停止中）にする（シーンが最初の状態のとき）
	void HandleViewportShortcuts(bool editorCamera);
	void DrawGizmo(float x, float y, float width, float height);
	// 複数を選んでいるときのギズモ（選んだものの真ん中に出し、全体を 1 つの物のように、移動・回転・拡大する）。
	// imguizmoOperation / mode は ImGuizmo::OPERATION / MODE
	void DrawGroupGizmo(IInspectable* primary, const std::vector<IInspectable*>& group, uint32_t operation, int imguizmoOperation, int mode, const float* snap);
	void PickInViewport(float x, float y, float width, float height);
	// ビューポートの左ドラッグ: クリックなら、その位置のものを選ぶ。ドラッグなら、四角の範囲の中のものを選ぶ（Ctrl で足す）
	void HandleViewportSelection(float x, float y, float width, float height, bool hovered);
	// 四角（画面の座標）の中に、中心が見えているものを選ぶ
	void BoxSelect(float x, float y, float width, float height, float minX, float minY, float maxX, float maxY, bool additive);
	void FocusSelected();
	void AcceptViewportDrop(float x, float y, float width, float height);
	void DeleteSelected();
	void DuplicateSelected();
	void CopySelected();
	void PasteClipboard();
	void PlaceType(const std::string& typeName);
	void DrawPlaceMenuItems();     // 「置く」の型の一覧（メニューの中身）
	void DrawSceneMenu();          // 「シーン」メニュー（切り替え・新しいシーン）
	void DrawNewScenePopup();      // 新しいシーンの名前を入れる画面
	void DrawManageScenesPopup();  // データだけのシーンの、名前を変える・消す画面
	void DrawRevertPopup();        // 保存した状態に戻すか、確かめる画面
	void RevertToSaved();          // 上書きと置いた物を、保存した状態に戻す（今のシーンを作り直し、止まった状態から始める）
	[[nodiscard]] std::vector<std::string> GetRevertTargets() const; // 戻すと捨てる変更（なければ空）
	void ResetEditorCamera();      // エディタカメラを、初めの位置と向きに戻す
	void StoreEditorCameraPose(const std::string& scene);   // 今のエディタカメラを、シーンの位置として覚える
	void RestoreEditorCameraPose(const std::string& scene); // シーンの位置に戻す（覚えていなければ、初めの位置）
	void DrawEditMenuItems();      // 複製・コピー・貼り付け・消す（メニューの中身）
	void DrawPlacementMarkers();   // 何も描かない置いた物の目印
	[[nodiscard]] std::vector<IInspectable*> GetSelectedPlaced() const; // 選んでいるもののうち、置いた物
	[[nodiscard]] Vector3 ViewportCenterPoint() const; // ビューポートの中央の先の、床（高さ 0）の位置
	[[nodiscard]] bool MouseRay(float x, float y, float width, float height, Vector3& outOrigin, Vector3& outDirection) const;

private:
	DirectXCommon* dxCommon_ = nullptr;
	CameraManager* cameraMgr_ = nullptr;
	Input* input_ = nullptr;
	DebugDraw* debugDraw_ = nullptr;
	ScenePlacement* placement_ = nullptr; // 今のシーンの配置（エディタで置いた物）
	WinApp* winApp_ = nullptr;            // メニューの「全画面」で使う
	RenderTexture sceneTexture_; // シーンを描くテクスチャ（ビューポートに表示している大きさに合わせる）
	float gameAspect_ = 16.0f / 9.0f;  // ゲームの画面の縦横比（幅÷高さ。ビューポートの画像も、この比で出す）
	uint32_t requestedSceneWidth_ = 0;  // ビューポートに表示している大きさ（ピクセル。次に描くときに、テクスチャをこの大きさにする）
	uint32_t requestedSceneHeight_ = 0;

	bool enabled_ = true;
	bool viewportHovered_ = false;
	bool viewportCaptured_ = false; // ビューポートの上で押したボタンを、まだ離していない
	bool showGrid_ = true;          // エディタカメラのとき、床のグリッドを出す
	bool resetLayoutRequested_ = false;
	bool layoutChecked_ = false;    // 起動後、ビューポートがドッキングされているかを確かめたか
	unsigned int dockspaceId_ = 0;  // 画面全体のドッキングの場所（ImGuiID）
	bool newWindowsChecked_ = false; // 起動後、新しく増えたウィンドウ（配置の記録がないもの）を確かめたか

	// ギズモ（エディタカメラのときだけ出す）
	uint32_t gizmoOperation_ = 1;    // 今の操作（GizmoOperation の1つ。W: 移動 / E: 回転 / R: 拡大）
	bool gizmoWorld_ = true;         // 軸をワールドに合わせる（false ならローカル。拡大は常にローカル）
	bool pivotCenter_ = true;        // 複数を選んでいるとき、選んだものの中心で、まとめて回す・拡大する（false なら、それぞれの場所で）
	Vector3 groupGizmoScale_ = { 1.0f, 1.0f, 1.0f }; // まとめて拡大しているときの、ドラッグを始めてからの倍率
	bool selectPressed_ = false;     // ビューポートで左ボタンを押して、まだ離していない（クリックか範囲選択か）
	bool boxSelecting_ = false;      // 範囲選択のドラッグ中
	float selectStart_[2] = {};      // 押した位置（画面の座標）
	bool snapEnabled_ = false;       // スナップ（Ctrl を押している間は、逆になる）
	bool gizmoActive_ = false;       // ギズモの上にカーソルがある、またはドラッグ中（前のフレームの結果）
	float imageRect_[4] = {};        // ビューポートに出しているシーンの画像の範囲（x, y, 幅, 高さ）

	const PlaceableRegistry* registry_ = nullptr;          // 置ける型
	SceneManager* sceneManager_ = nullptr;                 // シーンの切り替え
	DataSceneManager* dataSceneManager_ = nullptr;         // データだけのシーンを、作る・名前を変える・消す
	UnsavedPlacements* unsavedPlacements_ = nullptr;       // 保存せずに出たシーンの配置
	bool reopenLastScene_ = true;                          // 起動したときに、前に開いていたシーンを開く
	bool newScenePopupRequested_ = false;
	bool manageScenesPopupRequested_ = false;
	bool revertPopupRequested_ = false;
	std::string manageSelected_;      // シーンの管理で選んでいるシーン
	char manageRenameBuffer_[65] = {};
	std::string manageError_;

	// シーンごとのエディタカメラの位置と向き（シーンを出るときに覚え、入るときに戻す。設定のファイルに保存する）
	struct CameraPose {
		Vector3 translate = { 0.0f, 0.0f, 0.0f };
		Vector3 rotate = { 0.0f, 0.0f, 0.0f };
	};
	std::unordered_map<std::string, CameraPose> cameraPoses_;
	char newSceneName_[65] = {};
	std::string newSceneError_;
	std::vector<ScenePlacement::ObjectData> clipboard_;    // コピーした置いた物（シーンをまたいで貼り付けられる）
	int pasteCount_ = 0;                                   // コピーしてから貼り付けた回数（貼るたびに、ずらす）

	// 再生・一時停止
	bool paused_ = true;             // 起動したときは、止まった状態から
	bool stopped_ = true;            // シーンが最初の状態のまま止まっている（停止中。再生・1コマ送りで false）
	bool stepRequested_ = false;     // 1コマ送り（次のフレームで、1フレームだけ進める）
	bool restartRequested_ = false;  // 停止（次のフレームの最初に、シーンを作り直す）

	Outliner outliner_;
	LogWindow log_; // DebugUtil::Log の内容を表示する
	StatsWindow stats_; // フレームの時間と、その内訳
	std::vector<std::string> rightPanelWindows_; // 最初の配置で、右下に並べるウィンドウ（ゲーム側が登録する）
	ContentBrowser content_; // 素材のフォルダの中身
	AnimationControllerEditor controllerEditor_; // アニメーションの切り替えの編集
	SpringBoneEditor springEditor_;              // 揺れものの設定（モデルごと）の編集
	ExpressionTimelineEditor timelineEditor_;    // 表情のタイムライン（モデルごと）の編集
	// 保存していない変更を持つもの（エディタの外。ゲームの調整の画面など）
	struct UnsavedSource {
		std::string label;
		std::function<bool()> hasUnsavedChanges;
	};
	std::vector<UnsavedSource> unsavedSources_;
};

} // namespace Engine
