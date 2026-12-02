#include "Json.h"
#include <charconv>
#include <cmath>
#include <cstdint>
#include <system_error>

namespace Engine {

namespace {

const JsonValue kNullValue;

/// <summary>
/// JSON の文字列を、先頭から1文字ずつ読む（再帰下降）
/// </summary>
class JsonParser {
public:
	explicit JsonParser(std::string_view text) : text_(text) {}

	JsonParseResult Run() {
		JsonParseResult result;
		JsonValue value;
		SkipWhitespace();
		if (ParseValue(value, 0)) {
			SkipWhitespace();
			if (pos_ < text_.size()) {
				Fail("unexpected characters after the value");
			} else {
				result.ok = true;
				result.value = std::move(value);
				return result;
			}
		}
		result.error = error_;
		return result;
	}

private:
	static constexpr int kMaxDepth = 256; // 入れ子の深さの上限（壊れたファイルで、再帰が深くなりすぎないように）

	[[nodiscard]] char Peek() const { return pos_ < text_.size() ? text_[pos_] : '\0'; }
	[[nodiscard]] static bool IsDigit(char c) { return c >= '0' && c <= '9'; }

	// 失敗した位置（行と列。1から数える）を添えて、理由を覚える。最初の失敗だけを残す
	bool Fail(const char* message) {
		if (error_.empty()) {
			int line = 1;
			int column = 1;
			for (size_t i = 0; i < pos_ && i < text_.size(); ++i) {
				if (text_[i] == '\n') {
					++line;
					column = 1;
				} else {
					++column;
				}
			}
			error_ = "line " + std::to_string(line) + ", column " + std::to_string(column) + ": " + message;
		}
		return false;
	}

	void SkipWhitespace() {
		while (pos_ < text_.size()) {
			const char c = text_[pos_];
			if (c != ' ' && c != '\t' && c != '\n' && c != '\r') {
				break;
			}
			++pos_;
		}
	}

	bool ParseValue(JsonValue& out, int depth) {
		if (depth > kMaxDepth) {
			return Fail("nesting is too deep");
		}
		switch (Peek()) {
		case '{': return ParseObject(out, depth);
		case '[': return ParseArray(out, depth);
		case '"': {
			std::string text;
			if (!ParseString(text)) {
				return false;
			}
			out = JsonValue(std::move(text));
			return true;
		}
		case 't': return ParseLiteral("true", JsonValue(true), out);
		case 'f': return ParseLiteral("false", JsonValue(false), out);
		case 'n': return ParseLiteral("null", JsonValue(), out);
		case '\0':
			if (pos_ >= text_.size()) {
				return Fail("unexpected end of text");
			}
			return Fail("invalid value");
		default: return ParseNumber(out);
		}
	}

	bool ParseLiteral(std::string_view word, JsonValue value, JsonValue& out) {
		if (text_.substr(pos_, word.size()) != word) {
			return Fail("invalid value");
		}
		pos_ += word.size();
		out = std::move(value);
		return true;
	}

	// 数値の形: -? (0 | [1-9][0-9]*) (. [0-9]+)? ([eE] [+-]? [0-9]+)?
	bool ParseNumber(JsonValue& out) {
		const size_t start = pos_;
		if (Peek() == '-') {
			++pos_;
		}
		if (Peek() == '0') {
			++pos_;
		} else if (IsDigit(Peek())) {
			while (IsDigit(Peek())) {
				++pos_;
			}
		} else {
			return Fail("invalid value");
		}
		if (Peek() == '.') {
			++pos_;
			if (!IsDigit(Peek())) {
				return Fail("expected digits after '.'");
			}
			while (IsDigit(Peek())) {
				++pos_;
			}
		}
		if (Peek() == 'e' || Peek() == 'E') {
			++pos_;
			if (Peek() == '+' || Peek() == '-') {
				++pos_;
			}
			if (!IsDigit(Peek())) {
				return Fail("expected digits in the exponent");
			}
			while (IsDigit(Peek())) {
				++pos_;
			}
		}

		const char* first = text_.data() + start;
		const char* last = text_.data() + pos_;
		double value = 0.0;
		const auto [ptr, ec] = std::from_chars(first, last, value);
		if (ec == std::errc::result_out_of_range) {
			return Fail("number is out of range");
		}
		if (ec != std::errc() || ptr != last) {
			return Fail("invalid number");
		}
		out = JsonValue(value);
		return true;
	}

	bool ParseHex4(uint32_t& out) {
		if (pos_ + 4 > text_.size()) {
			return Fail("expected 4 hex digits after \\u");
		}
		out = 0;
		for (int i = 0; i < 4; ++i) {
			const char c = text_[pos_++];
			uint32_t digit = 0;
			if (c >= '0' && c <= '9') {
				digit = static_cast<uint32_t>(c - '0');
			} else if (c >= 'a' && c <= 'f') {
				digit = static_cast<uint32_t>(c - 'a' + 10);
			} else if (c >= 'A' && c <= 'F') {
				digit = static_cast<uint32_t>(c - 'A' + 10);
			} else {
				return Fail("expected 4 hex digits after \\u");
			}
			out = out * 16 + digit;
		}
		return true;
	}

	static void AppendUtf8(std::string& out, uint32_t code) {
		if (code < 0x80) {
			out.push_back(static_cast<char>(code));
		} else if (code < 0x800) {
			out.push_back(static_cast<char>(0xC0 | (code >> 6)));
			out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
		} else if (code < 0x10000) {
			out.push_back(static_cast<char>(0xE0 | (code >> 12)));
			out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
			out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
		} else {
			out.push_back(static_cast<char>(0xF0 | (code >> 18)));
			out.push_back(static_cast<char>(0x80 | ((code >> 12) & 0x3F)));
			out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
			out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
		}
	}

	bool ParseString(std::string& out) {
		++pos_; // 始まりの "
		while (true) {
			if (pos_ >= text_.size()) {
				return Fail("unterminated string");
			}
			const char c = text_[pos_++];
			if (c == '"') {
				return true;
			}
			if (static_cast<unsigned char>(c) < 0x20) {
				return Fail("control character in a string");
			}
			if (c != '\\') {
				out.push_back(c); // UTF-8 の多バイト文字も、そのまま写す
				continue;
			}
			if (pos_ >= text_.size()) {
				return Fail("unterminated string");
			}
			const char escape = text_[pos_++];
			switch (escape) {
			case '"': out.push_back('"'); break;
			case '\\': out.push_back('\\'); break;
			case '/': out.push_back('/'); break;
			case 'b': out.push_back('\b'); break;
			case 'f': out.push_back('\f'); break;
			case 'n': out.push_back('\n'); break;
			case 'r': out.push_back('\r'); break;
			case 't': out.push_back('\t'); break;
			case 'u': {
				uint32_t code = 0;
				if (!ParseHex4(code)) {
					return false;
				}
				if (code >= 0xD800 && code <= 0xDBFF) {
					// サロゲートペア（BMPの外の文字）: 続けて、下位の \uXXXX が必要
					if (pos_ + 1 >= text_.size() || text_[pos_] != '\\' || text_[pos_ + 1] != 'u') {
						return Fail("invalid surrogate pair");
					}
					pos_ += 2;
					uint32_t low = 0;
					if (!ParseHex4(low)) {
						return false;
					}
					if (low < 0xDC00 || low > 0xDFFF) {
						return Fail("invalid surrogate pair");
					}
					code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
				} else if (code >= 0xDC00 && code <= 0xDFFF) {
					return Fail("invalid surrogate pair");
				}
				AppendUtf8(out, code);
				break;
			}
			default:
				return Fail("invalid escape sequence");
			}
		}
	}

	bool ParseArray(JsonValue& out, int depth) {
		++pos_; // [
		out = JsonValue::MakeArray();
		SkipWhitespace();
		if (Peek() == ']') {
			++pos_;
			return true;
		}
		while (true) {
			SkipWhitespace();
			JsonValue element;
			if (!ParseValue(element, depth + 1)) {
				return false;
			}
			out.PushBack(std::move(element));
			SkipWhitespace();
			if (Peek() == ',') {
				++pos_;
				continue;
			}
			if (Peek() == ']') {
				++pos_;
				return true;
			}
			return Fail("expected ',' or ']'");
		}
	}

	bool ParseObject(JsonValue& out, int depth) {
		++pos_; // {
		out = JsonValue::MakeObject();
		SkipWhitespace();
		if (Peek() == '}') {
			++pos_;
			return true;
		}
		while (true) {
			SkipWhitespace();
			if (Peek() != '"') {
				return Fail("expected a member name in double quotes");
			}
			std::string key;
			if (!ParseString(key)) {
				return false;
			}
			SkipWhitespace();
			if (Peek() != ':') {
				return Fail("expected ':'");
			}
			++pos_;
			SkipWhitespace();
			JsonValue value;
			if (!ParseValue(value, depth + 1)) {
				return false;
			}
			out.Set(key, std::move(value)); // 同じ名前が2回あれば、後のほうを使う
			SkipWhitespace();
			if (Peek() == ',') {
				++pos_;
				continue;
			}
			if (Peek() == '}') {
				++pos_;
				return true;
			}
			return Fail("expected ',' or '}'");
		}
	}

private:
	std::string_view text_;
	size_t pos_ = 0;
	std::string error_;
};

void AppendNumber(std::string& out, double value) {
	if (!std::isfinite(value)) {
		out += "null"; // JSON には NaN・無限大がない
		return;
	}
	char buffer[64];
	const auto [ptr, ec] = std::to_chars(buffer, buffer + sizeof(buffer), value); // 元の値に戻せる、最も短い形
	if (ec != std::errc()) {
		out += "null";
		return;
	}
	out.append(buffer, ptr);
}

void AppendString(std::string& out, const std::string& text) {
	static constexpr char kHex[] = "0123456789abcdef";
	out.push_back('"');
	for (const char c : text) {
		switch (c) {
		case '"': out += "\\\""; break;
		case '\\': out += "\\\\"; break;
		case '\b': out += "\\b"; break;
		case '\f': out += "\\f"; break;
		case '\n': out += "\\n"; break;
		case '\r': out += "\\r"; break;
		case '\t': out += "\\t"; break;
		default:
			if (static_cast<unsigned char>(c) < 0x20) {
				const unsigned char u = static_cast<unsigned char>(c);
				out += "\\u00";
				out.push_back(kHex[u >> 4]);
				out.push_back(kHex[u & 0x0F]);
			} else {
				out.push_back(c);
			}
			break;
		}
	}
	out.push_back('"');
}

void AppendNewline(std::string& out, int indent, int depth) {
	if (indent <= 0) {
		return;
	}
	out.push_back('\n');
	out.append(static_cast<size_t>(indent) * static_cast<size_t>(depth), ' ');
}

void AppendValue(std::string& out, const JsonValue& value, int indent, int depth) {
	switch (value.GetType()) {
	case JsonValue::Type::kNull:
		out += "null";
		break;
	case JsonValue::Type::kBool:
		out += value.AsBool() ? "true" : "false";
		break;
	case JsonValue::Type::kNumber:
		AppendNumber(out, value.AsNumber());
		break;
	case JsonValue::Type::kString:
		AppendString(out, value.AsString());
		break;
	case JsonValue::Type::kArray:
		out.push_back('[');
		for (size_t i = 0; i < value.Size(); ++i) {
			if (i > 0) {
				out.push_back(',');
			}
			AppendNewline(out, indent, depth + 1);
			AppendValue(out, value.At(i), indent, depth + 1);
		}
		if (value.Size() > 0) {
			AppendNewline(out, indent, depth);
		}
		out.push_back(']');
		break;
	case JsonValue::Type::kObject:
		out.push_back('{');
		for (size_t i = 0; i < value.Size(); ++i) {
			if (i > 0) {
				out.push_back(',');
			}
			AppendNewline(out, indent, depth + 1);
			AppendString(out, value.KeyAt(i));
			out += indent > 0 ? ": " : ":";
			AppendValue(out, value.ValueAt(i), indent, depth + 1);
		}
		if (value.Size() > 0) {
			AppendNewline(out, indent, depth);
		}
		out.push_back('}');
		break;
	}
}

} // namespace

JsonValue JsonValue::MakeArray() {
	JsonValue value;
	value.type_ = Type::kArray;
	return value;
}

JsonValue JsonValue::MakeObject() {
	JsonValue value;
	value.type_ = Type::kObject;
	return value;
}

size_t JsonValue::Size() const {
	return (IsArray() || IsObject()) ? values_.size() : 0;
}

const JsonValue& JsonValue::At(size_t index) const {
	return (IsArray() && index < values_.size()) ? values_[index] : kNullValue;
}

void JsonValue::PushBack(JsonValue value) {
	if (!IsArray()) {
		*this = MakeArray();
	}
	values_.push_back(std::move(value));
}

const JsonValue* JsonValue::Find(std::string_view key) const {
	if (!IsObject()) {
		return nullptr;
	}
	for (size_t i = 0; i < keys_.size(); ++i) {
		if (keys_[i] == key) {
			return &values_[i];
		}
	}
	return nullptr;
}

void JsonValue::Set(const std::string& key, JsonValue value) {
	if (!IsObject()) {
		*this = MakeObject();
	}
	for (size_t i = 0; i < keys_.size(); ++i) {
		if (keys_[i] == key) {
			values_[i] = std::move(value);
			return;
		}
	}
	keys_.push_back(key);
	values_.push_back(std::move(value));
}

JsonParseResult ParseJson(std::string_view text) {
	// UTF-8 の BOM が付いていれば、読み飛ばす（メモ帳などで保存し直したファイルも読めるように）
	if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) {
		text.remove_prefix(3);
	}
	return JsonParser(text).Run();
}

std::string WriteJson(const JsonValue& value, int indent) {
	std::string out;
	AppendValue(out, value, indent, 0);
	return out;
}

} // namespace Engine
