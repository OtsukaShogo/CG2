#include "GameParamsEditor.h"
#include <algorithm>

#ifdef USE_IMGUI
#include "External/imgui/imgui.h"
#endif

namespace Shooter {

namespace {

constexpr float kStatusShowTime = 4.0f; // 保存・読み込みの結果を出しておく時間（秒）

#ifdef USE_IMGUI
// 範囲は、SanitizeGameParams が決める（ここでは制限せず、変わったら、すぐに範囲に収める）
bool EditFloat(const char* label, float& value, float speed, const char* format = "%.2f") {
	return ImGui::DragFloat(label, &value, speed, 0.0f, 0.0f, format);
}

bool EditInt(const char* label, int& value) {
	return ImGui::InputInt(label, &value);
}

bool EditPhase(PhaseParams& phase) {
	bool changed = false;
	changed |= EditFloat("Duration (s)", phase.duration, 0.5f, "%.1f");
	changed |= EditFloat("Spawn Interval (s)", phase.spawnInterval, 0.01f);
	changed |= EditInt("Max Alive", phase.maxAlive);
	changed |= EditFloat("Speed Scale", phase.speedScale, 0.01f);
	changed |= EditInt("HP Bonus", phase.hpBonus);
	changed |= EditFloat("Turret Chance", phase.turretChance, 0.01f);
	changed |= EditFloat("Brute Chance", phase.bruteChance, 0.01f);
	return changed;
}
#endif

} // namespace

void GameParamsEditor::SetStatus(const std::string& message, bool isError) {
	status_ = message;
	statusIsError_ = isError;
	statusTimer_ = kStatusShowTime;
}

GameParamsEditResult GameParamsEditor::Draw(GameParamsStore& store, const std::string& path, float deltaTime) {
	GameParamsEditResult result;
#ifdef USE_IMGUI
	statusTimer_ = (std::max)(0.0f, statusTimer_ - deltaTime);
	const ArenaParams arenaBefore = store.Current().arena;
	bool changed = false;

	ImGui::Begin("Tuning");
	ImGui::TextDisabled("%s", path.c_str());
	if (ImGui::Button("Save")) {
		if (store.Save(path)) {
			SetStatus("Saved", false);
		} else {
			SetStatus(store.GetLastError(), true);
		}
	}
	ImGui::SameLine();
	if (ImGui::Button("Load")) {
		if (store.Load(path)) {
			SetStatus("Loaded", false);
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
	if (statusTimer_ > 0.0f) {
		const ImVec4 color = statusIsError_ ? ImVec4(1.0f, 0.4f, 0.4f, 1.0f) : ImVec4(0.5f, 1.0f, 0.5f, 1.0f);
		ImGui::TextColored(color, "%s", status_.c_str());
	}

	GameParams& p = store.Edit(); // 読み込み・既定値に戻したあとも、同じ場所を指す
	if (ImGui::CollapsingHeader("Arena", ImGuiTreeNodeFlags_DefaultOpen)) {
		changed |= EditFloat("Half Width", p.arena.halfWidth, 0.1f, "%.1f");
		changed |= EditFloat("Half Depth", p.arena.halfDepth, 0.1f, "%.1f");
	}
	if (ImGui::CollapsingHeader("Shot", ImGuiTreeNodeFlags_DefaultOpen)) {
		changed |= EditFloat("Fire Interval (s)", p.shot.fireInterval, 0.002f, "%.3f");
		changed |= EditFloat("Bullet Speed", p.shot.bulletSpeed, 0.1f, "%.1f");
		changed |= EditFloat("Bullet Lifetime (s)", p.shot.bulletLifetime, 0.01f);
		changed |= EditFloat("Bullet Radius", p.shot.bulletRadius, 0.005f, "%.3f");
		changed |= EditInt("Damage", p.shot.damage);
		changed |= EditInt("Max Bullets", p.shot.maxBullets);
		changed |= EditInt("Max Bounces", p.shot.maxBounces);
		changed |= EditFloat("Radius / Bounce", p.shot.radiusPerBounce, 0.005f, "%.3f");
		changed |= EditInt("Damage / Bounce", p.shot.damagePerBounce);
		changed |= EditInt("Pierce After Bounces", p.shot.pierceAfterBounces);
		changed |= EditFloat("Speed / Bounce", p.shot.speedPerBounce, 0.1f, "%.1f");
		changed |= EditFloat("Recall Speed", p.shot.recallSpeed, 0.1f, "%.1f");
	}
	if (ImGui::CollapsingHeader("Player")) {
		changed |= EditFloat("Speed", p.player.speed, 0.05f);
		changed |= EditFloat("Acceleration", p.player.acceleration, 0.5f, "%.1f");
		changed |= EditFloat("Deceleration", p.player.deceleration, 0.5f, "%.1f");
		changed |= EditFloat("Turn Speed", p.player.turnSpeed, 0.1f, "%.1f");
		changed |= EditInt("Lives (next play)", p.player.maxHp);
		changed |= EditFloat("Invulnerable Time (s)", p.player.invulnerableTime, 0.01f);
	}
	if (ImGui::CollapsingHeader("Enemy")) {
		ImGui::PushID("Enemy");
		changed |= EditFloat("Speed", p.enemy.speed, 0.05f);
		changed |= EditFloat("Acceleration", p.enemy.acceleration, 0.5f, "%.1f");
		changed |= EditFloat("Turn Speed", p.enemy.turnSpeed, 0.1f, "%.1f");
		changed |= EditInt("HP", p.enemy.hp);
		changed |= EditInt("Lives Lost / Hit", p.enemy.contactDamage);
		changed |= EditFloat("Spawn Min Distance", p.enemy.spawnMinDistance, 0.1f, "%.1f");
		ImGui::SeparatorText("Turret");
		changed |= EditInt("Turret HP", p.enemy.turretHp);
		changed |= EditInt("Turret Max Alive", p.enemy.turretMaxAlive);
		changed |= EditFloat("Turret Spawn Min Distance", p.enemy.turretSpawnMinDistance, 0.1f, "%.1f");
		changed |= EditFloat("Fire Interval (s)", p.enemy.turretFireInterval, 0.05f);
		changed |= EditFloat("Windup (s)", p.enemy.turretWindup, 0.05f);
		changed |= EditFloat("Shot Speed", p.enemy.turretShotSpeed, 0.1f);
		changed |= EditFloat("Shot Radius", p.enemy.turretShotRadius, 0.01f);
		changed |= EditInt("Shot Bounces", p.enemy.turretShotBounces);
		changed |= EditFloat("Shot Lifetime (s)", p.enemy.turretShotLifetime, 0.1f);
		changed |= EditInt("Shot Damage", p.enemy.turretShotDamage);
		ImGui::SeparatorText("Brute");
		changed |= EditInt("Brute HP", p.enemy.bruteHp);
		changed |= EditFloat("Brute Size", p.enemy.bruteSize, 0.05f);
		changed |= EditFloat("Brute Speed Scale", p.enemy.bruteSpeedScale, 0.01f);
		ImGui::PopID();
	}
	if (ImGui::CollapsingHeader("Phases", ImGuiTreeNodeFlags_DefaultOpen)) {
		changed |= EditFloat("Break Time (s)", p.flow.breakTime, 0.05f, "%.1f");
		for (size_t i = 0; i < p.flow.phases.size(); ++i) {
			ImGui::PushID(static_cast<int>(i));
			if (ImGui::TreeNode("Phase", "Phase %d", static_cast<int>(i) + 1)) {
				changed |= EditPhase(p.flow.phases[i]);
				ImGui::TreePop();
			}
			ImGui::PopID();
		}
		const int count = static_cast<int>(p.flow.phases.size());
		if (count < kMaxPhaseCount && ImGui::Button("Add Phase")) {
			p.flow.phases.push_back(MakeDefaultPhase(count));
			changed = true;
		}
		if (count > 1) {
			ImGui::SameLine();
			if (ImGui::Button("Remove Last Phase")) {
				p.flow.phases.pop_back();
				changed = true;
			}
		}
	}
	ImGui::End();

	if (changed) {
		store.Sanitize();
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
