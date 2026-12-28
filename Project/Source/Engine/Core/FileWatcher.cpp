#include "FileWatcher.h"

#include <algorithm>
#include <cctype>
#include <system_error>

namespace Engine {

namespace {

std::string ToUtf8(const std::filesystem::path& path) {
	const std::u8string text = path.generic_u8string();
	return std::string(text.begin(), text.end());
}

std::filesystem::path FromUtf8(const std::string& text) {
	return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

std::string LowerExtension(const std::filesystem::path& path) {
	std::string extension = ToUtf8(path.extension());
	for (char& c : extension) {
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	return extension;
}

} // namespace

void FileWatcher::WatchDirectory(const std::string& directory, std::vector<std::string> extensions, Callback callback) {
	Watch watch;
	watch.directory = directory;
	watch.extensions = std::move(extensions);
	watch.callback = std::move(callback);
	watches_.push_back(std::move(watch));
	Poll(watches_.back()); // 今の更新日時を覚える
}

void FileWatcher::WatchFile(const std::string& path, Callback callback) {
	Watch watch;
	watch.file = path;
	watch.callback = std::move(callback);
	watches_.push_back(std::move(watch));
	Poll(watches_.back());
}

void FileWatcher::Update(float deltaTime) {
	if (!enabled_) {
		return;
	}
	timer_ += deltaTime;
	if (timer_ < kPollInterval) {
		return;
	}
	timer_ = 0.0f;
	// 関数の中で、さらに見張りを足しても大丈夫なように、番号で回す
	for (size_t i = 0; i < watches_.size(); ++i) {
		Poll(watches_[i]);
	}
}

void FileWatcher::Check(Watch& watch, const std::filesystem::path& path, std::vector<std::string>& changed) {
	std::error_code ec;
	const std::filesystem::file_time_type time = std::filesystem::last_write_time(path, ec);
	if (ec) {
		return;
	}
	const std::string key = ToUtf8(path);
	auto known = watch.times.find(key);
	if (!watch.initialized || known == watch.times.end()) {
		watch.times[key] = time; // 初めて見たファイル（増えたファイル）: 覚えるだけ
		return;
	}
	if (known->second == time) {
		watch.pending.erase(key);
		return;
	}
	// 更新日時が変わった: 次に調べたときも同じなら（書き込みが終わっていれば）知らせる
	auto pending = watch.pending.find(key);
	if (pending != watch.pending.end() && pending->second == time) {
		known->second = time;
		watch.pending.erase(pending);
		changed.push_back(key);
	} else {
		watch.pending[key] = time;
	}
}

void FileWatcher::Poll(Watch& watch) {
	std::vector<std::string> changed;
	std::error_code ec;
	if (!watch.file.empty()) {
		Check(watch, FromUtf8(watch.file), changed);
	} else {
		const std::filesystem::path root = FromUtf8(watch.directory);
		if (std::filesystem::is_directory(root, ec)) {
			for (auto it = std::filesystem::recursive_directory_iterator(root, std::filesystem::directory_options::skip_permission_denied, ec);
				!ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
				if (!it->is_regular_file(ec)) {
					continue;
				}
				if (!watch.extensions.empty() &&
					std::find(watch.extensions.begin(), watch.extensions.end(), LowerExtension(it->path())) == watch.extensions.end()) {
					continue;
				}
				Check(watch, it->path(), changed);
			}
		}
	}
	watch.initialized = true;
	const Callback callback = watch.callback; // 関数の中で watches_ が増えても、使えるように写しておく
	for (const std::string& path : changed) {
		if (callback) {
			callback(path);
		}
	}
}

} // namespace Engine
