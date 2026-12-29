#include "UnsavedPlacements.h"

#include <algorithm>

#include "ScenePlacement.h"

namespace Engine {

void UnsavedPlacements::StoreOnSceneEnd(const std::string& sceneName, const ScenePlacement& placement) {
	const bool discard = std::exchange(discardOnSceneEnd_, false);
	if (discard || !placement.HasUnsavedChanges()) {
		return;
	}
	Remove(sceneName);
	texts_.emplace_back(sceneName, placement.ToText());
}

std::optional<std::string> UnsavedPlacements::Take(const std::string& sceneName) {
	auto found = std::find_if(texts_.begin(), texts_.end(), [&sceneName](const auto& entry) { return entry.first == sceneName; });
	if (found == texts_.end()) {
		return std::nullopt;
	}
	std::string text = std::move(found->second);
	texts_.erase(found);
	return text;
}

void UnsavedPlacements::Rename(const std::string& from, const std::string& to) {
	for (auto& [name, text] : texts_) {
		if (name == from) {
			name = to;
		}
	}
}

void UnsavedPlacements::Remove(const std::string& sceneName) {
	std::erase_if(texts_, [&sceneName](const auto& entry) { return entry.first == sceneName; });
}

void UnsavedPlacements::DiscardAll() {
	texts_.clear();
	discardOnSceneEnd_ = true;
}

std::vector<std::string> UnsavedPlacements::GetSceneNames() const {
	std::vector<std::string> names;
	names.reserve(texts_.size());
	for (const auto& entry : texts_) {
		names.push_back(entry.first);
	}
	return names;
}

} // namespace Engine
