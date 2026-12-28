#pragma once
#include <d3d12.h>
#include <cstdint>
#include <memory>
#include <string>

#include "Core/FrameContext.h"
#include "3D/Object3d.h"
#include "3D/Model.h"
#include "3D/Object3dCommon.h"
#include "2D/Sprite.h"
#include "2D/SpriteCommon.h"
#include "Graphics/TextureManager.h"

namespace Engine {

class DirectXCommon;
class ModelManager;

/// <summary>
/// DirectXCommonからdevice/commandList等を1度だけ受け取って保持し、
/// Object3d・Sprite・テクスチャの生成時に毎回引数で渡す手間を無くすクラス
/// </summary>
class AssetFactory {
public:
    AssetFactory() = default;
    ~AssetFactory() = default;

    /// <summary>
    /// 生成に必要な device / commandList 等を DirectXCommon から取得して保持する
    /// </summary>
    /// <param name="dx">描画基盤を保持するDirectXCommon</param>
    /// <param name="textureManager">テクスチャの読み込みに使うTextureManager（Frameworkが持つ）</param>
    void Initialize(DirectXCommon* dx, TextureManager* textureManager);

    /// <summary>
    /// モデルを共有するModelManagerを設定する（Frameworkが、ModelManagerの初期化後に1度だけ呼ぶ）
    /// </summary>
    /// <param name="modelManager">モデルを、パス・図形の種類ごとに1つにまとめて共有するクラス</param>
    void SetModelManager(ModelManager* modelManager) { modelManager_ = modelManager; }

    /// <summary>
    /// モデルを共有するModelManagerを取得する（同じモデル・図形を、何度も作らずに使い回すときに使う）
    /// </summary>
    [[nodiscard]] ModelManager* GetModelManager() const { return modelManager_; }

    /// <summary>
    /// テクスチャを管理するTextureManagerを取得する
    /// </summary>
    [[nodiscard]] TextureManager* GetTextureManager() const { return textureManager_; }

    /// <summary>
    /// モデルのファイル（.obj / .gltf / .glb / .vrm）を読み込んで、複数の3Dオブジェクトで共有するモデルを生成する。
    /// 呼ぶたびに新しく作るので、通常は ModelManager::LoadModel を使う（同じファイルを1つにまとめられる）
    /// </summary>
    /// <param name="directoryPath">モデルのファイルが存在するディレクトリパス</param>
    /// <param name="filename">読み込むファイル名（拡張子で読み方を選ぶ）</param>
    /// <returns>生成したモデルデータ</returns>
    [[nodiscard]] std::shared_ptr<Model> CreateModel(const std::string& directoryPath, const std::string& filename);

    /// <summary>
    /// 基本図形のモデルを生成する（PrimitiveTypeごとの基準サイズ。白テクスチャ）。
    /// 呼ぶたびに新しく作るので、通常は ModelManager::GetPrimitive を使う（種類ごとに1つにまとめられる）
    /// </summary>
    /// <param name="type">図形の種類</param>
    [[nodiscard]] std::shared_ptr<Model> CreatePrimitiveModel(PrimitiveType type);

    /// <summary>
    /// モデル（共有の描画データ）を参照する3Dオブジェクトを生成する
    /// </summary>
    /// <param name="model">参照する共有モデルデータ</param>
    /// <returns>生成した3Dオブジェクト</returns>
    [[nodiscard]] std::unique_ptr<Object3d> CreateObject3d(std::shared_ptr<const Model> model);

    /// <summary>
    /// 3Dオブジェクトの生成に使うObject3dCommonを設定する（Frameworkが、Object3dCommonの初期化後に1度だけ呼ぶ）
    /// </summary>
    /// <param name="object3dCommon">全3Dオブジェクトで共有するデータ・処理</param>
    void SetObject3dCommon(Object3dCommon* object3dCommon) { object3dCommon_ = object3dCommon; }

    /// <summary>
    /// スプライトの生成に使うSpriteCommonを設定する（Frameworkが、SpriteCommonの初期化後に1度だけ呼ぶ）
    /// </summary>
    /// <param name="spriteCommon">全スプライトで共有するデータ・処理</param>
    void SetSpriteCommon(SpriteCommon* spriteCommon) { spriteCommon_ = spriteCommon; }

    /// <summary>
    /// 白テクスチャで、指定サイズの矩形スプライトを生成する
    /// </summary>
    /// <param name="width">スプライトの幅</param>
    /// <param name="height">スプライトの高さ</param>
    /// <returns>生成したスプライト</returns>
    [[nodiscard]] std::unique_ptr<Sprite> CreateSprite(float width, float height);

    /// <summary>
    /// テクスチャを貼ったスプライトを、テクスチャと同じ大きさで生成する
    /// </summary>
    /// <param name="texture">貼るテクスチャ</param>
    /// <returns>生成したスプライト</returns>
    [[nodiscard]] std::unique_ptr<Sprite> CreateSprite(const TextureHandle& texture);

    /// <summary>
    /// テクスチャファイルを読み込み、GPUへ転送してSRVを作成しハンドルを返す
    /// </summary>
    /// <param name="filePath">読み込むテクスチャファイルのパス</param>
    /// <returns>読み込んだテクスチャのハンドル</returns>
    [[nodiscard]] TextureHandle LoadTexture(const std::string& filePath);

    /// <summary>
    /// 白い1x1のデフォルトテクスチャを取得する（テクスチャなしで色だけで描画したいときに使う）
    /// </summary>
    [[nodiscard]] const TextureHandle& GetWhiteTexture() const { return textureManager_->GetWhiteTexture(); }

private:
    ID3D12Device* device_ = nullptr;
    TextureManager* textureManager_ = nullptr;
    ModelManager* modelManager_ = nullptr;
    SpriteCommon* spriteCommon_ = nullptr;
    Object3dCommon* object3dCommon_ = nullptr;
};

} // namespace Engine
