#include "BgmTransition.h"

namespace Engine {

BgmTransition DecideBgmTransition(const std::string& currentPath, bool currentIsPlaying, const std::string& nextPath, bool restart) {
	if (!restart && currentIsPlaying && !currentPath.empty() && currentPath == nextPath) {
		return BgmTransition::kKeep;
	}
	return BgmTransition::kSwitch;
}

} // namespace Engine
