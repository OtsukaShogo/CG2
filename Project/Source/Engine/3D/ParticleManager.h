#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <d3d12.h>
#include <wrl/client.h>

#include "ParticleTemplate.h"
#include "Core/FrameContext.h"
#include "Core/PipelineStateManager.h"
#include "Graphics/Material.h"
#include "Graphics/Mesh.h"
#include "Math/Matrix4x4.h"
#include "Math/Random.h"

namespace Engine {

class DirectXCommon;
class SrvManager;
class TextureManager;
class ModelManager;
class Object3dCommon;
class CameraManager;
class Model;

/// <summary>
/// インスタンシング描画で、粒1つ分としてGPUへ送るデータ（Particle.VS.hlsl の ParticleForGPU と同じ並び）
/// </summary>
struct ParticleForGPU {
	Matrix4x4 WVP;
	Matrix4x4 World;
	Vector4   color;
};

/// <summary>
/// パーティクルシステム全体を管理するクラス（Framework が持つ）。
/// 使うテクスチャ（と形）ごとに、名前を付けた「パーティクルグループ」を作り、グループごとに1回の DrawCall で、インスタンシング描画する。
/// 形は、既定ではマネージャが作る板（ビルボードで常にカメラの方を向く）。obj のモデルや基本図形にも差し替えられる。
/// グループは、テンプレート（ParticleTemplate。標準は ParticleTemplates::Spark など）からも作れる。
/// 場（Field）を名前を付けて複数置くと、範囲内の粒に加速度を与える（全グループ、または指定したグループだけ）。
/// 使い方: シーンの Initialize で CreateParticleGroup（必要なら AddField）、毎フレーム Update と Draw（シーンが呼ぶ）、
/// Finalize で RemoveParticleGroup（RemoveField）
/// </summary>
class ParticleManager {
public:
	/// <summary>
	/// グループの最大数（同時に存在できる粒の数）の既定値
	/// </summary>
	static constexpr uint32_t kDefaultCapacity = 1024;

	ParticleManager() = default;
	~ParticleManager();

	ParticleManager(const ParticleManager&) = delete;
	ParticleManager& operator=(const ParticleManager&) = delete;

	/// <summary>
	/// 初期化する（乱数・既定の板の頂点データ・頂点バッファビューを作る）
	/// </summary>
	/// <param name="dxCommon">デバイス・コマンドリスト・定数バッファの取得元</param>
	/// <param name="srvManager">インスタンシング用SRVの確保元</param>
	/// <param name="textureManager">グループのテクスチャの読み込みに使う</param>
	/// <param name="modelManager">グループの形を obj にするときの読み込みに使う</param>
	/// <param name="psoMgr">パーティクル用のパイプラインのセットに使う</param>
	/// <param name="object3dCommon">3Dオブジェクトと同じ平行光源を使うため</param>
	/// <param name="cameraMgr">ビュープロジェクション行列・ビルボード用の回転の取得元（今のカメラ）</param>
	void Initialize(DirectXCommon* dxCommon, SrvManager* srvManager, TextureManager* textureManager, ModelManager* modelManager,
		PipelineStateManager* psoMgr, Object3dCommon* object3dCommon, CameraManager* cameraMgr);

	/// <summary>
	/// すべてのグループを削除する（SRVの番号も返却する）。GPUの処理が終わった後に呼ぶ
	/// </summary>
	void Finalize();

public: // グループ
	/// <summary>
	/// パーティクルグループを作って登録する（名前が登録済みなら停止する）
	/// </summary>
	/// <param name="name">グループ名（Emit などで指定する）</param>
	/// <param name="textureFilePath">粒に貼るテクスチャ（空なら、モデルのテクスチャか白）</param>
	/// <param name="capacity">同時に存在できる粒の最大数（超えた分は、出さない）</param>
	/// <param name="blendMode">ブレンドモード（火花・光は加算、煙などは通常）</param>
	void CreateParticleGroup(const std::string& name, const std::string& textureFilePath,
		uint32_t capacity = kDefaultCapacity, BlendMode blendMode = BlendMode::kAdd);

	/// <summary>
	/// 見た目を指定して、パーティクルグループを作る（テクスチャ・形・ビルボード・ブレンド・最大数）
	/// </summary>
	void CreateParticleGroup(const std::string& name, const ParticleAppearance& appearance);

	/// <summary>
	/// テンプレートから、パーティクルグループを作る（見た目 + 出し方の初期値 + 動き）
	/// </summary>
	void CreateParticleGroup(const std::string& name, const ParticleTemplate& particleTemplate);

	/// <summary>
	/// パーティクルグループを削除する（SRVの番号も返却する）。GPUが使い終わった後（シーンの終了時など）に呼ぶ
	/// </summary>
	void RemoveParticleGroup(const std::string& name);

	/// <summary>
	/// パーティクルグループが登録されているか
	/// </summary>
	[[nodiscard]] bool HasParticleGroup(const std::string& name) const { return particleGroups_.contains(name); }

	/// <summary>
	/// グループの形を、obj のモデルにする（破片の立方体など）。テクスチャを指定していないグループは、モデルのテクスチャを使う。
	/// モデルの大きさ 1 が、粒の大きさ（Particle::startSize など）1 になる
	/// </summary>
	/// <param name="name">グループ名</param>
	/// <param name="modelFilePath">obj ファイルのパス（ModelManager で読み込む）</param>
	/// <param name="useBillboard">カメラの方へ向けるか（立体の形は false が自然）</param>
	void SetParticleGroupModel(const std::string& name, const std::string& modelFilePath, bool useBillboard = false);

	/// <summary>
	/// グループの形を、基本図形にする（立方体・球など。ModelManager の共有のモデルを使う）。
	/// 大きさは基本図形の基準サイズのまま（立方体は一辺1、球は直径2）
	/// </summary>
	void SetParticleGroupPrimitive(const std::string& name, PrimitiveType type, bool useBillboard = false);

	/// <summary>
	/// グループの形を、マネージャの既定の板に戻す
	/// </summary>
	void ResetParticleGroupShape(const std::string& name, bool useBillboard = true);

	/// <summary>
	/// 粒1つごとの更新処理を差し込む（標準の動きの後に呼ばれる。空にすると外す）
	/// </summary>
	void SetParticleGroupUpdater(const std::string& name, ParticleUpdater updater);

	/// <summary>
	/// 粒をカメラの方へ向けるか（ビルボード）を設定する。既定の板は true
	/// </summary>
	void SetUseBillboard(const std::string& name, bool useBillboard);

	/// <summary>
	/// グループの「出し方の初期値」を設定する（Emit(名前, 位置, 個数) で使う）
	/// </summary>
	void SetEmitSettings(const std::string& name, const EmitSettings& settings);

	/// <summary>
	/// グループの「出し方の初期値」を取得する（変更可能）
	/// </summary>
	[[nodiscard]] EmitSettings& GetEmitSettings(const std::string& name);

	/// <summary>
	/// グループのマテリアルを取得する（全体の色・UV変換など。変更可能）
	/// </summary>
	[[nodiscard]] Material& GetMaterial(const std::string& name);

public: // 発生
	/// <summary>
	/// 指定したグループに、粒を count 個発生させる（出し方は、グループの「出し方の初期値」）
	/// </summary>
	void Emit(const std::string& name, const Vector3& position, uint32_t count);

	/// <summary>
	/// 指定したグループに、出し方を指定して粒を発生させる（個数は settings.count）
	/// </summary>
	void Emit(const std::string& name, const Vector3& position, const EmitSettings& settings);

	/// <summary>
	/// 指定したグループに、作った粒を1つ追加する（自分で動きを決めたいとき）
	/// </summary>
	void Spawn(const std::string& name, const Particle& particle);

	/// <summary>
	/// 指定したグループの粒を、すべて消す
	/// </summary>
	void ClearParticles(const std::string& name);

	/// <summary>
	/// 指定したグループに今ある粒の数を取得する
	/// </summary>
	[[nodiscard]] size_t GetParticleCount(const std::string& name) const;

	/// <summary>
	/// すべてのグループの粒の数の合計を取得する（エディタの統計に出す）
	/// </summary>
	[[nodiscard]] size_t GetTotalParticleCount() const;

public: // 場（Field）
	/// <summary>
	/// 場を登録する（名前が登録済みなら停止する）。既定では、すべてのグループに効く
	/// </summary>
	/// <param name="name">場の名前</param>
	/// <param name="field">加速度と範囲</param>
	void AddField(const std::string& name, const AccelerationField& field);

	/// <summary>
	/// 場を削除する（登録されていなければ、何もしない）
	/// </summary>
	void RemoveField(const std::string& name);

	/// <summary>
	/// すべての場を削除する
	/// </summary>
	void ClearFields() { fields_.clear(); }

	/// <summary>
	/// 場が登録されているか
	/// </summary>
	[[nodiscard]] bool HasField(const std::string& name) const { return fields_.contains(name); }

	/// <summary>
	/// 場の加速度と範囲を取得する（変更可能。動く場は、毎フレーム範囲を書き換える）
	/// </summary>
	[[nodiscard]] AccelerationField& GetField(const std::string& name);

	/// <summary>
	/// 場の有効・無効を切り替える（無効の間は、効かない）
	/// </summary>
	void SetFieldEnabled(const std::string& name, bool enabled);
	[[nodiscard]] bool IsFieldEnabled(const std::string& name) const;

	/// <summary>
	/// 場を効かせるグループを指定する（空なら、すべてのグループに効く）
	/// </summary>
	/// <param name="name">場の名前</param>
	/// <param name="groupNames">効かせるパーティクルグループ名</param>
	void SetFieldTargetGroups(const std::string& name, std::vector<std::string> groupNames);

public: // 毎フレーム（シーンが呼ぶ）
	/// <summary>
	/// すべてのグループの粒を進め（場の影響 → 移動 → 寿命切れを消す）、インスタンシング用のデータを書き込む（今のカメラを使うので、カメラを動かした後に呼ぶ）
	/// </summary>
	void Update(float deltaTime);

	/// <summary>
	/// すべてのグループを描画する（グループごとに1回の DrawCall）。3Dオブジェクトの後、UIの前に呼ぶ
	/// </summary>
	void Draw();

private:
	// パーティクルグループ（使うテクスチャ・形ごとのまとまり）
	struct ParticleGroup {
		// マテリアル（テクスチャのファイルパスと、テクスチャのSRV）
		std::string textureFilePath;
		Material material;
		BlendMode blendMode = BlendMode::kAdd;

		// 形（nullptr なら、マネージャの既定の板）
		std::shared_ptr<const Model> model;
		bool useBillboard = true;

		// 動きの追加（空なら、標準の動きだけ）
		ParticleUpdater updater;

		// パーティクルのリスト（最大 capacity 個）と、出し方の初期値
		std::vector<Particle> particles;
		uint32_t capacity = 0;
		EmitSettings emitSettings;

		// インスタンシング（GPUが前のフレームを読んでいる間に上書きしないよう、フレームごとに別の範囲を使う）
		Microsoft::WRL::ComPtr<ID3D12Resource> instancingResource;
		ParticleForGPU* instancingData = nullptr; // 書き込むためのポインタ
		uint32_t instancingSrvIndex[kFrameCount] = {};
		uint32_t instanceCount = 0;               // Update で書き込んだ数（Draw で描く数）
		uint32_t drawFrame = 0;                   // Update で書き込んだフレームの範囲
	};

	// 登録した場（有効・無効と、効かせるグループ）
	struct FieldEntry {
		AccelerationField field;
		bool enabled = true;
		std::vector<std::string> targetGroups; // 空なら、すべてのグループ
	};

	// 名前の場を取得する（登録されていなければ停止する）
	[[nodiscard]] FieldEntry& FindField(const std::string& name);
	[[nodiscard]] const FieldEntry& FindField(const std::string& name) const;

	// グループの形をモデルにする（テクスチャを指定していなければ、モデルのテクスチャを使う）
	void SetGroupModel(ParticleGroup& group, std::shared_ptr<const Model> model, bool useBillboard);

	// 場が、そのグループに効くか
	[[nodiscard]] static bool AffectsGroup(const FieldEntry& entry, const std::string& groupName);

	// 名前のグループを取得する（登録されていなければ停止する）
	[[nodiscard]] ParticleGroup& FindGroup(const std::string& name);
	[[nodiscard]] const ParticleGroup& FindGroup(const std::string& name) const;

	// グループのGPUリソースを手放す（SRVの番号の返却・Unmap）
	void ReleaseGroup(ParticleGroup& group);

	// 既定の形（大きさ1の板。-Z 向きなので、カメラの回転をそのまま掛けると、カメラの方を向く）を作る
	void CreateDefaultMesh();

private:
	DirectXCommon* dxCommon_ = nullptr;
	SrvManager* srvManager_ = nullptr;
	TextureManager* textureManager_ = nullptr;
	ModelManager* modelManager_ = nullptr;
	PipelineStateManager* psoMgr_ = nullptr;
	Object3dCommon* object3dCommon_ = nullptr;
	CameraManager* cameraMgr_ = nullptr;

	Random random_;                     // 粒の発生に使う乱数
	std::unique_ptr<Mesh> defaultMesh_; // 既定の板（頂点データ・頂点バッファビュー）

	// パーティクルグループ（キー: グループ名）
	std::unordered_map<std::string, ParticleGroup> particleGroups_;

	// 場（キー: 場の名前）
	std::unordered_map<std::string, FieldEntry> fields_;
};

} // namespace Engine
