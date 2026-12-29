#include <Windows.h>

#include "Game.h"

/// <summary>
/// アプリケーションのエントリーポイント。初期化・メインループ・終了処理は Framework::Run() が行う
/// </summary>
int WINAPI WinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE, _In_ LPSTR, _In_ int) {
	Game game;
	game.Run();

	return 0;
}
