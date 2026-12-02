#include "MenuCursor.h"

namespace Shooter {

void MenuCursor::Reset(int index) {
	index_ = (index >= 0 && index < itemCount_) ? index : 0;
	stickDirection_ = 0;
	repeatTimer_ = 0.0f;
}

void MenuCursor::Move(int step) {
	index_ = ((index_ + step) % itemCount_ + itemCount_) % itemCount_; // 端を越えたら、反対の端へ
}

bool MenuCursor::Update(const MenuNavInput& input, float deltaTime) {
	const int before = index_;

	// キー・ボタン: 押した瞬間に1つ（上と下を同時に押したら、動かない）
	if (input.upPressed != input.downPressed) {
		Move(input.upPressed ? -1 : 1);
	}

	// スティック: 画面の上が+なので、上へ倒すと、前の選択肢（-1）
	int direction = stickDirection_;
	if (stickDirection_ == 0) {
		if (input.stickY >= kStickOn) {
			direction = -1;
		} else if (input.stickY <= -kStickOn) {
			direction = 1;
		}
	} else if (stickDirection_ < 0 && input.stickY <= -kStickOn) {
		direction = 1; // 戻さずに、反対へ倒した
	} else if (stickDirection_ > 0 && input.stickY >= kStickOn) {
		direction = -1;
	} else {
		const bool released = (stickDirection_ < 0) ? input.stickY < kStickOff : input.stickY > -kStickOff;
		if (released) {
			direction = 0;
		}
	}

	if (direction != stickDirection_) {
		stickDirection_ = direction;
		if (direction != 0) {
			Move(direction); // 倒した瞬間に、1つ
			repeatTimer_ = kRepeatDelay;
		}
	} else if (direction != 0) {
		// 倒し続けている: 少し待ってから、一定の間隔で動く
		repeatTimer_ -= deltaTime;
		while (repeatTimer_ <= 0.0f) {
			Move(direction);
			repeatTimer_ += kRepeatInterval;
		}
	}

	return index_ != before;
}

} // namespace Shooter
