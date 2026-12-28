#pragma once
#include "Scene.h"
#include "3D/CameraHandle.h"

namespace Engine {

/// <summary>
/// データだけのシーン（エディタの「シーン」→「新しいシーン」で作るシーン）。コードは書かず、置いた物だけで作る。
/// ・置いた物を更新して（PlacedObject::Update）、描く
/// ・カメラは、置いたカメラ（PlacedCamera。最初の1つ）。置いていなければ、少し上から見下ろす既定のカメラ
/// 遊びの処理がいるシーンは、ふつうのシーン（Scene を継承したクラス）にして、同じように置いた物を使う
/// </summary>
class PlacementScene : public Scene {
public:
	void Initialize() override;
	void Update() override;
	void Draw(ID3D12GraphicsCommandList* commandList) override;
	void Finalize() override;

private:
	// 置いたカメラ（なければ既定の位置）を、このシーンのカメラに写す
	void ApplyCamera();

	CameraHandle camera_;
};

} // namespace Engine
