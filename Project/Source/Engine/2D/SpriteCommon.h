#pragma once
#include <d3d12.h>
#include <functional>
#include <memory>
#include "Math/Matrix4x4.h"
#include "Graphics/Mesh.h"
#include "Graphics/TextureManager.h"
#include "Core/FrameContext.h"
#include "Core/PipelineStateManager.h"

namespace Engine {

class ConstantBufferAllocator;

/// <summary>
/// 全スプライトで共有するデータと処理をまとめたクラス。
/// 共有の四角形メッシュ・2D用の正射影行列・「今フレームのコマンドリスト」の取得元を持ち、
/// 描画前の準備（PSO・ルートシグネチャのセット）を1か所で行う。Frameworkが1つだけ持つ
/// </summary>
class SpriteCommon {
public:
	SpriteCommon() = default;
	~SpriteCommon() = default;

	// コピー禁止（Spriteがポインタで参照するため）
	SpriteCommon(const SpriteCommon&) = delete;
	SpriteCommon& operator=(const SpriteCommon&) = delete;

	/// <summary>
	/// 共有の四角形メッシュを作成し、2D用の正射影行列を計算する
	/// </summary>
	/// <param name="device">D3D12デバイス（メッシュの作成に使う）</param>
	/// <param name="frameContext">「今フレームで使うべきコマンドリスト」を保持する共有オブジェクト</param>
	/// <param name="psoMgr">スプライト用のPSOを作成済みのPipelineStateManager</param>
	/// <param name="screenWidth">画面の幅（ピクセル）</param>
	/// <param name="screenHeight">画面の高さ（ピクセル）</param>
	/// <param name="defaultTexture">テクスチャを指定しなかったスプライトに使う、白い1x1テクスチャ</param>
	void Initialize(
		ID3D12Device* device,
		std::shared_ptr<const FrameContext> frameContext,
		PipelineStateManager* psoMgr,
		float screenWidth, float screenHeight,
		const TextureHandle& defaultTexture);

	/// <summary>
	/// 共有リソース（四角形メッシュ）を解放する。GPUの処理が完了した後（終了時）に呼ぶ
	/// </summary>
	void Finalize();

	/// <summary>
	/// スプライトを描く前に1度呼ぶ。スプライト用のPSOとルートシグネチャをセットする。
	/// ブレンドモードを変えたいときは、もう一度呼んでから続きを描く
	/// </summary>
	/// <param name="blendMode">以降のスプライトに使うブレンドモード</param>
	void PreDraw(BlendMode blendMode = BlendMode::kNormal);

	/// <summary>
	/// PreDraw の始めに呼ぶ関数を決める（3D の、後でまとめて描くもの（足元の影）を、スプライトより先に描くため。Framework が使う）
	/// </summary>
	void SetBeforePreDraw(std::function<void()> beforePreDraw) { beforePreDraw_ = std::move(beforePreDraw); }

public:
	/// <summary>
	/// 全スプライトで共有する1x1の四角形メッシュ（左上が原点）を取得する
	/// </summary>
	[[nodiscard]] const Mesh& GetQuad() const { return *quad_; }

	/// <summary>
	/// 2D用のビュープロジェクション行列（左上(0,0)～右下(画面幅,画面高さ)の正射影）を取得する
	/// </summary>
	[[nodiscard]] const Matrix4x4& GetViewProjection() const { return viewProjection_; }

	/// <summary>
	/// テクスチャを指定しなかったスプライトに使う、白い1x1テクスチャを取得する
	/// </summary>
	[[nodiscard]] const TextureHandle& GetDefaultTexture() const { return defaultTexture_; }

	/// <summary>
	/// 今フレームのコマンドリストを取得する
	/// </summary>
	[[nodiscard]] ID3D12GraphicsCommandList* GetCommandList() const { return frameContext_->commandList; }

	/// <summary>
	/// 今フレームの定数バッファの切り出し元を取得する
	/// </summary>
	[[nodiscard]] ConstantBufferAllocator& GetConstantBuffers() const { return *frameContext_->constantBuffers; }

private:
	std::shared_ptr<const FrameContext> frameContext_; // Draw時に「今フレームのcommandList」を都度参照する
	PipelineStateManager* psoMgr_ = nullptr;
	std::unique_ptr<Mesh> quad_;                       // 1x1の四角形（左上原点）。大きさは各スプライトの行列で反映する
	Matrix4x4 viewProjection_{};                       // 画面サイズだけで決まるので、カメラではなくここで持つ
	TextureHandle defaultTexture_;                     // 白い1x1テクスチャ（本体は TextureManager が持つ）
	std::function<void()> beforePreDraw_;              // PreDraw の始めに呼ぶ
};

} // namespace Engine
