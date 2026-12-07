#include "TestFramework.h"
#include "Source/Engine/Serialization/Json.h"

#include <cmath>
#include <string>

using namespace Engine;

// ---- 読む ----

TEST_CASE(Json_ParsesScalars) {
	CHECK(ParseJson("null").value.IsNull());
	CHECK(ParseJson("true").value.AsBool() == true);
	CHECK(ParseJson("false").value.IsBool());
	CHECK(ParseJson(" false ").value.AsBool(true) == false);
	CHECK_NEAR(ParseJson("42").value.AsNumber(), 42.0, 1e-12);
	CHECK_NEAR(ParseJson("-0.125").value.AsNumber(), -0.125, 1e-12);
	CHECK_NEAR(ParseJson("1.5e3").value.AsNumber(), 1500.0, 1e-9);
	CHECK_NEAR(ParseJson("2E-2").value.AsNumber(), 0.02, 1e-12);
	CHECK(ParseJson("\"hello\"").value.AsString() == "hello");
}

TEST_CASE(Json_ParsesNestedObjectsAndArrays) {
	const JsonParseResult r = ParseJson(R"({ "a": 1, "b": [true, null, "x", {"c": 2.5}], "empty": {}, "none": [] })");
	CHECK(r.ok);
	CHECK(r.value.IsObject());
	CHECK(r.value.Size() == 4);
	CHECK(r.value.KeyAt(0) == "a"); // 書かれた順
	CHECK(r.value.KeyAt(3) == "none");
	const JsonValue* b = r.value.Find("b");
	CHECK(b && b->IsArray() && b->Size() == 4);
	CHECK(b->At(0).AsBool());
	CHECK(b->At(1).IsNull());
	CHECK(b->At(2).AsString() == "x");
	CHECK_NEAR(b->At(3).Find("c")->AsNumber(), 2.5, 1e-12);
	CHECK(b->At(99).IsNull()); // 範囲外は null
	CHECK(r.value.Find("empty")->IsObject() && r.value.Find("empty")->Size() == 0);
	CHECK(r.value.Find("none")->IsArray() && r.value.Find("none")->Size() == 0);
	CHECK(r.value.Find("missing") == nullptr);
}

TEST_CASE(Json_ParsesEscapesAndUnicode) {
	CHECK(ParseJson(R"("a\"b\\c\/d\n\t")").value.AsString() == "a\"b\\c/d\n\t");
	CHECK(ParseJson(R"("\u0041\u00e9")").value.AsString() == "A\xC3\xA9");             // A, é
	CHECK(ParseJson(R"("\u3042")").value.AsString() == "\xE3\x81\x82");                 // あ
	CHECK(ParseJson(R"("\ud83d\ude00")").value.AsString() == "\xF0\x9F\x98\x80");       // サロゲートペア
	CHECK(ParseJson("\"\xE3\x81\x82\"").value.AsString() == "\xE3\x81\x82");            // UTF-8 は、そのまま
	CHECK(ParseJson("\xEF\xBB\xBF{\"a\":1}").ok);                                         // BOM 付き
}

TEST_CASE(Json_RejectsInvalidText) {
	const char* invalid[] = {
		"", "   ", "{", "[1, 2", "{\"a\" 1}", "{\"a\": 1,}", "[1,]", "{a: 1}", "tru", "nul", "01", "1.", "-", "+1", ".5", "1e",
		"\"unterminated", "\"bad \\x escape\"", "\"\\ud83d\"", "{\"a\": 1} extra", "[1] [2]", "\"tab\there\"", "NaN",
	};
	for (const char* text : invalid) {
		const JsonParseResult r = ParseJson(text);
		CHECK(!r.ok);
		CHECK(!r.error.empty());
		CHECK(r.value.IsNull());
	}
}

TEST_CASE(Json_ErrorReportsLineAndColumn) {
	const JsonParseResult r = ParseJson("{\n  \"a\": 1,\n  \"b\" 2\n}");
	CHECK(!r.ok);
	CHECK(r.error.find("line 3") != std::string::npos);
}

TEST_CASE(Json_DeepNestingIsRejectedNotCrashing) {
	const std::string deep = std::string(10000, '[') + std::string(10000, ']');
	CHECK(!ParseJson(deep).ok);
	const std::string ok = std::string(100, '[') + std::string(100, ']');
	CHECK(ParseJson(ok).ok);
}

TEST_CASE(Json_DuplicateKeyUsesLast) {
	const JsonParseResult r = ParseJson(R"({"a": 1, "a": 2})");
	CHECK(r.ok);
	CHECK(r.value.Size() == 1);
	CHECK_NEAR(r.value.Find("a")->AsNumber(), 2.0, 1e-12);
}

// ---- 書く ----

TEST_CASE(Json_WritesCompactAndIndented) {
	JsonValue root = JsonValue::MakeObject();
	root.Set("n", 1.5);
	root.Set("i", 3);
	root.Set("s", "q\"\n");
	JsonValue list = JsonValue::MakeArray();
	list.PushBack(true);
	list.PushBack(JsonValue());
	root.Set("list", list);
	root.Set("empty", JsonValue::MakeObject());
	CHECK(WriteJson(root, 0) == R"({"n":1.5,"i":3,"s":"q\"\n","list":[true,null],"empty":{}})");
	CHECK(WriteJson(root, 2) == "{\n  \"n\": 1.5,\n  \"i\": 3,\n  \"s\": \"q\\\"\\n\",\n  \"list\": [\n    true,\n    null\n  ],\n  \"empty\": {}\n}");
}

TEST_CASE(Json_SetOverwritesInPlace) {
	JsonValue root = JsonValue::MakeObject();
	root.Set("a", 1);
	root.Set("b", 2);
	root.Set("a", 3);
	CHECK(root.Size() == 2);
	CHECK(root.KeyAt(0) == "a"); // 上書きしても、並びは変わらない
	CHECK_NEAR(root.Find("a")->AsNumber(), 3.0, 1e-12);
}

TEST_CASE(Json_NumbersRoundTrip) {
	const double values[] = { 0.0, 1.0, -1.0, 0.1, 0.12, 1.0 / 3.0, 123456789.0, 1e-7, 6.02e23, -2.5e-300 };
	for (double v : values) {
		const JsonParseResult r = ParseJson(WriteJson(JsonValue(v)));
		CHECK(r.ok);
		CHECK(r.value.AsNumber() == v); // 書いて読み直すと、まったく同じ値
	}
	CHECK(WriteJson(JsonValue(0.12)) == "0.12"); // 最も短い形
	CHECK(WriteJson(JsonValue(20.0)) == "20");
	CHECK(WriteJson(JsonValue(std::nan(""))) == "null");      // JSON にない値は null
	CHECK(WriteJson(JsonValue(HUGE_VAL)) == "null");
}

TEST_CASE(Json_StringsRoundTrip) {
	const std::string texts[] = { "", "plain", "quote\" back\\slash", "ctrl\x01\x1f", "\xE6\x97\xA5\xE6\x9C\xAC" };
	for (const std::string& text : texts) {
		const JsonParseResult r = ParseJson(WriteJson(JsonValue(text)));
		CHECK(r.ok);
		CHECK(r.value.AsString() == text);
	}
}

TEST_CASE(Json_WrongTypeAccessUsesFallback) {
	const JsonValue number(5.0);
	CHECK(number.AsString("x") == "x");
	CHECK(number.AsBool(true) == true);
	CHECK(number.Find("a") == nullptr);
	CHECK(number.Size() == 0);
	const JsonValue text("t");
	CHECK_NEAR(text.AsNumber(7.0), 7.0, 1e-12);
}
