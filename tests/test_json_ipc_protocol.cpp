/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "estagibrowser/core/IpcProtocol.hpp"
#include "estagibrowser/core/JsonLite.hpp"

#include "TestAssert.hpp"
#include <iostream>

using namespace estagibrowser::core;

int main() {
    // 1. Serialize & parse command with PT-BR UTF-8 accents
    IpcMessage cmd = IpcProtocol::makeTextInput(12, 3, "Olá São Paulo — ação rápida \"Q5\"");
    std::string line = IpcProtocol::serializeLine(cmd);
    TEST_CHECK(!line.empty() && line[line.size() - 1] == '\n');

    IpcMessage parsed;
    std::string err;
    TEST_CHECK(IpcProtocol::parseLine(line, parsed, &err));
    TEST_CHECK(parsed.type == "text_input");
    TEST_CHECK(parsed.seq == 12);
    TEST_CHECK(parsed.tabId == 3);
    TEST_CHECK(parsed.payload.get("text").asString() == "Olá São Paulo — ação rápida \"Q5\"");

    // 2. Unicode escape decoding (\u00e7 -> ç, \u00e3 -> ã)
    JsonValue jv;
    TEST_CHECK(JsonValue::parse("{\"msg\":\"a\\u00e7\\u00e3o\"}", jv, &err));
    TEST_CHECK(jv.get("msg").asString() == "ação");

    // 3. AdBlock rules list round-trip
    std::vector<std::string> doms;
    doms.push_back("doubleclick.net");
    doms.push_back("analytics.example.org");
    std::vector<std::string> excs;
    excs.push_back("good.doubleclick.net");
    IpcMessage ab = IpcProtocol::makeSetAdblockRules(20, true, doms, excs);
    IpcMessage abParsed;
    TEST_CHECK(IpcProtocol::parseLine(IpcProtocol::serializeLine(ab), abParsed, &err));
    TEST_CHECK(abParsed.payload.get("enabled").asBool(false) == true);
    TEST_CHECK(abParsed.payload.get("domains").asArray().size() == 2);
    TEST_CHECK(abParsed.payload.get("exceptions").asArray().size() == 1);

    // 4. Malformed / missing type / oversized line checks
    IpcMessage bad;
    TEST_CHECK(!IpcProtocol::parseLine("{bad json", bad, &err));
    TEST_CHECK(!IpcProtocol::parseLine("{\"seq\":1}", bad, &err));
    std::string huge(IpcProtocol::kMaxLineBytes + 32U, 'x');
    TEST_CHECK(!IpcProtocol::parseLine(huge, bad, &err));

    std::cout << "test_json_ipc_protocol: PASS\n";
    return 0;
}
