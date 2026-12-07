#include "TestFramework.h"
#include "Source/Application/Game/GameParams.h"
#include "Source/Application/Game/ShooterConfig.h"
#include "Source/Engine/Serialization/Json.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using namespace Engine;
using namespace Shooter;

namespace {

bool SameParams(const GameParams& a, const GameParams& b) {
	return GameParamsToJsonText(a) == GameParamsToJsonText(b);
}

// テストで使う、一時フォルダの中のファイル
std::string TempPath(const char* name) {
	return (std::filesystem::temp_directory_path() / "CG2_GameParamsTests" / name).string();
}

} // namespace

// ---- 既定値 ----

TEST_CASE(GameParams_DefaultsHaveThreePhasesThatGetHarder) {
	const GameParams params = MakeDefaultGameParams();
	CHECK(params.flow.phases.size() == 3);
	for (size_t i = 1; i < params.flow.phases.size(); ++i) {
		const PhaseParams& previous = params.flow.phases[i - 1];
		const PhaseParams& current = params.flow.phases[i];
		CHECK(current.spawnInterval <= previous.spawnInterval); // 出てくる間隔が短く
		CHECK(current.maxAlive >= previous.maxAlive);           // 数が多く
		CHECK(current.speedScale >= previous.speedScale);       // 速く
	}
	// 敵は、自機より遅い（逃げられる）
	CHECK(params.enemy.speed * params.flow.phases.back().speedScale < params.player.speed);
}

TEST_CASE(GameParams_DefaultBulletRules) {
	// 弾は3発まで（撃ったら呼び戻す）、跳ね返りは4回まで、跳ね返っていなくても敵を貫通する
	const GameParams params = MakeDefaultGameParams();
	const ShotParams& shot = params.shot;
	CHECK(shot.maxBullets == 3);
	CHECK(shot.maxBounces == 4);
	CHECK(shot.pierceAfterBounces == 0);
	CHECK(shot.speedPerBounce > 0.0f); // 跳ね返るほど、速くなる
	CHECK(shot.recallSpeed > params.player.speed); // 戻る弾は、自機より速い（逃げても、必ず追いつく）
}

TEST_CASE(GameParams_DefaultsAreAlreadyInRange) {
	GameParams params = MakeDefaultGameParams();
	const GameParams before = params;
	SanitizeGameParams(params);
	CHECK(SameParams(params, before)); // 既定値は、範囲に収める必要がない
}

TEST_CASE(GameParams_DefaultPhaseOutOfRangeUsesLast) {
	CHECK(MakeDefaultPhase(99).maxAlive == MakeDefaultPhase(2).maxAlive);
	CHECK(MakeDefaultPhase(-1).maxAlive == MakeDefaultPhase(0).maxAlive);
}

// ---- 範囲に収める ----

TEST_CASE(GameParams_SanitizeClampsExtremeValues) {
	GameParams params = MakeDefaultGameParams();
	params.arena.halfWidth = 1.0f;          // 狭すぎ
	params.arena.halfDepth = 1000.0f;       // 広すぎ
	params.shot.fireInterval = 0.0f;        // 0 で、無限に撃てる
	params.shot.maxBounces = -3;
	params.player.maxHp = 0;
	params.enemy.hp = 0;
	params.flow.phases[0].maxAlive = 100000; // プールの容量より多い
	params.shot.maxBullets = 0;              // 1発も撃てない
	params.shot.pierceAfterBounces = -1;
	params.flow.phases[1].duration = -5.0f;
	SanitizeGameParams(params);
	CHECK(params.arena.halfWidth >= 8.0f);
	CHECK(params.arena.halfDepth <= 60.0f);
	CHECK(params.shot.fireInterval > 0.0f);
	CHECK(params.shot.maxBounces == 0);
	CHECK(params.player.maxHp >= 1);
	CHECK(params.enemy.hp >= 1);
	CHECK(params.flow.phases[0].maxAlive == Config::kEnemyPoolCapacity);
	CHECK(params.shot.maxBullets >= 1);
	CHECK(params.shot.pierceAfterBounces == 0);
	CHECK(params.flow.phases[1].duration >= 1.0f);
}

TEST_CASE(GameParams_SanitizeReplacesNotANumber) {
	GameParams params = MakeDefaultGameParams();
	params.player.speed = std::nanf("");
	params.shot.bulletSpeed = INFINITY;
	SanitizeGameParams(params);
	CHECK(params.player.speed == PlayerParams{}.speed);  // 数でなければ、既定値
	CHECK(std::isfinite(params.shot.bulletSpeed));
}

TEST_CASE(GameParams_SanitizeKeepsPhaseCountInRange) {
	GameParams params = MakeDefaultGameParams();
	params.flow.phases.clear();
	SanitizeGameParams(params);
	CHECK(params.flow.phases.size() == 3); // 空なら、既定のフェーズ
	params.flow.phases.resize(20);
	SanitizeGameParams(params);
	CHECK(static_cast<int>(params.flow.phases.size()) == kMaxPhaseCount);
}

// ---- JSON ----

TEST_CASE(GameParams_JsonRoundTrip) {
	GameParams params = MakeDefaultGameParams();
	params.arena.halfWidth = 25.5f;
	params.shot.fireInterval = 0.08f;
	params.shot.maxBounces = 3;
	params.enemy.hp = 4;
	params.flow.breakTime = 2.0f;
	params.flow.phases.push_back(PhaseParams{ 70.0f, 0.4f, 50, 1.4f, 2 });

	const std::string text = GameParamsToJsonText(params);
	GameParams loaded = MakeDefaultGameParams();
	std::string error;
	CHECK(GameParamsFromJsonText(text, loaded, &error));
	CHECK(error.empty());
	CHECK(SameParams(loaded, params));
	CHECK(loaded.flow.phases.size() == 4);
	CHECK(loaded.shot.fireInterval == 0.08f);   // float の値が、まったく同じに戻る
	CHECK(loaded.arena.halfWidth == 25.5f);
}

TEST_CASE(GameParams_JsonIsReadable) {
	const std::string text = GameParamsToJsonText(MakeDefaultGameParams());
	// 人が書き換えやすいよう、字下げされ、float は短い形で書かれる
	CHECK(text.find("\n  \"arena\": {") != std::string::npos);
	CHECK(text.find("\"fireInterval\": 0.12") != std::string::npos);
	CHECK(text.find("0.11999") == std::string::npos);
	CHECK(text.back() == '\n');
}

TEST_CASE(GameParams_PartialJsonKeepsOtherValues) {
	GameParams params = MakeDefaultGameParams();
	params.player.speed = 9.0f;
	// 書かれた項目だけが変わる。知らない項目・型の違う項目は、無視する
	CHECK(GameParamsFromJsonText(R"({ "shot": { "fireInterval": 0.2, "damage": "three" }, "unknown": 1 })", params));
	CHECK_NEAR(params.shot.fireInterval, 0.2, 1e-6);
	CHECK(params.shot.damage == ShotParams{}.damage);
	CHECK(params.player.speed == 9.0f);
	CHECK(params.flow.phases.size() == 3);
}

TEST_CASE(GameParams_JsonPhasesResizeList) {
	GameParams params = MakeDefaultGameParams();
	// 配列の数に合わせる。書かれていない項目は、そのフェーズの今の値（増えた分は、既定のフェーズ）
	CHECK(GameParamsFromJsonText(R"({ "flow": { "phases": [ { "duration": 10 }, { "maxAlive": 5 } ] } })", params));
	CHECK(params.flow.phases.size() == 2);
	CHECK_NEAR(params.flow.phases[0].duration, 10.0, 1e-6);
	CHECK(params.flow.phases[0].maxAlive == MakeDefaultPhase(0).maxAlive);
	CHECK(params.flow.phases[1].maxAlive == 5);
	CHECK(GameParamsFromJsonText(R"({ "flow": { "phases": [ {}, {}, {}, {} ] } })", params));
	CHECK(params.flow.phases.size() == 4);
	CHECK(params.flow.phases[3].maxAlive == MakeDefaultPhase(3).maxAlive);
	// 空の配列は、フェーズを消さない
	CHECK(GameParamsFromJsonText(R"({ "flow": { "phases": [] } })", params));
	CHECK(params.flow.phases.size() == 4);
}

TEST_CASE(GameParams_JsonValuesAreSanitized) {
	GameParams params = MakeDefaultGameParams();
	CHECK(GameParamsFromJsonText(R"({ "arena": { "halfWidth": -100 }, "shot": { "maxBounces": 1e20 } })", params));
	CHECK(params.arena.halfWidth >= 8.0f);
	CHECK(params.shot.maxBounces == 10);
}

TEST_CASE(GameParams_InvalidJsonLeavesParamsUnchanged) {
	GameParams params = MakeDefaultGameParams();
	params.enemy.speed = 2.0f;
	const GameParams before = params;
	std::string error;
	CHECK(!GameParamsFromJsonText("{ \"enemy\": { \"speed\": 9 ", params, &error));
	CHECK(!error.empty());
	CHECK(SameParams(params, before));
	CHECK(!GameParamsFromJsonText("[1, 2, 3]", params, &error)); // 最上位が、オブジェクトでない
	CHECK(SameParams(params, before));
}

// ---- ファイル ----

TEST_CASE(GameParams_SaveAndLoadFile) {
	const std::string path = TempPath("sub/params.json"); // フォルダがなくても、作って保存する
	std::filesystem::remove_all(std::filesystem::path(path).parent_path().parent_path());

	GameParams params = MakeDefaultGameParams();
	params.player.maxHp = 7;
	params.flow.phases.pop_back();
	std::string error;
	CHECK(SaveGameParamsFile(path, params, &error));
	CHECK(error.empty());

	GameParams loaded = MakeDefaultGameParams();
	CHECK(LoadGameParamsFile(path, loaded, &error));
	CHECK(SameParams(loaded, params));
	CHECK(loaded.player.maxHp == 7);
	CHECK(loaded.flow.phases.size() == 2);

	std::filesystem::remove_all(std::filesystem::path(path).parent_path().parent_path());
}

TEST_CASE(GameParams_LoadMissingOrBrokenFileFails) {
	GameParams params = MakeDefaultGameParams();
	const GameParams before = params;
	std::string error;
	CHECK(!LoadGameParamsFile(TempPath("does_not_exist.json"), params, &error));
	CHECK(!error.empty());
	CHECK(SameParams(params, before));

	const std::string broken = TempPath("broken.json");
	std::filesystem::create_directories(std::filesystem::path(broken).parent_path());
	{
		std::ofstream file(broken, std::ios::binary);
		file << "{ \"arena\": ";
	}
	CHECK(!LoadGameParamsFile(broken, params, &error));
	CHECK(error.find("broken.json") != std::string::npos); // どのファイルか分かる
	CHECK(SameParams(params, before));
	std::filesystem::remove_all(std::filesystem::path(broken).parent_path());
}

namespace {

// expected にある項目が、actual にすべてあるか（オブジェクトは、入れ子まで調べる。配列は、各要素を expected の最初の要素と比べる）
bool HasAllKeys(const JsonValue& expected, const JsonValue& actual) {
	if (expected.IsObject()) {
		if (!actual.IsObject()) {
			return false;
		}
		for (size_t i = 0; i < expected.Size(); ++i) {
			const JsonValue* member = actual.Find(expected.KeyAt(i));
			if (!member || !HasAllKeys(expected.ValueAt(i), *member)) {
				return false;
			}
		}
		return true;
	}
	if (expected.IsArray() && expected.Size() > 0) {
		if (!actual.IsArray()) {
			return false;
		}
		for (size_t i = 0; i < actual.Size(); ++i) {
			if (!HasAllKeys(expected.At(0), actual.At(i))) {
				return false;
			}
		}
	}
	return true;
}

} // namespace

TEST_CASE(GameParams_ShippedFileIsValidAndComplete) {
	// リポジトリに入れてある調整値のファイル（Resource/Data/GameParams.json）は、読めて、すべての項目が書かれている
	// （値は、遊びながら調整したもので、コードの既定値と違ってよい。項目を足したら、ファイルにも足す）
	// このテストのソースの1つ上（Project）が、ゲームの作業フォルダ
	const std::filesystem::path projectDir = std::filesystem::path(__FILE__).parent_path().parent_path();
	const std::string path = (projectDir / Config::kGameParamsPath).string();
	GameParams loaded = MakeDefaultGameParams();
	std::string error;
	CHECK(LoadGameParamsFile(path, loaded, &error));
	CHECK(error.empty());

	std::ifstream file(path, std::ios::binary);
	const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	const JsonParseResult parsed = ParseJson(text);
	CHECK(parsed.ok);
	CHECK(HasAllKeys(GameParamsToJson(MakeDefaultGameParams()), parsed.value));

	// 範囲に収まった値が書かれている（読み直して保存しても、値が変わらない）
	GameParams resaved = loaded;
	SanitizeGameParams(resaved);
	CHECK(SameParams(resaved, loaded));
}

TEST_CASE(GameParams_HasAllKeysDetectsMissing) {
	CHECK(HasAllKeys(GameParamsToJson(MakeDefaultGameParams()), GameParamsToJson(MakeDefaultGameParams())));
	const JsonParseResult missing = ParseJson(R"({ "arena": { "halfWidth": 20 } })");
	CHECK(!HasAllKeys(GameParamsToJson(MakeDefaultGameParams()), missing.value));
}

// ---- 全体で共有する値 ----

TEST_CASE(GameParamsStore_StartsWithDefaultsAndResets) {
	GameParamsStore store;
	CHECK(SameParams(store.Current(), MakeDefaultGameParams()));
	store.Edit().shot.fireInterval = 0.5f;
	CHECK(store.Current().shot.fireInterval == 0.5f);
	store.Edit().shot.fireInterval = -1.0f;
	store.Sanitize();
	CHECK(store.Current().shot.fireInterval > 0.0f);
	store.ResetToDefaults();
	CHECK(SameParams(store.Current(), MakeDefaultGameParams()));
}

TEST_CASE(GameParamsStore_SaveLoadAndReportErrors) {
	const std::string path = TempPath("store.json");
	GameParamsStore store;
	store.Edit().enemy.hp = 9;
	CHECK(store.Save(path));
	CHECK(store.GetLastError().empty());
	store.ResetToDefaults();
	CHECK(store.Load(path));
	CHECK(store.Current().enemy.hp == 9);
	CHECK(!store.Load(TempPath("missing.json")));
	CHECK(!store.GetLastError().empty());
	CHECK(store.Current().enemy.hp == 9); // 読めなければ、今の値のまま
	std::filesystem::remove_all(std::filesystem::path(path).parent_path());
}
