#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include "ParticleEffectMath.h"
#include "Math/Vector3.h"
#include "Editor/InspectorFields.h"

namespace Engine {

class ParticleManager;

/// <summary>
/// パーティクルを発生させるエミッタ。指定したパーティクルグループに、一定の間隔（frequency 秒ごと）で count 個ずつ出す。
/// 出し方は、SetEmitSettings で設定していればそれを、なければグループの「出し方の初期値」（ParticleManager::SetEmitSettings）を使う。
/// どちらの場合も、1回に出す数は count。
/// エディタで扱える（Inspectable。位置・数・間隔を編集・上書きできる）
/// </summary>
class ParticleEmitter : public Inspectable {
public:
	/// <summary>
	/// 発生させる先を設定する
	/// </summary>
	/// <param name="manager">パーティクルマネージャ</param>
	/// <param name="groupName">発生させるパーティクルグループ名（CreateParticleGroup で作ったもの）</param>
	void Initialize(ParticleManager* manager, const std::string& groupName);

	/// <summary>
	/// 時間を進め、frequency 秒ごとに発生させる（frequency が 0 以下なら、自動では出さない）
	/// </summary>
	void Update(float deltaTime);

	/// <summary>
	/// その場で、count 個発生させる
	/// </summary>
	void Emit();

public: // エディタ（Inspectable。編集する項目は OnInspect に並べる）
	[[nodiscard]] const char* GetInspectorTypeName() const override { return "ParticleEmitter"; }

protected:
	void OnInspect(InspectorFields& fields) override;

public: // setter / getter
	void SetPosition(const Vector3& position) { position_ = position; }
	[[nodiscard]] const Vector3& GetPosition() const { return position_; }

	void SetCount(uint32_t count) { count_ = count; }
	[[nodiscard]] uint32_t GetCount() const { return count_; }

	void SetFrequency(float frequency) { frequency_ = frequency; }
	[[nodiscard]] float GetFrequency() const { return frequency_; }

	/// <summary>
	/// このエミッタだけの出し方を設定する（同じグループに、違う出し方のエミッタを置ける）
	/// </summary>
	void SetEmitSettings(const EmitSettings& settings) { emitSettings_ = settings; }

	/// <summary>
	/// このエミッタだけの出し方をやめ、グループの「出し方の初期値」に戻す
	/// </summary>
	void ClearEmitSettings() { emitSettings_.reset(); }

	/// <summary>
	/// このエミッタだけの出し方を取得する（設定していなければ nullptr。変更可能）
	/// </summary>
	[[nodiscard]] EmitSettings* GetEmitSettings() { return emitSettings_ ? &*emitSettings_ : nullptr; }

private:
	ParticleManager* manager_ = nullptr;
	std::string groupName_;

	Vector3 position_ = { 0.0f, 0.0f, 0.0f }; // 発生させる位置
	uint32_t count_ = 3;                      // 1回に出す数
	float frequency_ = 0.5f;                  // 何秒ごとに出すか
	float frequencyTime_ = 0.0f;              // 前に出してからの時間
	std::optional<EmitSettings> emitSettings_; // このエミッタだけの出し方（なければ、グループの初期値）
};

} // namespace Engine
