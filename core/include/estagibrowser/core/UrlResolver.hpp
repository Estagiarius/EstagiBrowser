/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef ESTAGIBROWSER_CORE_URLRESOLVER_HPP
#define ESTAGIBROWSER_CORE_URLRESOLVER_HPP

#include <string>

namespace estagibrowser {
namespace core {

enum SearchEngine {
    SearchDuckDuckGo = 0,
    SearchGoogle = 1,
    SearchStartpage = 2,
    SearchBing = 3,
    SearchCustom = 4
};

struct UrlResolveResult {
    bool isSearch;
    std::string resolvedUrl;
    std::string host;

    UrlResolveResult() : isSearch(false) {}
};

class UrlResolver {
public:
    static SearchEngine engineFromString(const std::string& name);
    static std::string engineToString(SearchEngine engine);

    static std::string percentEncodeUtf8(const std::string& raw);
    static std::string extractHost(const std::string& url);

    static UrlResolveResult resolve(
        const std::string& input,
        SearchEngine engine = SearchDuckDuckGo,
        const std::string& customTemplate = "https://duckduckgo.com/?q={query}");
};

} // namespace core
} // namespace estagibrowser

#endif // ESTAGIBROWSER_CORE_URLRESOLVER_HPP
