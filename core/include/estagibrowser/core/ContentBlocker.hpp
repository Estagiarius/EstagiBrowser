/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef ESTAGIBROWSER_CORE_CONTENTBLOCKER_HPP
#define ESTAGIBROWSER_CORE_CONTENTBLOCKER_HPP

#include <stdint.h>
#include <set>
#include <string>
#include <vector>

namespace estagibrowser {
namespace core {

class ContentBlocker {
public:
    ContentBlocker();

    void setEnabled(bool enabled) { enabled_ = enabled; }
    bool isEnabled() const { return enabled_; }

    void clear();
    bool loadFromFile(const std::string& path);
    void loadFromText(const std::string& text);
    bool addRule(const std::string& line, bool forceException = false);

    size_t domainCount() const { return blockedDomains_.size(); }
    size_t exceptionCount() const { return exceptionDomains_.size(); }

    std::vector<std::string> exportDomains() const;
    std::vector<std::string> exportExceptions() const;

    bool shouldBlockUrl(const std::string& url, std::string* matchedDomain = NULL);
    bool shouldBlockHost(const std::string& host, std::string* matchedDomain = NULL);

    uint64_t blockedCount() const { return blockedCount_; }
    void recordBlockedHit() { ++blockedCount_; }
    void resetBlockedCount() { blockedCount_ = 0; }

private:
    static std::string normalizeDomain(const std::string& raw);
    static bool matchesSet(const std::set<std::string>& domainSet, const std::string& lowerHost, std::string* outDomain);

    bool enabled_;
    uint64_t blockedCount_;
    std::set<std::string> blockedDomains_;
    std::set<std::string> exceptionDomains_;
};

} // namespace core
} // namespace estagibrowser

#endif // ESTAGIBROWSER_CORE_CONTENTBLOCKER_HPP
