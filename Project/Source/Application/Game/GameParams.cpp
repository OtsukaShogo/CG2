#include "GameParams.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>
#include "ShooterConfig.h"
#include "../../Engine/Serialization/Json.h"

using namespace Engine;

namespace Shooter {

namespace {

constexpr int kFileVersion = 1; // ファイルの形の版（項目の意味を変えたときに上げる）

// float を、JSON に書く数にする。float のまま double にすると 0.12 が 0.11999999731779099 のように書かれるので、
// float として最も短い書き方（0.12）を経由して、見た目どおりの double にする
double CleanFloat(float value) {
	char buffer[32];
	const auto [ptr, ec] = std::to_chars(buffer, buffer + sizeof(buffer), value);
	double result = static_cast<double>(value);
	if (ec == std::errc() && std::from_chars(buffer, ptr, result).ec != std::errc()) {
		result = static_cast<double>(value);
	}
	return result;
}

void ReadFloat(const JsonValue& object, const char* key, float& out) {
	const JsonValue* value = object.Find(key);
	if (value && value->IsNumber()) {
		out = static_cast<float>(value->AsNumber());
	}
}

void ReadInt(const JsonValue& object, const char* key, int& out) {
	const JsonValue* value = object.Find(key);
	if (value && value->IsNumber() && std::isfinite(value->AsNumber())) {
		// int に収まらない値で、変換が壊れないように、先に範囲を絞る
		const double clamped = (std::clamp)(value->AsNumber(), -1.0e9, 1.0e9);
		out = static_cast<int>(std::lround(clamped));
	}
}

void ClampFloat(float& value, float minValue, float maxValue, float fallback) {
	if (!std::isfinite(value)) {
		value = fallback;
	}
	value = (std::clamp)(value, minValue, maxValue);
}

void ClampInt(int& value, int minValue, int maxValue) {
	value = (std::clamp)(value, minValue, maxValue);
}

const JsonValue* FindObject(const JsonValue& json, const char* key) {
	const JsonValue* value = json.Find(key);
	return (value && value->IsObject()) ? value : nullptr;
}

JsonValue PhaseToJson(const PhaseParams& phase) {
	JsonValue json = JsonValue::MakeObject();
	json.Set("duration", CleanFloat(phase.duration));
	json.Set("spawnInterval", CleanFloat(phase.spawnInterval));
	json.Set("maxAlive", phase.maxAlive);
	json.Set("speedScale", CleanFloat(phase.speedScale));
	json.Set("hpBonus", phase.hpBonus);
	json.Set("turretChance", CleanFloat(phase.turretChance));
	json.Set("bruteChance", CleanFloat(phase.bruteChance));
	return json;
}

void PhaseFromJson(const JsonValue& json, PhaseParams& phase) {
	ReadFloat(json, "duration", phase.duration);
	ReadFloat(json, "spawnInterval", phase.spawnInterval);
	ReadInt(json, "maxAlive", phase.maxAlive);
	ReadFloat(json, "speedScale", phase.speedScale);
	ReadInt(json, "hpBonus", phase.hpBonus);
	ReadFloat(json, "turretChance", phase.turretChance);
	ReadFloat(json, "bruteChance", phase.bruteChance);
}

} // namespace

PhaseParams MakeDefaultPhase(int index) {
	// 1: 敵が出るだけ。2: 数と速さが増え、砲台が混ざる。3: さらに多く・速く・硬く、大型も混ざる
	static const PhaseParams kPhases[] = {
		{ 40.0f, 1.0f, 15, 1.0f, 0, 0.0f, 0.0f },
		{ 50.0f, 0.75f, 25, 1.1f, 0, 0.2f, 0.0f },
		{ 60.0f, 0.6f, 35, 1.2f, 1, 0.15f, 0.15f },
	};
	constexpr int kCount = static_cast<int>(std::size(kPhases));
	return kPhases[(std::clamp)(index, 0, kCount - 1)];
}

GameParams MakeDefaultGameParams() {
	GameParams params;
	for (int i = 0; i < 3; ++i) {
		params.flow.phases.push_back(MakeDefaultPhase(i));
	}
	return params;
}

void SanitizeGameParams(GameParams& params) {
	const GameParams d; // 数でない値を戻す先（構造体の既定値）

	ClampFloat(params.arena.halfWidth, 8.0f, 60.0f, d.arena.halfWidth);
	ClampFloat(params.arena.halfDepth, 6.0f, 60.0f, d.arena.halfDepth);

	PlayerParams& p = params.player;
	ClampFloat(p.speed, 0.5f, 40.0f, d.player.speed);
	ClampFloat(p.acceleration, 1.0f, 500.0f, d.player.acceleration);
	ClampFloat(p.deceleration, 1.0f, 500.0f, d.player.deceleration);
	ClampFloat(p.turnSpeed, 0.5f, 60.0f, d.player.turnSpeed);
	ClampInt(p.maxHp, 1, 99);
	ClampFloat(p.invulnerableTime, 0.0f, 5.0f, d.player.invulnerableTime);

	ShotParams& s = params.shot;
	ClampFloat(s.fireInterval, 0.02f, 2.0f, d.shot.fireInterval);
	ClampFloat(s.bulletSpeed, 1.0f, 100.0f, d.shot.bulletSpeed);
	ClampFloat(s.bulletLifetime, 0.1f, 10.0f, d.shot.bulletLifetime);
	ClampFloat(s.bulletRadius, 0.02f, 2.0f, d.shot.bulletRadius);
	ClampInt(s.damage, 1, 99);
	ClampInt(s.maxBullets, 1, Config::kBulletPoolCapacity); // プールの容量より多くは、飛ばせない
	ClampInt(s.maxBounces, 0, 10);
	ClampFloat(s.radiusPerBounce, 0.0f, 1.0f, d.shot.radiusPerBounce);
	ClampInt(s.damagePerBounce, 0, 99);
	ClampInt(s.pierceAfterBounces, 0, 11);
	ClampFloat(s.speedPerBounce, 0.0f, 50.0f, d.shot.speedPerBounce);
	ClampFloat(s.recallSpeed, 1.0f, 150.0f, d.shot.recallSpeed);

	EnemyParams& e = params.enemy;
	ClampFloat(e.speed, 0.0f, 40.0f, d.enemy.speed);
	ClampFloat(e.acceleration, 0.1f, 500.0f, d.enemy.acceleration);
	ClampFloat(e.turnSpeed, 0.1f, 60.0f, d.enemy.turnSpeed);
	ClampInt(e.hp, 1, 999);
	ClampInt(e.contactDamage, 0, 99);
	ClampFloat(e.spawnMinDistance, 0.0f, 100.0f, d.enemy.spawnMinDistance);
	ClampInt(e.turretHp, 1, 999);
	ClampInt(e.turretMaxAlive, 0, Config::kEnemyPoolCapacity);
	ClampFloat(e.turretSpawnMinDistance, 0.0f, 100.0f, d.enemy.turretSpawnMinDistance);
	ClampFloat(e.turretFireInterval, 0.2f, 30.0f, d.enemy.turretFireInterval);
	ClampFloat(e.turretWindup, 0.0f, 10.0f, d.enemy.turretWindup);
	e.turretWindup = (std::min)(e.turretWindup, e.turretFireInterval); // 撃つ間隔より長く光らない
	ClampFloat(e.turretShotSpeed, 0.5f, 60.0f, d.enemy.turretShotSpeed);
	ClampFloat(e.turretShotRadius, 0.05f, 2.0f, d.enemy.turretShotRadius);
	ClampInt(e.turretShotBounces, 0, 10);
	ClampFloat(e.turretShotLifetime, 0.1f, 60.0f, d.enemy.turretShotLifetime);
	ClampInt(e.turretShotDamage, 0, 99);
	ClampInt(e.bruteHp, 1, 999);
	ClampFloat(e.bruteSize, 0.5f, 4.0f, d.enemy.bruteSize);
	ClampFloat(e.bruteSpeedScale, 0.0f, 5.0f, d.enemy.bruteSpeedScale);

	PhaseFlowParams& f = params.flow;
	ClampFloat(f.breakTime, 0.0f, 30.0f, d.flow.breakTime);
	if (f.phases.empty()) {
		f.phases = MakeDefaultGameParams().flow.phases;
	}
	if (static_cast<int>(f.phases.size()) > kMaxPhaseCount) {
		f.phases.resize(static_cast<size_t>(kMaxPhaseCount));
	}
	for (PhaseParams& phase : f.phases) {
		const PhaseParams pd;
		ClampFloat(phase.duration, 1.0f, 600.0f, pd.duration);
		ClampFloat(phase.spawnInterval, 0.05f, 30.0f, pd.spawnInterval);
		ClampInt(phase.maxAlive, 1, Config::kEnemyPoolCapacity); // プールの容量より多くは、出せない
		ClampFloat(phase.speedScale, 0.1f, 5.0f, pd.speedScale);
		ClampInt(phase.hpBonus, 0, 99);
		ClampFloat(phase.turretChance, 0.0f, 1.0f, pd.turretChance);
		ClampFloat(phase.bruteChance, 0.0f, 1.0f, pd.bruteChance);
	}
}

JsonValue GameParamsToJson(const GameParams& params) {
	JsonValue arena = JsonValue::MakeObject();
	arena.Set("halfWidth", CleanFloat(params.arena.halfWidth));
	arena.Set("halfDepth", CleanFloat(params.arena.halfDepth));

	const PlayerParams& p = params.player;
	JsonValue player = JsonValue::MakeObject();
	player.Set("speed", CleanFloat(p.speed));
	player.Set("acceleration", CleanFloat(p.acceleration));
	player.Set("deceleration", CleanFloat(p.deceleration));
	player.Set("turnSpeed", CleanFloat(p.turnSpeed));
	player.Set("maxHp", p.maxHp);
	player.Set("invulnerableTime", CleanFloat(p.invulnerableTime));

	const ShotParams& s = params.shot;
	JsonValue shot = JsonValue::MakeObject();
	shot.Set("fireInterval", CleanFloat(s.fireInterval));
	shot.Set("bulletSpeed", CleanFloat(s.bulletSpeed));
	shot.Set("bulletLifetime", CleanFloat(s.bulletLifetime));
	shot.Set("bulletRadius", CleanFloat(s.bulletRadius));
	shot.Set("damage", s.damage);
	shot.Set("maxBullets", s.maxBullets);
	shot.Set("maxBounces", s.maxBounces);
	shot.Set("radiusPerBounce", CleanFloat(s.radiusPerBounce));
	shot.Set("damagePerBounce", s.damagePerBounce);
	shot.Set("pierceAfterBounces", s.pierceAfterBounces);
	shot.Set("speedPerBounce", CleanFloat(s.speedPerBounce));
	shot.Set("recallSpeed", CleanFloat(s.recallSpeed));

	const EnemyParams& e = params.enemy;
	JsonValue enemy = JsonValue::MakeObject();
	enemy.Set("speed", CleanFloat(e.speed));
	enemy.Set("acceleration", CleanFloat(e.acceleration));
	enemy.Set("turnSpeed", CleanFloat(e.turnSpeed));
	enemy.Set("hp", e.hp);
	enemy.Set("contactDamage", e.contactDamage);
	enemy.Set("spawnMinDistance", CleanFloat(e.spawnMinDistance));
	enemy.Set("turretHp", e.turretHp);
	enemy.Set("turretMaxAlive", e.turretMaxAlive);
	enemy.Set("turretSpawnMinDistance", CleanFloat(e.turretSpawnMinDistance));
	enemy.Set("turretFireInterval", CleanFloat(e.turretFireInterval));
	enemy.Set("turretWindup", CleanFloat(e.turretWindup));
	enemy.Set("turretShotSpeed", CleanFloat(e.turretShotSpeed));
	enemy.Set("turretShotRadius", CleanFloat(e.turretShotRadius));
	enemy.Set("turretShotBounces", e.turretShotBounces);
	enemy.Set("turretShotLifetime", CleanFloat(e.turretShotLifetime));
	enemy.Set("turretShotDamage", e.turretShotDamage);
	enemy.Set("bruteHp", e.bruteHp);
	enemy.Set("bruteSize", CleanFloat(e.bruteSize));
	enemy.Set("bruteSpeedScale", CleanFloat(e.bruteSpeedScale));

	JsonValue phases = JsonValue::MakeArray();
	for (const PhaseParams& phase : params.flow.phases) {
		phases.PushBack(PhaseToJson(phase));
	}
	JsonValue flow = JsonValue::MakeObject();
	flow.Set("breakTime", CleanFloat(params.flow.breakTime));
	flow.Set("phases", std::move(phases));

	JsonValue root = JsonValue::MakeObject();
	root.Set("version", kFileVersion);
	root.Set("arena", std::move(arena));
	root.Set("player", std::move(player));
	root.Set("shot", std::move(shot));
	root.Set("enemy", std::move(enemy));
	root.Set("flow", std::move(flow));
	return root;
}

void GameParamsFromJson(const JsonValue& json, GameParams& params) {
	if (const JsonValue* arena = FindObject(json, "arena")) {
		ReadFloat(*arena, "halfWidth", params.arena.halfWidth);
		ReadFloat(*arena, "halfDepth", params.arena.halfDepth);
	}
	if (const JsonValue* player = FindObject(json, "player")) {
		PlayerParams& p = params.player;
		ReadFloat(*player, "speed", p.speed);
		ReadFloat(*player, "acceleration", p.acceleration);
		ReadFloat(*player, "deceleration", p.deceleration);
		ReadFloat(*player, "turnSpeed", p.turnSpeed);
		ReadInt(*player, "maxHp", p.maxHp);
		ReadFloat(*player, "invulnerableTime", p.invulnerableTime);
	}
	if (const JsonValue* shot = FindObject(json, "shot")) {
		ShotParams& s = params.shot;
		ReadFloat(*shot, "fireInterval", s.fireInterval);
		ReadFloat(*shot, "bulletSpeed", s.bulletSpeed);
		ReadFloat(*shot, "bulletLifetime", s.bulletLifetime);
		ReadFloat(*shot, "bulletRadius", s.bulletRadius);
		ReadInt(*shot, "damage", s.damage);
		ReadInt(*shot, "maxBullets", s.maxBullets);
		ReadInt(*shot, "maxBounces", s.maxBounces);
		ReadFloat(*shot, "radiusPerBounce", s.radiusPerBounce);
		ReadInt(*shot, "damagePerBounce", s.damagePerBounce);
		ReadInt(*shot, "pierceAfterBounces", s.pierceAfterBounces);
		ReadFloat(*shot, "speedPerBounce", s.speedPerBounce);
		ReadFloat(*shot, "recallSpeed", s.recallSpeed);
	}
	if (const JsonValue* enemy = FindObject(json, "enemy")) {
		EnemyParams& e = params.enemy;
		ReadFloat(*enemy, "speed", e.speed);
		ReadFloat(*enemy, "acceleration", e.acceleration);
		ReadFloat(*enemy, "turnSpeed", e.turnSpeed);
		ReadInt(*enemy, "hp", e.hp);
		ReadInt(*enemy, "contactDamage", e.contactDamage);
		ReadFloat(*enemy, "spawnMinDistance", e.spawnMinDistance);
		ReadInt(*enemy, "turretHp", e.turretHp);
		ReadInt(*enemy, "turretMaxAlive", e.turretMaxAlive);
		ReadFloat(*enemy, "turretSpawnMinDistance", e.turretSpawnMinDistance);
		ReadFloat(*enemy, "turretFireInterval", e.turretFireInterval);
		ReadFloat(*enemy, "turretWindup", e.turretWindup);
		ReadFloat(*enemy, "turretShotSpeed", e.turretShotSpeed);
		ReadFloat(*enemy, "turretShotRadius", e.turretShotRadius);
		ReadInt(*enemy, "turretShotBounces", e.turretShotBounces);
		ReadFloat(*enemy, "turretShotLifetime", e.turretShotLifetime);
		ReadInt(*enemy, "turretShotDamage", e.turretShotDamage);
		ReadInt(*enemy, "bruteHp", e.bruteHp);
		ReadFloat(*enemy, "bruteSize", e.bruteSize);
		ReadFloat(*enemy, "bruteSpeedScale", e.bruteSpeedScale);
	}
	if (const JsonValue* flow = FindObject(json, "flow")) {
		ReadFloat(*flow, "breakTime", params.flow.breakTime);
		const JsonValue* phases = flow->Find("phases");
		if (phases && phases->IsArray()) {
			// フェーズの数は、配列に合わせる。それぞれ、今の値（増えた分は、既定のフェーズ）に、書かれた項目を上書きする
			std::vector<PhaseParams> loaded;
			for (size_t i = 0; i < phases->Size() && static_cast<int>(i) < kMaxPhaseCount; ++i) {
				PhaseParams phase = i < params.flow.phases.size() ? params.flow.phases[i] : MakeDefaultPhase(static_cast<int>(i));
				if (phases->At(i).IsObject()) {
					PhaseFromJson(phases->At(i), phase);
				}
				loaded.push_back(phase);
			}
			if (!loaded.empty()) {
				params.flow.phases = std::move(loaded);
			}
		}
	}
	SanitizeGameParams(params);
}

std::string GameParamsToJsonText(const GameParams& params) {
	return WriteJson(GameParamsToJson(params), 2) + "\n";
}

bool GameParamsFromJsonText(const std::string& text, GameParams& params, std::string* outError) {
	const JsonParseResult parsed = ParseJson(text);
	if (!parsed.ok) {
		if (outError) {
			*outError = parsed.error;
		}
		return false;
	}
	if (!parsed.value.IsObject()) {
		if (outError) {
			*outError = "the top level must be an object";
		}
		return false;
	}
	GameParamsFromJson(parsed.value, params);
	if (outError) {
		outError->clear();
	}
	return true;
}

bool SaveGameParamsFile(const std::string& path, const GameParams& params, std::string* outError) {
	const std::filesystem::path filePath(path);
	std::error_code ec;
	if (filePath.has_parent_path()) {
		std::filesystem::create_directories(filePath.parent_path(), ec);
		if (ec) {
			if (outError) {
				*outError = "cannot create folder: " + filePath.parent_path().string();
			}
			return false;
		}
	}
	std::ofstream file(filePath, std::ios::binary | std::ios::trunc);
	if (!file) {
		if (outError) {
			*outError = "cannot open for writing: " + path;
		}
		return false;
	}
	const std::string text = GameParamsToJsonText(params);
	file.write(text.data(), static_cast<std::streamsize>(text.size()));
	if (!file) {
		if (outError) {
			*outError = "failed to write: " + path;
		}
		return false;
	}
	if (outError) {
		outError->clear();
	}
	return true;
}

bool LoadGameParamsFile(const std::string& path, GameParams& params, std::string* outError) {
	std::ifstream file(std::filesystem::path(path), std::ios::binary);
	if (!file) {
		if (outError) {
			*outError = "cannot open: " + path;
		}
		return false;
	}
	const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	std::string error;
	if (!GameParamsFromJsonText(text, params, &error)) {
		if (outError) {
			*outError = path + ": " + error;
		}
		return false;
	}
	if (outError) {
		outError->clear();
	}
	return true;
}

GameParamsStore& GameParamsStore::Get() {
	static GameParamsStore instance;
	return instance;
}

GameParamsStore::GameParamsStore() : params_(MakeDefaultGameParams()) {}

bool GameParamsStore::Load(const std::string& path) {
	return LoadGameParamsFile(path, params_, &lastError_);
}

bool GameParamsStore::Save(const std::string& path) {
	SanitizeGameParams(params_);
	return SaveGameParamsFile(path, params_, &lastError_);
}

} // namespace Shooter
