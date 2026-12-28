#include "GameParamsEditor.h"
#include <algorithm>

#include "Core/ImGuiManager.h" // ImGui を使う箇所は、ImGuiManager.h をインクルードする

namespace Shooter {

namespace {

constexpr float kStatusShowTime = 4.0f; // 保存・読み込みの結果を出しておく時間（秒）

#ifdef USE_IMGUI
// 範囲は、SanitizeGameParams が決める（ここでは制限せず、変わったら、すぐに範囲に収める）
bool EditFloat(const char* label, float& value, float speed, const char* format = "%.2f") {
	return ImGui::DragFloat(label, &value, speed, 0.0f, 0.0f, format);
}

bool EditInt(const char* label, int& value) {
	return Engine::ImGuiEx::InputInt(label, &value); // - / + はアクセントカラー
}

// 割合（0〜1）は、スライダーで
bool EditRatio(const char* label, float& value) {
	return ImGui::SliderFloat(label, &value, 0.0f, 1.0f, "%.2f");
}

bool EditPlayer(GameParams& p) {
	bool changed = false;
	ImGui::SeparatorText("Movement");
	changed |= EditFloat("Speed", p.player.speed, 0.05f);
	changed |= EditFloat("Acceleration", p.player.acceleration, 0.5f, "%.1f");
	changed |= EditFloat("Deceleration", p.player.deceleration, 0.5f, "%.1f");
	changed |= EditFloat("Turn Speed", p.player.turnSpeed, 0.1f, "%.1f");
	ImGui::SeparatorText("Health");
	changed |= EditInt("Lives (next play)", p.player.maxHp);
	changed |= EditFloat("Invulnerable Time (s)", p.player.invulnerableTime, 0.01f);
	ImGui::SeparatorText("Shot");
	changed |= EditFloat("Fire Interval (s)", p.shot.fireInterval, 0.002f, "%.3f");
	changed |= EditInt("Max Bullets", p.shot.maxBullets);
	changed |= EditFloat("Bullet Speed", p.shot.bulletSpeed, 0.1f, "%.1f");
	changed |= EditFloat("Bullet Lifetime (s)", p.shot.bulletLifetime, 0.01f);
	changed |= EditFloat("Bullet Radius", p.shot.bulletRadius, 0.005f, "%.3f");
	changed |= EditInt("Damage", p.shot.damage);
	changed |= EditFloat("Recall Speed", p.shot.recallSpeed, 0.1f, "%.1f");
	ImGui::SeparatorText("Ricochet");
	changed |= EditInt("Max Bounces", p.shot.maxBounces);
	changed |= EditFloat("Radius / Bounce", p.shot.radiusPerBounce, 0.005f, "%.3f");
	changed |= EditInt("Damage / Bounce", p.shot.damagePerBounce);
	changed |= EditFloat("Speed / Bounce", p.shot.speedPerBounce, 0.1f, "%.1f");
	changed |= EditInt("Pierce After Bounces", p.shot.pierceAfterBounces);
	return changed;
}

bool EditEnemy(EnemyParams& e) {
	bool changed = false;
	ImGui::SeparatorText("Chaser (common)");
	changed |= EditInt("HP", e.hp);
	changed |= EditFloat("Speed", e.speed, 0.05f);
	changed |= EditFloat("Acceleration", e.acceleration, 0.5f, "%.1f");
	changed |= EditFloat("Turn Speed", e.turnSpeed, 0.1f, "%.1f");
	changed |= EditInt("Lives Lost / Touch", e.contactDamage);
	changed |= EditFloat("Spawn Min Distance", e.spawnMinDistance, 0.1f, "%.1f");
	ImGui::SeparatorText("Turret");
	changed |= EditInt("Turret HP", e.turretHp);
	changed |= EditInt("Turret Max Alive", e.turretMaxAlive);
	changed |= EditFloat("Turret Spawn Min Distance", e.turretSpawnMinDistance, 0.1f, "%.1f");
	changed |= EditFloat("Fire Interval (s)", e.turretFireInterval, 0.05f);
	changed |= EditFloat("Windup (s)", e.turretWindup, 0.05f);
	changed |= EditFloat("Shot Speed", e.turretShotSpeed, 0.1f);
	changed |= EditFloat("Shot Radius", e.turretShotRadius, 0.01f);
	changed |= EditInt("Shot Bounces", e.turretShotBounces);
	changed |= EditFloat("Shot Lifetime (s)", e.turretShotLifetime, 0.1f);
	changed |= EditInt("Lives Lost / Shot", e.turretShotDamage);
	ImGui::SeparatorText("Brute");
	changed |= EditInt("Brute HP", e.bruteHp);
	changed |= EditFloat("Brute Size", e.bruteSize, 0.05f);
	changed |= EditFloat("Brute Speed Scale", e.bruteSpeedScale, 0.01f);
	return changed;
}

bool EditPhase(PhaseParams& phase) {
	bool changed = false;
	changed |= EditFloat("Duration (s)", phase.duration, 0.5f, "%.1f");
	changed |= EditFloat("Spawn Interval (s)", phase.spawnInterval, 0.01f);
	changed |= EditInt("Max Alive", phase.maxAlive);
	changed |= EditFloat("Speed Scale", phase.speedScale, 0.01f);
	changed |= EditInt("HP Bonus (chaser)", phase.hpBonus);
	changed |= EditRatio("Turret Chance", phase.turretChance);
	changed |= EditRatio("Brute Chance", phase.bruteChance);
	return changed;
}

bool EditPhases(PhaseFlowParams& flow) {
	bool changed = false;
	changed |= EditFloat("Break Time (s)", flow.breakTime, 0.05f, "%.1f");
	for (size_t i = 0; i < flow.phases.size(); ++i) {
		ImGui::PushID(static_cast<int>(i));
		if (ImGui::TreeNodeEx("Phase", ImGuiTreeNodeFlags_DefaultOpen, "Phase %d", static_cast<int>(i) + 1)) {
			changed |= EditPhase(flow.phases[i]);
			ImGui::TreePop();
		}
		ImGui::PopID();
	}
	const int count = static_cast<int>(flow.phases.size());
	if (count < kMaxPhaseCount && ImGui::Button("Add Phase")) {
		flow.phases.push_back(MakeDefaultPhase(count));
		changed = true;
	}
	if (count > 1) {
		ImGui::SameLine();
		if (ImGui::Button("Remove Last Phase")) {
			flow.phases.pop_back();
			changed = true;
		}
	}
	return changed;
}
#endif

} // namespace

void GameParamsEditor::SetStatus(const std::string& message, bool isError) {
	status_ = message;
	statusIsError_ = isError;
	statusTimer_ = kStatusShowTime;
}

void GameParamsEditor::MarkSaved(const GameParams& params) {
	savedText_ = GameParamsToJsonText(params);
	hasSnapshot_ = true;
	dirty_ = false;
}

GameParamsEditResult GameParamsEditor::Draw(GameParamsStore& store, const std::string& path, float deltaTime) {
	GameParamsEditResult result;
#ifdef USE_IMGUI
	if (!hasSnapshot_) {
		MarkSaved(store.Current()); // 起動時に読んだ値を、保存してある値とみなす
	}
	statusTimer_ = (std::max)(0.0f, statusTimer_ - deltaTime);
	const ArenaParams arenaBefore = store.Current().arena;
	bool changed = false;

	// 保存していない変更があれば、タイトルに出す（### 以降を ID にして、タイトルが変わっても、同じウィンドウのまま）
	ImGui::SetNextWindowSize(ImVec2(380.0f, 560.0f), ImGuiCond_FirstUseEver);
	ImGui::Begin(dirty_ ? "Tuning (unsaved)###Tuning" : "Tuning###Tuning");
	ImGui::TextDisabled("%s", path.c_str());
	if (ImGui::Button("Save")) {
		if (store.Save(path)) {
			MarkSaved(store.Current());
			SetStatus("Saved", false);
		} else {
			SetStatus(store.GetLastError(), true);
		}
	}
	ImGui::SameLine();
	if (ImGui::Button("Load")) {
		if (store.Load(path)) {
			MarkSaved(store.Current());
			SetStatus("Loaded (unsaved changes discarded)", false);
			changed = true;
		} else {
			SetStatus(store.GetLastError(), true);
		}
	}
	ImGui::SameLine();
	if (ImGui::Button("Reset to Defaults")) {
		store.ResetToDefaults();
		SetStatus("Reset to defaults (not saved yet)", false);
		changed = true;
	}
	if (dirty_) {
		ImGui::SameLine();
		ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.25f, 1.0f), "* unsaved");
	}
	if (statusTimer_ > 0.0f) {
		const ImVec4 color = statusIsError_ ? ImVec4(1.0f, 0.4f, 0.4f, 1.0f) : ImVec4(0.5f, 1.0f, 0.5f, 1.0f);
		ImGui::TextColored(color, "%s", status_.c_str());
	}
	ImGui::Separator();

	GameParams& p = store.Edit(); // 読み込み・既定値に戻したあとも、同じ場所を指す
	if (ImGui::BeginTabBar("TuningTabs")) {
		if (ImGui::BeginTabItem("Player")) {
			changed |= EditPlayer(p);
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Enemy")) {
			changed |= EditEnemy(p.enemy);
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Phases")) {
			changed |= EditPhases(p.flow);
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Arena")) {
			changed |= EditFloat("Half Width", p.arena.halfWidth, 0.1f, "%.1f");
			changed |= EditFloat("Half Depth", p.arena.halfDepth, 0.1f, "%.1f");
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
	ImGui::End();

	if (changed) {
		store.Sanitize();
		dirty_ = GameParamsToJsonText(store.Current()) != savedText_; // 元の値に戻せば、未保存の印は消える
	}
	const ArenaParams& arenaAfter = store.Current().arena;
	result.changed = changed;
	result.arenaChanged = arenaAfter.halfWidth != arenaBefore.halfWidth || arenaAfter.halfDepth != arenaBefore.halfDepth;
#else
	(void)store;
	(void)path;
	(void)deltaTime;
#endif
	return result;
}

} // namespace Shooter
