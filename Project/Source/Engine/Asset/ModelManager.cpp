#include "ModelManager.h"
#include <cassert>

#include "AssetFactory.h"
#include "Graphics/AssetPath.h"
#include "Core/DebugUtil.h"

namespace Engine {

void ModelManager::Initialize(AssetFactory* factory) {
	assert(factory != nullptr);
	factory_ = factory;
	models_.clear();
	primitives_ = {};
}

void ModelManager::Finalize() {
	models_.clear();
	primitives_ = {};
	animationSets_.clear();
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

std::shared_ptr<const AnimationSet> ModelManager::LoadAnimationSet(const std::string& filePath) {
	const std::wstring key = MakeAssetKey(filePath);
	if (auto it = animationSets_.find(key); it != animationSets_.end()) {
		return it->second;
	}
	auto set = std::make_shared<AnimationSet>();
	std::string error;
	if (!Engine::LoadAnimationSet(filePath, *set, error)) {
		DebugUtil::Log("[ModelManager] アニメーションを読み込めませんでした: " + filePath + "（" + error + "）\n");
		animationSets_[key] = nullptr; // 何度も読み直さない
		return nullptr;
	}
	DebugUtil::Log("[ModelManager] アニメーションを読み込みました: " + filePath + "（" + std::to_string(set->clips.size()) + " 個、人型の骨 " + std::to_string(set->humanBones.size()) + "）\n");
	animationSets_[key] = set;
	return set;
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
