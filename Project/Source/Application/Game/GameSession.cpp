#include "GameSession.h"

namespace Shooter {

bool IsBetterResult(const GameResult& a, const GameResult& b) {
	if (a.cleared != b.cleared) {
		return a.cleared;
	}
	if (a.phasesCleared != b.phasesCleared) {
		return a.phasesCleared > b.phasesCleared;
	}
	if (a.kills != b.kills) {
		return a.kills > b.kills;
	}
	return a.survivalTime > b.survivalTime;
}

GameSession& GameSession::Get() {
	static GameSession instance;
	return instance;
}

void GameSession::BeginPlay() {
	last_ = GameResult{};
	lastWasNewBest_ = false;
}

bool GameSession::Record(const GameResult& result) {
	last_ = result;
	const bool better = !hasBest_ || IsBetterResult(result, best_);
	lastWasNewBest_ = better;
	if (better) {
		best_ = result;
		hasBest_ = true;
	}
	return better;
}

void GameSession::Clear() {
	last_ = GameResult{};
	best_ = GameResult{};
	hasBest_ = false;
	lastWasNewBest_ = false;
}

} // namespace Shooter
