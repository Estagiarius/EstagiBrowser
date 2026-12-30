/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "estagibrowser/core/ContentBlocker.hpp"
#include "estagibrowser/core/UrlResolver.hpp"

#include <cctype>
#include <stdio.h>

namespace estagibrowser {
namespace core {

namespace {

std::string trimStr(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

std::string lowerStr(const std::string& s) {
    std::string out = s;
    for (size_t i = 0; i < out.size(); ++i) {
        out[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(out[i])));
    }
    return out;
}

} // namespace

ContentBlocker::ContentBlocker()
    : enabled_(true), blockedCount_(0) {}

void ContentBlocker::clear() {
    blockedDomains_.clear();
    exceptionDomains_.clear();
}

bool ContentBlocker::loadFromFile(const std::string& path) {
    FILE* fp = ::fopen(path.c_str(), "rb");
    if (!fp) return false;
    std::string content;
    char buf[4096];
    size_t n = 0;
    while ((n = ::fread(buf, 1, sizeof(buf), fp)) > 0) {
        content.append(buf, n);
    }
    ::fclose(fp);
    loadFromText(content);
    return true;
}

void ContentBlocker::loadFromText(const std::string& text) {
    size_t pos = 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        std::string line = (nl == std::string::npos) ? text.substr(pos) : text.substr(pos, nl - pos);
        addRule(line, false);
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
}

std::string ContentBlocker::normalizeDomain(const std::string& raw) {
    std::string s = trimStr(raw);
    if (s.empty()) return "";
    // Strip trailing ^ or $options
    size_t caret = s.find('^');
    if (caret != std::string::npos) s = s.substr(0, caret);
    size_t dollar = s.find('$');
    if (dollar != std::string::npos) s = s.substr(0, dollar);
    size_t slash = s.find('/');
    if (slash != std::string::npos) s = s.substr(0, slash);
    s = lowerStr(trimStr(s));
    while (!s.empty() && s[0] == '.') s.erase(0, 1);
    while (!s.empty() && s[s.size() - 1] == '.') s.erase(s.size() - 1);

    if (s.empty() || s.find('.') == std::string::npos) return "";
    if (s == "localhost" || s == "local" || s == "0.0.0.0" || s == "127.0.0.1") return "";
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (!std::isalnum(c) && c != '.' && c != '-' && c != '_') {
            return "";
        }
    }
    return s;
}

bool ContentBlocker::addRule(const std::string& line, bool forceException) {
    std::string s = trimStr(line);
    if (s.empty() || s[0] == '#' || s[0] == '!') return false;

    size_t comment = s.find('#');
    if (comment != std::string::npos) {
        s = trimStr(s.substr(0, comment));
    }
    if (s.empty()) return false;

    bool isException = forceException;
    if (s.size() >= 4 && s.compare(0, 4, "@@||") == 0) {
        isException = true;
        s = s.substr(4);
    } else if (s.size() >= 2 && s.compare(0, 2, "||") == 0) {
        s = s.substr(2);
    } else {
        // Check hosts format: "0.0.0.0 domain" or "127.0.0.1 domain"
        size_t sp = s.find_first_of(" \t");
        if (sp != std::string::npos) {
            std::string first = trimStr(s.substr(0, sp));
            std::string rest = trimStr(s.substr(sp + 1));
            if (first == "0.0.0.0" || first == "127.0.0.1" || first == "::1") {
                s = rest;
            }
        }
    }

    std::string dom = normalizeDomain(s);
    if (dom.empty()) return false;

    if (isException) {
        exceptionDomains_.insert(dom);
    } else {
        blockedDomains_.insert(dom);
    }
    return true;
}

std::vector<std::string> ContentBlocker::exportDomains() const {
    return std::vector<std::string>(blockedDomains_.begin(), blockedDomains_.end());
}

std::vector<std::string> ContentBlocker::exportExceptions() const {
    return std::vector<std::string>(exceptionDomains_.begin(), exceptionDomains_.end());
}

bool ContentBlocker::matchesSet(const std::set<std::string>& domainSet,
                                const std::string& lowerHost,
                                std::string* outDomain) {
    if (domainSet.empty() || lowerHost.empty()) return false;
    std::string cur = lowerHost;
    while (!cur.empty()) {
        if (domainSet.find(cur) != domainSet.end()) {
            if (outDomain) *outDomain = cur;
            return true;
        }
        size_t dot = cur.find('.');
        if (dot == std::string::npos) break;
        cur = cur.substr(dot + 1);
    }
    return false;
}

bool ContentBlocker::shouldBlockUrl(const std::string& url, std::string* matchedDomain) {
    if (!enabled_ || url.empty()) return false;
    std::string host = UrlResolver::extractHost(url);
    return shouldBlockHost(host, matchedDomain);
}

bool ContentBlocker::shouldBlockHost(const std::string& host, std::string* matchedDomain) {
    if (!enabled_ || host.empty()) return false;
    std::string low = lowerStr(trimStr(host));
    if (matchesSet(exceptionDomains_, low, NULL)) {
        return false;
    }
    std::string hit;
    if (matchesSet(blockedDomains_, low, &hit)) {
        ++blockedCount_;
        if (matchedDomain) *matchedDomain = hit;
        return true;
    }
    return false;
}

} // namespace core
} // namespace estagibrowser
