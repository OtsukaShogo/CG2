#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include "../../Engine/Collision/Collision3D.h"
#include "../../Engine/Math/Vector2.h"
#include "../../Engine/Math/Vector3.h"

// 射撃まわりの計算（D3D12に依存しない、単体テストできる部分）。
namespace Shooter {

/// <summary>
/// 照準を決めている入力装置
/// </summary>
enum class AimSource {
	kMouse,
	kGamepad,
};

/// <summary>
/// 発射位置から照準の点へ向かう、水平な向き（XZ平面、長さ1、yは0）を求める。
/// 照準の点が発射位置に近すぎて向きが不安定な場合（カーソルが自機の真上など）は、fallback を返す
/// </summary>
/// <param name="minDistance">この距離（水平方向）より近い場合は、fallback を返す</param>
[[nodiscard]] Engine::Vector3 AimDirectionFromPoint(const Engine::Vector3& from, const Engine::Vector3& aimPoint, const Engine::Vector3& fallback, float minDistance = 0.3f);

/// <summary>
/// スティックが、狙う入力として傾けられているか（長さが threshold を超えているか）
/// </summary>
[[nodiscard]] bool IsStickActive(const Engine::Vector2& stick, float threshold);

/// <summary>
/// 照準の入力装置を選ぶ。直近で操作された装置に切り替える。
/// マウスとスティックのどちらも操作されていない場合、または、同時に操作された場合は、今のままにする
/// </summary>
[[nodiscard]] AimSource ChooseAimSource(AimSource current, bool mouseActive, bool stickActive);

/// <summary>
/// 連射の間隔を管理し、このフレームで何発撃つかを返す。
/// 間隔が短いときや、フレームが遅れたときも、平均の連射速度が保たれる（フレームをまたいで、余りを持ち越す）。
/// 押していない間は、待ち時間が0に戻るので、押した瞬間に、すぐ1発目が出る
/// </summary>
/// <param name="cooldown">次に撃てるまでの残り時間（呼び出しをまたいで保持する。最初は0）</param>
/// <param name="wantsToFire">発射ボタンが押されているか</param>
/// <param name="interval">連射の間隔（秒）</param>
/// <param name="maxShots">1フレームに撃てる最大数（処理落ちのあとに、弾が一度に大量に出るのを防ぐ）</param>
[[nodiscard]] int ConsumeShots(float& cooldown, float deltaTime, bool wantsToFire, float interval, int maxShots = 4);

/// <summary>
/// 2点の間に、点線の点を等間隔に並べる（from から to へ。to の手前で止める）。
/// phase だけ from からずらして始めるので、phase を時間で増やすと、点が to の方へ流れて見える
/// </summary>
/// <param name="spacing">点の間隔（0 以下なら、点を置かない）</param>
/// <param name="phase">最初の点の、from からのずれ（spacing で割った余りを使う）</param>
/// <param name="outPoints">点の位置を書き込む先（maxPoints 個まで）</param>
/// <returns>置いた点の数</returns>
int LayoutDottedLine(const Engine::Vector3& from, const Engine::Vector3& to, float spacing, float phase, Engine::Vector3* outPoints, int maxPoints);

/// <summary>
/// 弾の状態（位置・速度・残りの寿命）
/// </summary>
struct BulletState {
	Engine::Vector3 position = { 0.0f, 0.0f, 0.0f };
	Engine::Vector3 velocity = { 0.0f, 0.0f, 0.0f };
	float lifeRemaining = 0.0f;
	int bounces = 0; //!< 壁で跳ね返った回数（跳弾の段階。0 は、まだ跳ね返っていない）
};

/// <summary>
/// 弾を1フレーム進めた結果
/// </summary>
struct BulletStepResult {
	bool alive = true;      //!< まだ飛び続けるか（寿命切れ・壁に当たった場合は false）
	bool hitWall = false;
	Engine::Vector3 hitPoint = { 0.0f, 0.0f, 0.0f };  //!< 壁に当たった位置
	Engine::Vector3 hitNormal = { 0.0f, 0.0f, 0.0f }; //!< 当たった壁の面の向き
};

/// <summary>
/// 弾を1フレーム進める。前の位置から次の位置までを線分として、壁（半径ぶん太らせた箱）との交差を調べるので、
/// 速い弾が、1フレームで壁をすり抜けない。壁に当たったら、当たった位置で止まる
/// </summary>
/// <param name="walls">壁の判定</param>
/// <param name="radius">弾の半径</param>
BulletStepResult AdvanceBullet(BulletState& bullet, float deltaTime, const Engine::AABB* walls, size_t wallCount, float radius);

// ---- 跳弾 ----

/// <summary>
/// 跳弾の決まり（跳ね返れる回数と、跳ね返るたびに、どれだけ強く・大きくなるか）
/// </summary>
struct RicochetParams {
	int maxBounces = 2;           //!< 跳ね返れる回数。使い切った弾は、次に壁へ当たったときに消える
	float lifetime = 1.5f;        //!< 寿命。跳ね返るたびに、この長さに戻る（跳ね返った直後に、消えないように）
	float baseRadius = 0.15f;     //!< 跳ね返る前の半径
	float radiusPerBounce = 0.1f; //!< 跳ね返るたびに増える半径
	int baseDamage = 1;           //!< 跳ね返る前の威力
	int damagePerBounce = 1;      //!< 跳ね返るたびに増える威力
	int pierceAfterBounces = 1;   //!< この回数以上跳ね返った弾は、敵を貫通する（maxBounces より大きければ、貫通しない）
	float speedPerBounce = 0.0f;  //!< 跳ね返るたびに増える速さ（0 なら、速さは変わらない）
};

/// <summary>
/// 跳ね返った回数に応じた、弾の半径（当たり判定と見た目の両方に使う）
/// </summary>
[[nodiscard]] float BulletRadiusAt(const RicochetParams& params, int bounces);

/// <summary>
/// 跳ね返った回数に応じた、弾の威力
/// </summary>
[[nodiscard]] int BulletDamageAt(const RicochetParams& params, int bounces);

/// <summary>
/// その回数跳ね返った弾が、敵を貫通するか（貫通しない弾は、最初に当たった敵で消える）
/// </summary>
[[nodiscard]] bool BulletPiercesAt(const RicochetParams& params, int bounces);

/// <summary>
/// 呼び戻した弾を、1フレーム進めた結果
/// </summary>
struct RecallStepResult {
	Engine::Vector3 start = { 0.0f, 0.0f, 0.0f }; //!< このフレームに進んだ道のりの始まり（敵との当たりに使う）
	Engine::Vector3 end = { 0.0f, 0.0f, 0.0f };   //!< 道のりの終わり
	bool caught = false;                          //!< 自機に届いた（受け止めた）
};

/// <summary>
/// 呼び戻した弾を、目標（自機）へ向けて、まっすぐ進める。壁は通り抜ける（どこにいても、必ず戻ってくる）。
/// 毎フレーム、目標の今の位置へ向き直すので、自機が動いても追いかける。
/// 目標から catchRadius の距離まで届いたら、受け止めたことにして、その位置で止まる
/// </summary>
/// <param name="target">戻る先（自機の、弾の高さの位置）</param>
/// <param name="speed">戻る速さ</param>
/// <param name="catchRadius">この距離まで近づいたら、受け止める</param>
RecallStepResult AdvanceRecalledBullet(BulletState& bullet, float deltaTime, const Engine::Vector3& target, float speed, float catchRadius);

/// <summary>
/// 貫通する弾が、すでに当たった敵の覚え（同じ敵を、通り抜ける間に、毎フレーム当て続けないように）。
/// 弾が跳ね返ったら、忘れる（跳ね返って戻ってきた弾は、同じ敵に、もう一度当たる）。
/// 覚えられる数を超えたら、古いものから忘れる
/// </summary>
class PierceMemory {
public:
	static constexpr int kCapacity = 32;

	[[nodiscard]] bool Contains(uint32_t id) const;
	void Add(uint32_t id);
	void Clear() { count_ = 0; next_ = 0; }
	[[nodiscard]] int GetCount() const { return count_; }

private:
	std::array<uint32_t, kCapacity> ids_ = {};
	int count_ = 0; // 覚えている数（最大 kCapacity）
	int next_ = 0;  // 次に書き込む場所（満杯なら、最も古いもの）
};

/// <summary>
/// 弾が飛んだ区間の、終わり方
/// </summary>
enum class BulletLegEnd {
	kFlying,      //!< 壁に当たらず、このフレームの移動を終えた
	kBounced,     //!< 壁に当たって、跳ね返った（終点で跳ね返り、次の区間へ続く）
	kWallStopped, //!< 壁に当たって、止まった（跳ね返りを使い切った。弾は、その場で回収待ちになる）
};

/// <summary>
/// 弾が1フレームのうちに飛んだ、まっすぐな区間1つ。跳ね返るたびに、区間が分かれる
/// </summary>
struct BulletLeg {
	Engine::Vector3 start = { 0.0f, 0.0f, 0.0f };
	Engine::Vector3 end = { 0.0f, 0.0f, 0.0f };       //!< 壁に当たった場合は、当たった位置
	Engine::Vector3 wallNormal = { 0.0f, 0.0f, 0.0f }; //!< 当たった壁の面の向き（壁に当たっていなければ 0）
	int bounces = 0;                                    //!< この区間を飛んでいる間の、跳ね返った回数（半径・威力の段階）
	BulletLegEnd endType = BulletLegEnd::kFlying;
};

/// <summary>
/// 跳弾を1フレーム進めた結果。敵との当たりは、区間ごとに、前から順に調べる
/// </summary>
struct RicochetStepResult {
	static constexpr int kMaxLegs = 4; //!< 1フレームで調べる区間の最大数（角で続けて跳ね返っても、足りる数）

	std::array<BulletLeg, kMaxLegs> legs = {};
	int legCount = 0;
	bool alive = true; //!< まだ飛び続けるか（寿命切れ・跳ね返りを使い切って壁に当たった場合は false。弾は、その場で止まる）
};

/// <summary>
/// 跳ね返る弾を、1フレーム進める。壁に当たったとき、跳ね返れる回数が残っていれば、
/// 面の向きで反射し、残りの移動時間で、そのフレームのうちに進み続ける（跳ね返りで、遅れて見えない）。
/// 跳ね返るたびに、回数が増え（半径・威力が上がる）、速さが speedPerBounce だけ増え、寿命が元に戻る。
/// 跳ね返ったあとの残りの時間は、増えた速さで進む。
/// 大きくなった弾が壁にめり込まないよう、跳ね返った位置から、めり込んだ壁の外へ押し出す（角では、隣の壁で続けて跳ね返る）。
/// 水平でない面（壁の上面など）や、最初から壁にめり込んでいる場合は、跳ね返らずに止まる
/// </summary>
RicochetStepResult AdvanceRicochetBullet(BulletState& bullet, float deltaTime, const Engine::AABB* walls, size_t wallCount, const RicochetParams& params);

/// <summary>
/// 弾を撃つ位置を、壁の外に収める。撃つ側の中心（origin）から、撃つ位置（muzzle）までの間に壁があれば、
/// 弾の大きさぶん、壁の手前を、撃つ位置にする（壁に接して撃っても、弾が壁にめり込んで止まらず、
/// 次の移動で、壁の面に当たって跳ね返る）。壁がなければ、muzzle のまま
/// </summary>
/// <param name="origin">撃つ側の中心（弾の高さ。壁の外にあること）</param>
/// <param name="muzzle">本来の撃つ位置</param>
/// <param name="radius">弾の半径</param>
[[nodiscard]] Engine::Vector3 ResolveMuzzlePosition(const Engine::Vector3& origin, const Engine::Vector3& muzzle, float radius,
	const Engine::AABB* walls, size_t wallCount);

} // namespace Shooter
