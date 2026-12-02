#include "TestFramework.h"
#include "Source/Application/Game/MenuCursor.h"

using namespace Shooter;

namespace {

MenuNavInput Keys(bool up, bool down) {
	MenuNavInput input;
	input.upPressed = up;
	input.downPressed = down;
	return input;
}

MenuNavInput Stick(float y) {
	MenuNavInput input;
	input.stickY = y;
	return input;
}

} // namespace

TEST_CASE(MenuCursor_StartsAtTop) {
	MenuCursor cursor(3);
	CHECK(cursor.GetIndex() == 0);
	CHECK(cursor.GetItemCount() == 3);
	CHECK(!cursor.Update(MenuNavInput{}, 0.016f)); // 何もしなければ、動かない
}

TEST_CASE(MenuCursor_KeysMoveOneStepAndWrap) {
	MenuCursor cursor(3);
	CHECK(cursor.Update(Keys(false, true), 0.016f));
	CHECK(cursor.GetIndex() == 1);
	cursor.Update(Keys(false, true), 0.016f);
	CHECK(cursor.GetIndex() == 2);
	cursor.Update(Keys(false, true), 0.016f);
	CHECK(cursor.GetIndex() == 0); // 下の端を越えたら、上の端へ
	cursor.Update(Keys(true, false), 0.016f);
	CHECK(cursor.GetIndex() == 2); // 上の端を越えたら、下の端へ
	CHECK(!cursor.Update(Keys(true, true), 0.016f)); // 同時に押したら、動かない
	CHECK(cursor.GetIndex() == 2);
}

TEST_CASE(MenuCursor_StickMovesOnceWhenTilted) {
	MenuCursor cursor(3);
	CHECK(cursor.Update(Stick(-0.9f), 0.016f)); // 下へ倒した瞬間に、1つ
	CHECK(cursor.GetIndex() == 1);
	CHECK(!cursor.Update(Stick(-0.9f), 0.016f)); // 倒したままでも、すぐには動かない
	cursor.Update(Stick(0.0f), 0.016f);          // 戻す
	CHECK(cursor.Update(Stick(-0.9f), 0.016f));  // もう一度倒すと、また1つ
	CHECK(cursor.GetIndex() == 2);
	CHECK(cursor.Update(Stick(0.0f), 0.016f) == false);
	CHECK(cursor.Update(Stick(0.8f), 0.016f));   // 上へ
	CHECK(cursor.GetIndex() == 1);
}

TEST_CASE(MenuCursor_SmallTiltIsIgnored) {
	MenuCursor cursor(3);
	for (int i = 0; i < 100; ++i) {
		cursor.Update(Stick(-0.45f), 0.016f); // 倒したとみなす傾きに、届かない
	}
	CHECK(cursor.GetIndex() == 0);
}

TEST_CASE(MenuCursor_HysteresisAvoidsJitter) {
	MenuCursor cursor(5);
	cursor.Update(Stick(-0.6f), 0.016f);
	CHECK(cursor.GetIndex() == 1);
	// 倒したとみなす傾きの前後で揺れても、戻したとみなす傾きまで戻らない限り、何度も動かない
	for (int i = 0; i < 10; ++i) {
		cursor.Update(Stick(i % 2 == 0 ? -0.45f : -0.55f), 0.016f);
	}
	CHECK(cursor.GetIndex() == 1);
}

TEST_CASE(MenuCursor_HoldingStickRepeats) {
	MenuCursor cursor(10);
	cursor.Update(Stick(-1.0f), 0.0f); // 倒した瞬間に1つ
	CHECK(cursor.GetIndex() == 1);
	// 待ち時間（0.4秒）の手前では、動かない
	float t = 0.0f;
	while (t + 0.01f < MenuCursor::kRepeatDelay) {
		cursor.Update(Stick(-1.0f), 0.01f);
		t += 0.01f;
	}
	CHECK(cursor.GetIndex() == 1);
	// 待ち時間を越えたら、一定の間隔で動き続ける（0.4秒 + 0.15秒 × 2 = 0.7秒で、あと3つ）
	cursor.Update(Stick(-1.0f), 0.7f - t + 0.001f);
	CHECK(cursor.GetIndex() == 4);
}

TEST_CASE(MenuCursor_FlippingStickMovesImmediately) {
	MenuCursor cursor(5);
	cursor.Reset(2);
	cursor.Update(Stick(-1.0f), 0.016f);
	CHECK(cursor.GetIndex() == 3);
	cursor.Update(Stick(1.0f), 0.016f); // 戻さずに、反対へ倒した
	CHECK(cursor.GetIndex() == 2);
}

TEST_CASE(MenuCursor_ResetClearsStickAndClampsIndex) {
	MenuCursor cursor(3);
	cursor.Update(Stick(-1.0f), 0.016f);
	cursor.Reset();
	CHECK(cursor.GetIndex() == 0);
	CHECK(cursor.Update(Stick(-1.0f), 0.016f)); // 倒したままメニューを開き直しても、最初の1つは動く
	cursor.Reset(99);
	CHECK(cursor.GetIndex() == 0); // 範囲外は、先頭
	MenuCursor empty(0);
	CHECK(empty.GetItemCount() == 1); // 0個は、1個として扱う（割り算で壊れない）
	empty.Update(Keys(false, true), 0.016f);
	CHECK(empty.GetIndex() == 0);
}
