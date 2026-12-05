#pragma once
#include <array>
#include <memory>
#include "TutorialDirector.h"
#include "../../Engine/2D/Sprite.h"
#include "../../Engine/Graphics/AssetFactory.h"
#include "../../Engine/Math/Vector2.h"

namespace Shooter {

/// <summary>
/// チュートリアルの画面の表示。上に「TUTORIAL」の見出し、その下に今の段階の説明（画像）と、進み具合のゲージを出す。
/// 段階が始まると、説明が小さい状態から弾むように広がって出る。条件を満たすと「OK!」が大きく出て弾み、
/// 次の段階に移る直前に、説明と「OK!」が縮みながら消える
/// </summary>
class TutorialOverlay {
public:
	/// <summary>
	/// 画像（Resource/UI/tutorial_*.png）を読み、スプライトを作る
	/// </summary>
	void Initialize(Engine::AssetFactory* assetFactory);

	/// <summary>
	/// 進行に合わせて、説明・ゲージ・「OK!」の大きさと透明度を決める
	/// </summary>
	void Update(const TutorialDirector& director);

	/// <summary>
	/// 描く（スプライトの描画の準備をしてから呼ぶ）
	/// </summary>
	void Draw();

private:
	// 画像の中心を基準に、拡大・縮小して出すスプライト
	struct Item {
		std::unique_ptr<Engine::Sprite> sprite;
		Engine::Vector2 baseSize = { 0.0f, 0.0f }; // 画像そのままの大きさ（倍率 1 のとき）
	};

	static Item CreateItem(Engine::AssetFactory* assetFactory, const char* path);
	static void Place(Item& item, const Engine::Vector2& center, float scale, float alpha);

	Item label_;                                   // 「TUTORIAL」
	std::array<Item, kTutorialStepCount> prompts_; // 段階ごとの説明
	Item ok_;                                      // 条件を満たしたときの「OK!」
	std::unique_ptr<Engine::Sprite> gaugeBack_;    // 進み具合のゲージの枠
	std::unique_ptr<Engine::Sprite> gaugeFill_;    // 進み具合のゲージの中身
	int promptIndex_ = -1;                         // 出している説明（-1 は、出さない）
	bool okVisible_ = false;
};

} // namespace Shooter
