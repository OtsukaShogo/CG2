#pragma once
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace Engine {

/// <summary>
/// JSON の値1つ（null・真偽値・数値・文字列・配列・オブジェクト）。
/// オブジェクトのメンバーは、追加した順に並ぶ（書き出したファイルが、毎回同じ並びになり、差分が見やすい）
/// </summary>
class JsonValue {
public:
	enum class Type {
		kNull,
		kBool,
		kNumber,
		kString,
		kArray,
		kObject,
	};

	JsonValue() = default; // null
	JsonValue(bool value) : type_(Type::kBool), bool_(value) {}
	JsonValue(double value) : type_(Type::kNumber), number_(value) {}
	JsonValue(int value) : type_(Type::kNumber), number_(static_cast<double>(value)) {}
	JsonValue(const char* value) : type_(Type::kString), string_(value) {}
	JsonValue(std::string value) : type_(Type::kString), string_(std::move(value)) {}

	/// <summary>
	/// 空の配列・空のオブジェクトを作る
	/// </summary>
	[[nodiscard]] static JsonValue MakeArray();
	[[nodiscard]] static JsonValue MakeObject();

	[[nodiscard]] Type GetType() const { return type_; }
	[[nodiscard]] bool IsNull() const { return type_ == Type::kNull; }
	[[nodiscard]] bool IsBool() const { return type_ == Type::kBool; }
	[[nodiscard]] bool IsNumber() const { return type_ == Type::kNumber; }
	[[nodiscard]] bool IsString() const { return type_ == Type::kString; }
	[[nodiscard]] bool IsArray() const { return type_ == Type::kArray; }
	[[nodiscard]] bool IsObject() const { return type_ == Type::kObject; }

	/// <summary>
	/// 値を取り出す。型が違う場合は、fallback を返す
	/// </summary>
	[[nodiscard]] bool AsBool(bool fallback = false) const { return IsBool() ? bool_ : fallback; }
	[[nodiscard]] double AsNumber(double fallback = 0.0) const { return IsNumber() ? number_ : fallback; }
	[[nodiscard]] std::string AsString(const std::string& fallback = std::string()) const { return IsString() ? string_ : fallback; }

	// ---- 配列 ----

	/// <summary>
	/// 配列の要素数・オブジェクトのメンバー数（それ以外は 0）
	/// </summary>
	[[nodiscard]] size_t Size() const;

	/// <summary>
	/// 配列の要素（範囲外・配列でない場合は、null を返す）
	/// </summary>
	[[nodiscard]] const JsonValue& At(size_t index) const;

	/// <summary>
	/// 配列の末尾に追加する（配列でない場合は、配列に変えてから追加する）
	/// </summary>
	void PushBack(JsonValue value);

	// ---- オブジェクト ----

	/// <summary>
	/// メンバーを探す。見つからない・オブジェクトでない場合は nullptr
	/// </summary>
	[[nodiscard]] const JsonValue* Find(std::string_view key) const;

	/// <summary>
	/// メンバーを設定する。同じ名前があれば上書き、なければ末尾に追加する（オブジェクトでない場合は、オブジェクトに変えてから）
	/// </summary>
	void Set(const std::string& key, JsonValue value);

	/// <summary>
	/// i番目のメンバーの名前と値（オブジェクトのみ。並びは追加した順）
	/// </summary>
	[[nodiscard]] const std::string& KeyAt(size_t index) const { return keys_[index]; }
	[[nodiscard]] const JsonValue& ValueAt(size_t index) const { return values_[index]; }

private:
	Type type_ = Type::kNull;
	bool bool_ = false;
	double number_ = 0.0;
	std::string string_;
	std::vector<JsonValue> values_;  // 配列の要素、または、オブジェクトのメンバーの値
	std::vector<std::string> keys_;  // オブジェクトのメンバーの名前（values_ と同じ並び）
};

/// <summary>
/// JSON の文字列を読んだ結果
/// </summary>
struct JsonParseResult {
	bool ok = false;
	JsonValue value;      //!< 読めた値（失敗した場合は null）
	std::string error;    //!< 失敗した理由（行と列を含む）
};

/// <summary>
/// JSON の文字列を読む。文字列は UTF-8。読み終わったあとに、空白以外が残っていれば、失敗にする
/// </summary>
[[nodiscard]] JsonParseResult ParseJson(std::string_view text);

/// <summary>
/// JSON の文字列にする。indent が 0 より大きければ、その数の空白で字下げして、改行を入れる（人が読み書きしやすいように）。
/// 数値は、元の値に戻せる最も短い形で書く。有限でない数値（NaN・無限大）は、JSON にないので null にする
/// </summary>
[[nodiscard]] std::string WriteJson(const JsonValue& value, int indent = 2);

} // namespace Engine
