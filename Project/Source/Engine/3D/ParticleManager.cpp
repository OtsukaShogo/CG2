#include "ParticleManager.h"
#include <algorithm>
#include <cassert>

#include "Model.h"
#include "CameraManager.h"
#include "Object3dCommon.h"
#include "Asset/ModelManager.h"
#include "Core/D3D12Util.h"
#include "Core/DirectXCommon.h"
#include "Graphics/ConstantBufferAllocator.h"
#include "Graphics/SrvManager.h"
#include "Graphics/TextureManager.h"
#include "Math/TransformMatrix.h"

namespace Engine {

ParticleManager::~ParticleManager() {
	Finalize();
}

void ParticleManager::Initialize(DirectXCommon* dxCommon, SrvManager* srvManager, TextureManager* textureManager, ModelManager* modelManager,
	PipelineStateManager* psoMgr, Object3dCommon* object3dCommon, CameraManager* cameraMgr) {
	assert(dxCommon && srvManager && textureManager && modelManager && psoMgr && object3dCommon && cameraMgr);
	dxCommon_ = dxCommon;
	srvManager_ = srvManager;
	textureManager_ = textureManager;
	modelManager_ = modelManager;
	psoMgr_ = psoMgr;
	object3dCommon_ = object3dCommon;
	cameraMgr_ = cameraMgr;

	// 頂点データの初期化・頂点リソースの生成・VBVの作成・頂点データの書き込み（Mesh がまとめて行う）
	CreateDefaultMesh();
}

void ParticleManager::Finalize() {
	for (auto& [name, group] : particleGroups_) {
		ReleaseGroup(group);
	}
	particleGroups_.clear();
	fields_.clear();
	defaultMesh_.reset();
}

void ParticleManager::CreateDefaultMesh() {
	// 大きさ1の板（xy平面、中心が原点）。-Z の方を向く（カメラの前方向は +Z なので、カメラの回転を掛けるとカメラの方を向く）
	MeshData data;
	data.vertices = {
		{ { -0.5f,  0.5f, 0.0f, 1.0f }, { 0.0f, 0.0f }, { 0.0f, 0.0f, -1.0f } }, // 左上
		{ {  0.5f,  0.5f, 0.0f, 1.0f }, { 1.0f, 0.0f }, { 0.0f, 0.0f, -1.0f } }, // 右上
		{ { -0.5f, -0.5f, 0.0f, 1.0f }, { 0.0f, 1.0f }, { 0.0f, 0.0f, -1.0f } }, // 左下
		{ {  0.5f, -0.5f, 0.0f, 1.0f }, { 1.0f, 1.0f }, { 0.0f, 0.0f, -1.0f } }, // 右下
	};
	data.indices = { 0, 1, 2, 2, 1, 3 };

	defaultMesh_ = std::make_unique<Mesh>();
	defaultMesh_->SetMeshData(std::move(data));
	defaultMesh_->Upload(dxCommon_->GetDevice());
}

void ParticleManager::CreateParticleGroup(const std::string& name, const std::string& textureFilePath, uint32_t capacity, BlendMode blendMode) {
	// 登録済みの名前かチェック
	assert(!particleGroups_.contains(name) && "同じ名前のパーティクルグループが、すでにあります");
	assert(capacity > 0);

	// 新たな空のパーティクルグループを作成し、コンテナに登録
	ParticleGroup& group = particleGroups_[name];
	group.capacity = capacity;
	group.blendMode = blendMode;
	group.particles.reserve(capacity);

	// マテリアルにテクスチャを設定（テクスチャを読み込み、SRVを記録する）
	group.textureFilePath = textureFilePath;
	group.material.SetTexture(textureFilePath.empty() ? textureManager_->GetWhiteTexture() : textureManager_->LoadTexture(textureFilePath));
	group.material.SetEnableLighting(false); // 粒は、光を受けない

	// インスタンシング用リソースの生成（フレームごとの範囲を、1つのバッファにまとめて確保する）
	const uint32_t totalInstances = capacity * kFrameCount;
	group.instancingResource = CreateBufferResource(dxCommon_->GetDevice(), sizeof(ParticleForGPU) * totalInstances);
	group.instancingResource->Map(0, nullptr, reinterpret_cast<void**>(&group.instancingData));
	for (uint32_t i = 0; i < totalInstances; ++i) {
		group.instancingData[i] = ParticleForGPU{ MakeIdentity4x4(), MakeIdentity4x4(), Vector4{ 1.0f, 1.0f, 1.0f, 1.0f } };
	}

	// インスタンシング用にSRVを確保して、SRVを作る（StructuredBuffer。フレームごとに、その範囲だけを指す）
	for (uint32_t frame = 0; frame < kFrameCount; ++frame) {
		group.instancingSrvIndex[frame] = srvManager_->Allocate();
		srvManager_->CreateSRVforStructuredBuffer(
			group.instancingSrvIndex[frame], group.instancingResource.Get(),
			capacity, sizeof(ParticleForGPU), static_cast<UINT64>(frame) * capacity);
	}
}

void ParticleManager::CreateParticleGroup(const std::string& name, const ParticleAppearance& appearance) {
	CreateParticleGroup(name, appearance.textureFilePath, appearance.capacity, appearance.blendMode);
	// 形: obj → 基本図形 → 既定の板 の順に、指定があるものを使う
	if (!appearance.modelFilePath.empty()) {
		SetParticleGroupModel(name, appearance.modelFilePath, appearance.useBillboard);
	} else if (appearance.primitive) {
		SetParticleGroupPrimitive(name, *appearance.primitive, appearance.useBillboard);
	} else {
		SetUseBillboard(name, appearance.useBillboard);
	}
}

void ParticleManager::CreateParticleGroup(const std::string& name, const ParticleTemplate& particleTemplate) {
	CreateParticleGroup(name, particleTemplate.appearance);
	ParticleGroup& group = FindGroup(name);
	group.emitSettings = particleTemplate.emit;
	group.updater = particleTemplate.updater;
}

void ParticleManager::RemoveParticleGroup(const std::string& name) {
	auto it = particleGroups_.find(name);
	if (it == particleGroups_.end()) {
		return;
	}
	ReleaseGroup(it->second);
	particleGroups_.erase(it);
}

void ParticleManager::ReleaseGroup(ParticleGroup& group) {
	if (group.instancingResource) {
		group.instancingResource->Unmap(0, nullptr);
		group.instancingData = nullptr;
		for (uint32_t frame = 0; frame < kFrameCount; ++frame) {
			srvManager_->Free(group.instancingSrvIndex[frame]);
		}
		group.instancingResource.Reset();
	}
	group.particles.clear();
	group.instanceCount = 0;
}

void ParticleManager::SetParticleGroupModel(const std::string& name, const std::string& modelFilePath, bool useBillboard) {
	SetGroupModel(FindGroup(name), modelManager_->LoadModel(modelFilePath), useBillboard);
}

void ParticleManager::SetParticleGroupPrimitive(const std::string& name, PrimitiveType type, bool useBillboard) {
	SetGroupModel(FindGroup(name), modelManager_->GetPrimitive(type), useBillboard);
}

void ParticleManager::ResetParticleGroupShape(const std::string& name, bool useBillboard) {
	ParticleGroup& group = FindGroup(name);
	group.model.reset();
	group.useBillboard = useBillboard;
	if (group.textureFilePath.empty()) {
		group.material.SetTexture(textureManager_->GetWhiteTexture());
	}
}

void ParticleManager::SetParticleGroupUpdater(const std::string& name, ParticleUpdater updater) {
	FindGroup(name).updater = std::move(updater);
}

void ParticleManager::SetGroupModel(ParticleGroup& group, std::shared_ptr<const Model> model, bool useBillboard) {
	assert(model != nullptr);
	if (group.textureFilePath.empty()) {
		group.material.SetTexture(model->GetTexture()); // テクスチャを指定していなければ、モデルのテクスチャを使う
	}
	group.model = std::move(model);
	group.useBillboard = useBillboard;
}

void ParticleManager::SetUseBillboard(const std::string& name, bool useBillboard) {
	FindGroup(name).useBillboard = useBillboard;
}

void ParticleManager::SetEmitSettings(const std::string& name, const EmitSettings& settings) {
	FindGroup(name).emitSettings = settings;
}

EmitSettings& ParticleManager::GetEmitSettings(const std::string& name) {
	return FindGroup(name).emitSettings;
}

Material& ParticleManager::GetMaterial(const std::string& name) {
	return FindGroup(name).material;
}

void ParticleManager::Emit(const std::string& name, const Vector3& position, uint32_t count) {
	// グループの「出し方の初期値」で、count 個出す
	EmitSettings settings = FindGroup(name).emitSettings;
	settings.count = count;
	Emit(name, position, settings);
}

void ParticleManager::Emit(const std::string& name, const Vector3& position, const EmitSettings& settings) {
	// 登録済みのパーティクルグループ名かチェック
	ParticleGroup& group = FindGroup(name);

	// 新たなパーティクルを作成し、指定されたパーティクルグループに登録（最大数を超える分は、出さない）
	std::vector<Particle> created;
	MakeNewParticles(settings, position, random_.GetEngine(), created);
	const size_t room = group.capacity > group.particles.size() ? group.capacity - group.particles.size() : 0;
	const size_t count = (std::min)(room, created.size());
	group.particles.insert(group.particles.end(), created.begin(), created.begin() + static_cast<std::ptrdiff_t>(count));
}

void ParticleManager::Spawn(const std::string& name, const Particle& particle) {
	ParticleGroup& group = FindGroup(name);
	if (group.particles.size() < group.capacity) {
		group.particles.push_back(particle);
	}
}

void ParticleManager::ClearParticles(const std::string& name) {
	ParticleGroup& group = FindGroup(name);
	group.particles.clear();
	group.instanceCount = 0;
}

size_t ParticleManager::GetParticleCount(const std::string& name) const {
	return FindGroup(name).particles.size();
}

size_t ParticleManager::GetTotalParticleCount() const {
	size_t total = 0;
	for (const auto& [name, group] : particleGroups_) {
		total += group.particles.size();
	}
	return total;
}

void ParticleManager::Update(float deltaTime) {
	// ビュー行列とプロジェクション行列をカメラから取得（今のカメラ。デバッグカメラ使用中はそちら）
	const Matrix4x4& viewProjection = cameraMgr_->GetViewProjection();

	// ビルボード行列の計算（カメラの回転だけを使う。既定の板は -Z 向きなので、そのままカメラの方を向く）
	Matrix4x4 billboard = cameraMgr_->GetRotateMatrix();
	billboard.m[3][0] = 0.0f;
	billboard.m[3][1] = 0.0f;
	billboard.m[3][2] = 0.0f;

	const uint32_t frameIndex = dxCommon_->GetFrameContext()->frameIndex;

	std::vector<const AccelerationField*> activeFields; // グループごとに、効く場を集める入れ物
	activeFields.reserve(fields_.size());

	// 全てのパーティクルグループについて処理する
	for (auto& [name, group] : particleGroups_) {
		// このグループに効く場（有効で、対象のグループに含まれるもの）を集める
		activeFields.clear();
		for (const auto& [fieldName, entry] : fields_) {
			if (entry.enabled && AffectsGroup(entry, name)) {
				activeFields.push_back(&entry.field);
			}
		}

		// 場の影響 → 標準の動き（移動・回転・色・大きさ）→ 差し込んだ更新処理 の順に進める。寿命に達していたらグループから外す
		const ParticleUpdater& updater = group.updater;
		group.particles.erase(std::remove_if(group.particles.begin(), group.particles.end(),
			[deltaTime, &activeFields, &updater](Particle& particle) {
				for (const AccelerationField* field : activeFields) {
					ApplyField(particle, *field, deltaTime);
				}
				if (!StepParticle(particle, deltaTime)) {
					return true;
				}
				if (updater) {
					updater(particle, deltaTime);
					return particle.age >= particle.lifetime; // 更新処理で、寿命にした粒も消す
				}
				return false;
			}), group.particles.end());

		// グループ内の全てのパーティクルについて、インスタンシング用データを書き込む（このフレームの範囲）
		ParticleForGPU* instancing = group.instancingData + static_cast<size_t>(frameIndex) * group.capacity;
		group.instanceCount = 0;
		for (const Particle& particle : group.particles) {
			if (group.instanceCount >= group.capacity) {
				break;
			}
			// ワールド行列（大きさ1の形を、粒の大きさに拡大して回す）と、ワールドビュープロジェクション行列。
			// ビルボードの板は、画面上で回して（z）からカメラの方へ向け、立体の形は3軸で回す
			const float size = (std::max)(0.0f, particle.size);
			const Vector3 scale{ size, size, size };
			const Matrix4x4 world = group.useBillboard
				? Multiply(Multiply(Multiply(MakeScaleMatrix(scale), MakeRotateZMatrix(particle.rotation.z)), billboard), MakeTranslateMatrix(particle.position))
				: MakeAffineMatrix(scale, particle.rotation, particle.position);
			ParticleForGPU& data = instancing[group.instanceCount];
			data.WVP = Multiply(world, viewProjection);
			data.World = world;
			data.color = particle.color;
			++group.instanceCount;
		}
		group.drawFrame = frameIndex;
	}
}

void ParticleManager::Draw() {
	ID3D12GraphicsCommandList* commandList = dxCommon_->GetCommandList();
	ConstantBufferAllocator& constantBuffers = *dxCommon_->GetFrameContext()->constantBuffers;

	bool pipelineSet = false;
	BlendMode currentBlend = BlendMode::kNone;
	for (auto& [name, group] : particleGroups_) {
		// 粒が0個のDrawは、デバッグレイヤーで警告になるので、描かない
		if (group.instanceCount == 0) {
			continue;
		}
		// ルートシグネチャ・PSO（ブレンドが変わるときだけ切り替える）。平行光源は、パイプラインを切り替えると失われるので、セットし直す
		if (!pipelineSet || group.blendMode != currentBlend) {
			psoMgr_->SetPipeline(commandList, PipelineStateManager::kParticle, group.blendMode);
			commandList->SetGraphicsRootConstantBufferView(
				static_cast<UINT>(PipelineStateManager::RootParameter::kDirectionalLight), object3dCommon_->GetLightAddress());
			currentBlend = group.blendMode;
			pipelineSet = true;
		}
		// インスタンシングデータのSRVのDescriptorTable・マテリアル（テクスチャのSRVのDescriptorTable）
		commandList->SetGraphicsRootDescriptorTable(
			static_cast<UINT>(PipelineStateManager::RootParameter::kInstancing), srvManager_->GetGPUDescriptorHandle(group.instancingSrvIndex[group.drawFrame]));
		group.material.Bind(commandList, constantBuffers);

		// プリミティブトポロジ・VBVの設定と、DrawCall（インスタンシング描画）
		const Mesh& mesh = group.model ? group.model->GetMesh() : *defaultMesh_;
		mesh.Draw(commandList, group.instanceCount);
	}
}

void ParticleManager::AddField(const std::string& name, const AccelerationField& field) {
	assert(!fields_.contains(name) && "同じ名前の場が、すでにあります");
	fields_[name].field = field;
}

void ParticleManager::RemoveField(const std::string& name) {
	fields_.erase(name);
}

AccelerationField& ParticleManager::GetField(const std::string& name) {
	return FindField(name).field;
}

void ParticleManager::SetFieldEnabled(const std::string& name, bool enabled) {
	FindField(name).enabled = enabled;
}

bool ParticleManager::IsFieldEnabled(const std::string& name) const {
	return FindField(name).enabled;
}

void ParticleManager::SetFieldTargetGroups(const std::string& name, std::vector<std::string> groupNames) {
	FindField(name).targetGroups = std::move(groupNames);
}

bool ParticleManager::AffectsGroup(const FieldEntry& entry, const std::string& groupName) {
	return entry.targetGroups.empty() ||
		std::find(entry.targetGroups.begin(), entry.targetGroups.end(), groupName) != entry.targetGroups.end();
}

ParticleManager::FieldEntry& ParticleManager::FindField(const std::string& name) {
	auto it = fields_.find(name);
	assert(it != fields_.end() && "登録されていない場です（AddField）");
	return it->second;
}

const ParticleManager::FieldEntry& ParticleManager::FindField(const std::string& name) const {
	return const_cast<ParticleManager*>(this)->FindField(name);
}

ParticleManager::ParticleGroup& ParticleManager::FindGroup(const std::string& name) {
	auto it = particleGroups_.find(name);
	assert(it != particleGroups_.end() && "登録されていないパーティクルグループです（CreateParticleGroup）");
	return it->second;
}

const ParticleManager::ParticleGroup& ParticleManager::FindGroup(const std::string& name) const {
	return const_cast<ParticleManager*>(this)->FindGroup(name);
}

} // namespace Engine
