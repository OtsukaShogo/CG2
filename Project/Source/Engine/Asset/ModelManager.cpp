#include "ModelManager.h"
#include <cassert>

#include "AssetFactory.h"
#include "../Graphics/AssetPath.h"
#include "../Core/DebugUtil.h"

namespace Engine {

ModelManager* ModelManager::GetInstance() {
	static ModelManager instance;
	return &instance;
}

void ModelManager::Initialize(AssetFactory* factory) {
	assert(factory != nullptr);
	factory_ = factory;
	models_.clear();
	primitives_ = {};
}

void ModelManager::Finalize() {
	models_.clear();
	primitives_ = {};
	factory_ = nullptr;
}

std::shared_ptr<Model> ModelManager::LoadModel(const std::string& filePath) {
	const std::wstring key = MakeAssetKey(filePath);

	// 読み込み済みなら、それを共有する
	if (auto it = models_.find(key); it != models_.end()) {
		return it->second;
	}

	// 初めてのパスなら読み込んで登録する（失敗した場合は Model 側が球で代用し、ログを出す）
	std::string directoryPath;
	std::string filename;
	SplitAssetPath(filePath, directoryPath, filename);
	std::shared_ptr<Model> model = factory_->CreateModel(directoryPath, filename);
	models_[key] = model;
	return model;
}

std::shared_ptr<Model> ModelManager::FindModel(const std::string& filePath) {
	if (auto it = models_.find(MakeAssetKey(filePath)); it != models_.end()) {
		return it->second;
	}
	// 未登録でも止めず、球で代用して原因をログに残す（Releaseビルドでも安全に動く）
	DebugUtil::Log("[ModelManager] 読み込まれていないモデルです。球で代用します（先に LoadModel を呼ぶ）: " + filePath + "\n");
	return GetPrimitive(PrimitiveType::kSphere);
}

std::shared_ptr<Model> ModelManager::GetPrimitive(PrimitiveType type) {
	const size_t index = static_cast<size_t>(type);
	assert(index < primitives_.size());
	if (!primitives_[index]) {
		primitives_[index] = factory_->CreatePrimitiveModel(type);
	}
	return primitives_[index];
}

std::unique_ptr<Object3d> ModelManager::CreateObject3d(const std::string& filePath) {
	return factory_->CreateObject3d(FindModel(filePath));
}

std::unique_ptr<Object3d> ModelManager::CreateObject3d(PrimitiveType type) {
	return factory_->CreateObject3d(GetPrimitive(type));
}

} // namespace Engine
