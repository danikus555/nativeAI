#include "nativeai/json_lite.hpp"
#include "nativeai/sha256.hpp"

#include <cassert>
#include <iostream>
#include <string>

using namespace nativeai;

int main() {
    // SHA-256 known answers (FIPS 180-4 examples).
    assert(sha256_hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    assert(sha256_hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    assert(sha256_hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
           "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    assert(sha256_hex(std::string(1000000, 'a')) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");

    // Accepted flat objects.
    auto o = json::parse_flat_object(R"( {"model_id":"ab","context":2048,"seed":0,"neg":-5,"t":true,"n":null} )");
    assert(o && std::get<std::string>(o->at("model_id")) == "ab");
    assert(std::get<std::int64_t>(o->at("context")) == 2048);
    assert(std::get<std::int64_t>(o->at("neg")) == -5);
    assert(std::get<bool>(o->at("t")));
    assert(json::parse_flat_object("{}"));
    auto u = json::parse_flat_object(R"({"p":"a\"\\\/\n\u00e9\ud83d\ude00"})");
    assert(u && std::get<std::string>(u->at("p")) == "a\"\\/\n\xc3\xa9\xf0\x9f\x98\x80");
    auto raw = json::parse_flat_object("{\"p\":\"\xd0\xbf\xd1\x80\xd0\xb8\xd0\xb2\xd0\xb5\xd1\x82\"}"); // UTF-8 Cyrillic
    assert(raw && std::get<std::string>(raw->at("p")).size() == 12);
    assert(std::get<std::int64_t>(json::parse_flat_object(R"({"x":9223372036854775807})")->at("x")) == 9223372036854775807LL);

    // Rejected input.
    for (const char* bad : {"", "[]", "{", "{\"a\":1,}", "{\"a\":1.5}", "{\"a\":1e3}", "{\"a\":01}", "{\"a\":{}}",
                            "{\"a\":[1]}", "{\"a\":1,\"a\":2}", "{\"a\":\"\x01\"}", "{\"a\":\"\\x\"}", "{\"a\":\"\\ud800\"}",
                            "{\"a\":\"\xff\"}", "{\"a\":\"\xc0\xaf\"}", "{\"a\":1} x", "{\"a\":9223372036854775808}", "{a:1}"})
        assert(!json::parse_flat_object(bad));

    // Quoting is ASCII-only, escapes controls and replaces invalid UTF-8.
    assert(json::quote("a\"b\\c\n") == "\"a\\\"b\\\\c\\n\"");
    assert(json::quote("\x01") == "\"\\u0001\"");
    assert(json::quote("\xc3\xa9") == "\"\\u00e9\"");
    assert(json::quote("\xf0\x9f\x98\x80") == "\"\\ud83d\\ude00\"");
    assert(json::quote("x\xff") == "\"x\\ufffd\"");
    std::cout << "JSON and SHA-256 tests: PASS\n";
}
