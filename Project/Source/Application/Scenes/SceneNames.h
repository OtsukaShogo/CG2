#pragma once

/// <summary>
/// シーンの名前。登録（Game::OnInitialize）と切り替え（ChangeScene）で、同じものを使う（打ち間違いを、コンパイルで見つけるため）。
/// エディタで保存するファイル（配置・上書き）の名前にもなるので、後から文字を変えない
/// </summary>
namespace SceneNames {

inline constexpr const char* kTitle = "Title";          //!< タイトル
inline constexpr const char* kTutorial = "Tutorial";    //!< チュートリアル（GameScene）
inline constexpr const char* kGame = "Game";            //!< ゲーム本体（GameScene）
inline constexpr const char* kGameOver = "GameOver";    //!< 倒れたときの結果（GameOverScene）
inline constexpr const char* kClear = "Clear";          //!< クリアしたときの結果（GameOverScene）
inline constexpr const char* kDemo = "Demo";            //!< エンジンの動作確認用

} // namespace SceneNames
