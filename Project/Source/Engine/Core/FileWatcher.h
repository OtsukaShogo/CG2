#pragma once
#include <filesystem>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace Engine {

/// <summary>
/// ファイルが書き換わったのを見張る（ホットリロード用）。一定の間隔で、更新日時を調べる。
/// 書き換わったファイルは、更新日時が1回分変わらなくなってから（書き込みが終わってから）知らせる。
/// 新しく増えたファイルは、知らせない（覚えるだけ）。
/// 使い方: Watch(フォルダ, 拡張子, 呼ばれる関数) で見張り、毎フレーム Update を呼ぶ（Framework が呼ぶ）
/// </summary>
class FileWatcher {
public:
	/// <summary>
	/// 書き換わったときに呼ばれる関数（引数は、"/" 区切りのパス）
	/// </summary>
	using Callback = std::function<void(const std::string& path)>;

	static constexpr float kPollInterval = 0.5f; //!< 調べる間隔（秒）

	/// <summary>
	/// フォルダの中（下のフォルダも含む）の、指定した拡張子のファイルを見張る
	/// </summary>
	/// <param name="directory">見張るフォルダ</param>
	/// <param name="extensions">拡張子（".png" など。小文字。空なら、すべて）</param>
	/// <param name="callback">書き換わったときに呼ばれる関数</param>
	void WatchDirectory(const std::string& directory, std::vector<std::string> extensions, Callback callback);

	/// <summary>
	/// ファイル1つを見張る
	/// </summary>
	void WatchFile(const std::string& path, Callback callback);

	/// <summary>
	/// 時間を進め、間隔ごとにファイルを調べる（書き換わったものがあれば、ここで関数を呼ぶ）
	/// </summary>
	void Update(float deltaTime);

	void SetEnabled(bool enabled) { enabled_ = enabled; }
	[[nodiscard]] bool IsEnabled() const { return enabled_; }

private:
	struct Watch {
		std::string directory; // フォルダを見張るとき
		std::string file;      // ファイル1つを見張るとき
		std::vector<std::string> extensions;
		Callback callback;
		std::unordered_map<std::string, std::filesystem::file_time_type> times;   // 知らせ済みの更新日時
		std::unordered_map<std::string, std::filesystem::file_time_type> pending; // 変わったのを見つけた更新日時（次に同じなら知らせる）
		bool initialized = false;
	};

	void Poll(Watch& watch);
	void Check(Watch& watch, const std::filesystem::path& path, std::vector<std::string>& changed);

	std::vector<Watch> watches_;
	float timer_ = 0.0f;
	bool enabled_ = true;
};

} // namespace Engine
