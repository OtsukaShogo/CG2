#include "SoundThrottle.h"
#include <algorithm>

namespace Engine {

void SoundThrottle::Update(float deltaTime) {
	for (auto& [key, remaining] : cooldown_) {
		remaining = (std::max)(0.0f, remaining - deltaTime);
	}
}

bool SoundThrottle::TryPlay(const std::string& key, float minInterval) {
	if (key.empty()) {
		return false;
	}
	auto found = cooldown_.find(key);
	if (found != cooldown_.end() && found->second > 0.0f) {
		return false;
	}
	cooldown_[key] = (std::max)(0.0f, minInterval);
	return true;
}

BgmTransition DecideBgmTransition(const std::string& currentPath, bool currentIsPlaying, const std::string& nextPath, bool restart) {
	if (!restart && currentIsPlaying && !currentPath.empty() && currentPath == nextPath) {
		return BgmTransition::kKeep;
	}
	return BgmTransition::kSwitch;
}

} // namespace Engine
