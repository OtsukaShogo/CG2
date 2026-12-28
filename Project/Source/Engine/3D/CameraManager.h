#pragma once
#include <memory>
#include <string>
#include <vector>
#include "Camera.h"
#include "CameraHandle.h"
#include "DebugCamera.h"
#include "Math/Matrix4x4.h"

namespace Engine {

class Input;

/// <summary>
/// 複数のカメラを管理し、使うカメラを切り替えるクラス。
/// カメラは名前を付けて登録し（持ち主はこのクラス）、ハンドルで指定する。
/// 「今のカメラ」はスタックで管理するので、Push で一時的に切り替え、Pop で前のカメラに戻せる。
/// 最初から "Main" のカメラがあり（削除できない）、ほかに何も選んでいなければ、これが今のカメラになる。
/// デバッグカメラ（F1）は別枠で、使っている間は、今のカメラを上書きする
/// </summary>
class CameraManager {
public:
	/// <summary>
	/// 最初からあるカメラの名前
	/// </summary>
	static constexpr const char* kMainCameraName = "Main";

	CameraManager() = default;
	~CameraManager() = default;

	CameraManager(const CameraManager&) = delete;
	CameraManager& operator=(const CameraManager&) = delete;

	/// <summary>
	/// Main カメラとデバッグカメラを作る
	/// </summary>
	/// <param name="input">デバッグカメラの切り替え・操作に使う入力</param>
	void Initialize(const Input* input);

	/// <summary>
	/// F1 でデバッグカメラを切り替え、登録されているすべてのカメラの行列を更新する（毎フレーム、シーンの更新より前に呼ぶ）
	/// </summary>
	void Update();

public: // 登録
	/// <summary>
	/// カメラを作って登録する。作ったカメラは、RemoveCamera するまでこのクラスが持つ
	/// </summary>
	/// <param name="name">名前（一覧の表示や FindCamera に使う。重複してもよい）</param>
	/// <returns>作ったカメラのハンドル</returns>
	[[nodiscard]] CameraHandle CreateCamera(const std::string& name);

	/// <summary>
	/// カメラを削除する。今のカメラだった場合は、自動で前のカメラに戻る。Main カメラは削除できない
	/// </summary>
	void RemoveCamera(CameraHandle handle);

	/// <summary>
	/// ハンドルが指すカメラを取得する（削除済み・無効なハンドルなら nullptr）
	/// </summary>
	[[nodiscard]] Camera* GetCamera(CameraHandle handle);
	[[nodiscard]] const Camera* GetCamera(CameraHandle handle) const;

	/// <summary>
	/// 名前でカメラを探す（同じ名前が複数あれば、最初に見つかったもの。なければ無効なハンドル）
	/// </summary>
	[[nodiscard]] CameraHandle FindCamera(const std::string& name) const;

	/// <summary>
	/// Main カメラのハンドルを取得する
	/// </summary>
	[[nodiscard]] CameraHandle GetMainCamera() const { return mainCamera_; }

public: // 切り替え
	/// <summary>
	/// 今のカメラを、指定したカメラにする（Push で積んだ履歴は消える）
	/// </summary>
	void SetActiveCamera(CameraHandle handle);

	/// <summary>
	/// 一時的に、指定したカメラに切り替える（PopActiveCamera で、今のカメラに戻れる）
	/// </summary>
	void PushActiveCamera(CameraHandle handle);

	/// <summary>
	/// 1つ前のカメラに戻す（何も積んでいなければ、Main カメラのまま）
	/// </summary>
	void PopActiveCamera();

	/// <summary>
	/// 今のカメラのハンドルを取得する（デバッグカメラは含まない）
	/// </summary>
	[[nodiscard]] CameraHandle GetActiveCameraHandle() const;

public: // 描画用
	/// <summary>
	/// 描画に使うカメラを取得する（デバッグカメラ使用中はデバッグカメラ、それ以外は今のカメラ）
	/// </summary>
	[[nodiscard]] const Camera* GetActiveCamera() const;

	/// <summary>
	/// 描画に使うカメラのビュープロジェクション行列を取得する
	/// </summary>
	[[nodiscard]] const Matrix4x4& GetViewProjection() const { return GetActiveCamera()->GetViewProjectionMatrix(); }

	/// <summary>
	/// 描画に使うカメラの回転行列を取得する（パーティクルのビルボードなど）
	/// </summary>
	[[nodiscard]] const Matrix4x4& GetRotateMatrix() const { return GetActiveCamera()->GetRotateMatrix(); }

	/// <summary>
	/// デバッグカメラを使っているか
	/// </summary>
	[[nodiscard]] bool IsDebugCamera() const { return isDebugCamera_; }

	/// <summary>
	/// デバッグカメラを使うかを切り替える（F1 と同じ。エディタでは、エディタカメラとして使う）
	/// </summary>
	void SetDebugCamera(bool enabled) { isDebugCamera_ = enabled; }

	/// <summary>
	/// デバッグカメラの操作を受け付けるかを設定する（エディタで、マウスがビューポートの外にあるときは false にする）
	/// </summary>
	void SetDebugCameraInputEnabled(bool enabled) { debugCameraInputEnabled_ = enabled; }

	/// <summary>
	/// デバッグカメラ（エディタカメラ）を取得する
	/// </summary>
	[[nodiscard]] DebugCamera* GetDebugCamera() { return debugCamera_.get(); }

#ifdef USE_IMGUI
	/// <summary>
	/// カメラの一覧と、今のカメラ・デバッグカメラの切り替えをImGuiに表示する
	/// </summary>
	void DrawImGui();
#endif

private:
	// 登録場所1つ分
	struct Slot {
		std::unique_ptr<Camera> camera; // nullptr なら空き
		std::string name;
		uint32_t generation = 0;        // 作るたびに 1 増やす（古いハンドルと区別する）
	};

	// 今のカメラの履歴から、削除済みのカメラを取り除く
	void RemoveFromActiveStack(CameraHandle handle);

private:
	const Input* input_ = nullptr;
	std::vector<Slot> slots_;
	std::vector<uint32_t> freeIndices_;    // 空いている登録場所
	CameraHandle mainCamera_;
	std::vector<CameraHandle> activeStack_; // 今のカメラの履歴（一番後ろが今のカメラ。空なら Main）

	std::unique_ptr<DebugCamera> debugCamera_;
	bool isDebugCamera_ = false;
	bool debugCameraInputEnabled_ = true;
};

} // namespace Engine
