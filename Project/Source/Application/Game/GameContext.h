#pragma once

namespace Shooter {

class GameAudio;
class GameParamsStore;
class GameSession;

/// <summary>
/// シーンをまたいで使う、ゲーム全体のもの（効果音・BGM、調整値、プレイの記録）への参照。
/// 実体は Game（アプリ）が持ち、シーンを作るときに、これを渡す
/// </summary>
struct GameContext {
	GameAudio* audio = nullptr;        //!< 効果音・BGM
	GameParamsStore* params = nullptr; //!< 調整値（調整の画面で書き換えると、すぐに効く）
	GameSession* session = nullptr;    //!< 直近の結果とベスト
};

} // namespace Shooter
