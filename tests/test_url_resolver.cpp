/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "estagibrowser/core/UrlResolver.hpp"

#include "TestAssert.hpp"
#include <iostream>

using namespace estagibrowser::core;

int main() {
    // 1. Explicit URLs stay unchanged
    UrlResolveResult r1 = UrlResolver::resolve("https://pt.wikipedia.org/wiki/QNX");
    TEST_CHECK(!r1.isSearch);
    TEST_CHECK(r1.resolvedUrl == "https://pt.wikipedia.org/wiki/QNX");
    TEST_CHECK(r1.host == "pt.wikipedia.org");

    UrlResolveResult r2 = UrlResolver::resolve("http://example.com:8080/test?a=1");
    TEST_CHECK(!r2.isSearch);
    TEST_CHECK(r2.resolvedUrl == "http://example.com:8080/test?a=1");
    TEST_CHECK(r2.host == "example.com");

    // 2. Partial domain defaults to https:// (RF01)
    UrlResolveResult r3 = UrlResolver::resolve("github.com/Estagiarius");
    TEST_CHECK(!r3.isSearch);
    TEST_CHECK(r3.resolvedUrl == "https://github.com/Estagiarius");
    TEST_CHECK(r3.host == "github.com");

    // 3. localhost and IPv4 default to http://
    UrlResolveResult r4 = UrlResolver::resolve("localhost:3000/status");
    TEST_CHECK(!r4.isSearch);
    TEST_CHECK(r4.resolvedUrl == "http://localhost:3000/status");
    TEST_CHECK(r4.host == "localhost");

    UrlResolveResult r5 = UrlResolver::resolve("192.168.1.50/admin");
    TEST_CHECK(!r5.isSearch);
    TEST_CHECK(r5.resolvedUrl == "http://192.168.1.50/admin");
    TEST_CHECK(r5.host == "192.168.1.50");

    // 4. Search terms go to DuckDuckGo by default with UTF-8 PT-BR encoding
    UrlResolveResult r6 = UrlResolver::resolve("café programação Q5");
    TEST_CHECK(r6.isSearch);
    TEST_CHECK(r6.resolvedUrl.find("https://duckduckgo.com/?q=") == 0);
    TEST_CHECK(r6.resolvedUrl.find("caf%C3%A9%20programa%C3%A7%C3%A3o%20Q5") != std::string::npos);

    // 5. Decimal number alone should be treated as search, not host
    UrlResolveResult r7 = UrlResolver::resolve("3.14159");
    TEST_CHECK(r7.isSearch);
    TEST_CHECK(r7.resolvedUrl == "https://duckduckgo.com/?q=3.14159");

    // 6. Configurable search engines
    UrlResolveResult r8 = UrlResolver::resolve("blackberry q5", SearchGoogle);
    TEST_CHECK(r8.isSearch);
    TEST_CHECK(r8.resolvedUrl == "https://www.google.com/search?q=blackberry%20q5");

    UrlResolveResult r9 = UrlResolver::resolve("qnx", SearchCustom, "https://search.local/?term={query}");
    TEST_CHECK(r9.isSearch);
    TEST_CHECK(r9.resolvedUrl == "https://search.local/?term=qnx");

    std::cout << "test_url_resolver: PASS\n";
    return 0;
}
