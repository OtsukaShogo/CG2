#include<Windows.h>
#include<dbghelp.h>
#pragma comment(lib, "Dbghelp.lib")
#include<fstream>
#include<chrono>
#include<format>
#include<filesystem>
#include<mutex>
#include<vector>
#include<strsafe.h>

#include "DebugUtil.h"
#include "UniqueResource.h"

namespace Engine {

std::ofstream DebugUtil::logStream_;

namespace {

// ログを受け取る関数と、それを設定する前のログ（どのスレッドからでも Log できるよう、ロックして使う）
std::mutex gLogMutex;
DebugUtil::LogListener gLogListener;
std::vector<std::string> gBufferedLogs;

} // namespace

// ログメッセージをログファイルとVisual Studioの出力ウィンドウの両方に出力する（受け取る関数があれば、それにも渡す）
void DebugUtil::Log(const std::string& message) {
	std::lock_guard<std::mutex> lock(gLogMutex);
	logStream_ << message << std::endl;
	OutputDebugStringA(message.c_str());
	if (gLogListener) {
		gLogListener(message);
		return;
	}
	// まだ受け取る関数がない: 直近のものだけ残しておく
	if (gBufferedLogs.size() >= kMaxBufferedLogs) {
		gBufferedLogs.erase(gBufferedLogs.begin());
	}
	gBufferedLogs.push_back(message);
}

void DebugUtil::SetLogListener(LogListener listener) {
	std::lock_guard<std::mutex> lock(gLogMutex);
	gLogListener = std::move(listener);
	if (gLogListener) {
		for (const std::string& message : gBufferedLogs) {
			gLogListener(message);
		}
		gBufferedLogs.clear();
	}
}

void DebugUtil::CreateLogFile() {
	//ログのディレクトリを用意
	std::filesystem::create_directory("Logs");

	// 現在時刻を取得 (UTC時刻)
	std::chrono::system_clock::time_point now = std::chrono::system_clock::now();

	// ログファイルの名前にコンマ何秒はいらないので、削って秒にする
	std::chrono::time_point<std::chrono::system_clock, std::chrono::seconds>
		nowSeconds = std::chrono::time_point_cast<std::chrono::seconds>(now);

	// 日本時間 (PCの設定時間) に変換
	std::chrono::zoned_time localTime{ std::chrono::current_zone(), nowSeconds };

	// formatを使って年月日, 時分秒の文字列に変換
	std::string dateString = std::format("{:%Y%m%d_%H%M%S}", localTime);

	// 時刻を使ってファイル名を決定
	std::string logFilePath = std::string("Logs/") + dateString + ".log";

	// ファイルを作って書き込み準備
    logStream_.open(logFilePath);
}

LONG WINAPI DebugUtil::ExportDump(EXCEPTION_POINTERS* exception) {
	// 時刻を取得して、時刻を名前に入れたファイルを作成。Dumpsディレクトリ以下に出力
	SYSTEMTIME time;

	GetLocalTime(&time);

	wchar_t filePath[MAX_PATH] = { 0 };

	CreateDirectory(L"./Dumps", nullptr);

	StringCchPrintfW(
		filePath, 
		MAX_PATH, 
		L"./Dumps/%04d-%02d%02d-%02d%02d.dmp",
		time.wYear, 
		time.wMonth, 
		time.wDay, 
		time.wHour, 
		time.wMinute
	);

	const UniqueHandle dumpFile(CreateFile(
		filePath,
		GENERIC_READ | GENERIC_WRITE,
		FILE_SHARE_WRITE | FILE_SHARE_READ,
		0,
		CREATE_ALWAYS,
		0,
		0
	));

	// processId（このexeのID）とスレッド（例外）の発生したthreadIdを取得
	DWORD processId = GetCurrentProcessId();

	DWORD threadId = GetCurrentThreadId();

	// 設定情報を入力
	MINIDUMP_EXCEPTION_INFORMATION minidumpInformation{ 0 };

	minidumpInformation.ThreadId = threadId;

	minidumpInformation.ExceptionPointers = exception;

	minidumpInformation.ClientPointers = TRUE;

	// ファイルを作れなかった場合（Dumpsフォルダがない等）は、ダンプの出力を諦める
	if (dumpFile.get() == INVALID_HANDLE_VALUE) {
		return EXCEPTION_EXECUTE_HANDLER;
	}

	// Dumpを出力。MiniDumpNormalは最も限の情報を出力するフラグ
	MiniDumpWriteDump(
		GetCurrentProcess(),
		processId,
		dumpFile.get(),
		MiniDumpNormal,
		&minidumpInformation,
		nullptr,
		nullptr
	);

	// ファイルは、関数を抜けるときに自動で閉じる
	return EXCEPTION_EXECUTE_HANDLER;
}

} // namespace Engine