/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "estagibrowser/core/UrlResolver.hpp"

#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace estagibrowser {
namespace core {

namespace {

std::string trimWhitespace(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

std::string toLowerAscii(const std::string& s) {
    std::string out = s;
    for (size_t i = 0; i < out.size(); ++i) {
        out[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(out[i])));
    }
    return out;
}

bool startsWithNoCase(const std::string& text, const std::string& prefix) {
    if (text.size() < prefix.size()) return false;
    for (size_t i = 0; i < prefix.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(text[i])) !=
            std::tolower(static_cast<unsigned char>(prefix[i]))) {
            return false;
        }
    }
    return true;
}

bool isValidPortStr(const std::string& portStr) {
    if (portStr.empty() || portStr.size() > 5) return false;
    long val = 0;
    for (size_t i = 0; i < portStr.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(portStr[i]))) return false;
        val = val * 10 + (portStr[i] - '0');
    }
    return val >= 1 && val <= 65535;
}

bool isIpv4Address(const std::string& host) {
    if (host.empty()) return false;
    int dots = 0;
    size_t pos = 0;
    while (pos <= host.size()) {
        size_t next = host.find('.', pos);
        std::string part = (next == std::string::npos) ? host.substr(pos) : host.substr(pos, next - pos);
        if (part.empty() || part.size() > 3) return false;
        int val = 0;
        for (size_t i = 0; i < part.size(); ++i) {
            if (!std::isdigit(static_cast<unsigned char>(part[i]))) return false;
            val = val * 10 + (part[i] - '0');
        }
        if (val < 0 || val > 255) return false;
        if (next == std::string::npos) break;
        ++dots;
        pos = next + 1;
    }
    return dots == 3;
}

bool isHostChar(unsigned char c) {
    return std::isalnum(c) || c == '-' || c == '.';
}

bool looksLikeLocalOrIp(const std::string& authorityHost) {
    std::string low = toLowerAscii(authorityHost);
    return low == "localhost" || isIpv4Address(low);
}

bool looksLikeHostWithPathOrPort(const std::string& s, std::string& outHost, bool& outIsLocal) {
    outHost.clear();
    outIsLocal = false;
    if (s.empty()) return false;

    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (std::isspace(c) || c == '"' || c == '<' || c == '>' || c == '\\') {
            return false;
        }
    }

    size_t endAuth = s.find_first_of("/?#");
    std::string authority = (endAuth == std::string::npos) ? s : s.substr(0, endAuth);
    if (authority.empty()) return false;

    // Strip optional user@ if present
    size_t atPos = authority.find('@');
    std::string hostPort = (atPos == std::string::npos) ? authority : authority.substr(atPos + 1);

    size_t colonPos = hostPort.find(':');
    std::string host = (colonPos == std::string::npos) ? hostPort : hostPort.substr(0, colonPos);
    if (colonPos != std::string::npos) {
        std::string portStr = hostPort.substr(colonPos + 1);
        if (!isValidPortStr(portStr)) return false;
    }

    if (host.empty()) return false;
    for (size_t i = 0; i < host.size(); ++i) {
        if (!isHostChar(static_cast<unsigned char>(host[i]))) return false;
    }

    if (looksLikeLocalOrIp(host)) {
        outHost = toLowerAscii(host);
        outIsLocal = true;
        return true;
    }

    size_t lastDot = host.rfind('.');
    if (lastDot == std::string::npos || lastDot == 0 || lastDot + 1 >= host.size()) {
        return false;
    }
    if (host.find("..") != std::string::npos) return false;

    std::string tld = host.substr(lastDot + 1);
    if (tld.size() < 2) return false;
    bool hasAlpha = false;
    for (size_t i = 0; i < tld.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(tld[i]);
        if (std::isalpha(c)) hasAlpha = true;
        else if (!std::isdigit(c) && c != '-') return false;
    }
    if (!hasAlpha) return false;

    outHost = toLowerAscii(host);
    outIsLocal = false;
    return true;
}

std::string searchTemplateFor(SearchEngine engine, const std::string& customTemplate) {
    switch (engine) {
        case SearchGoogle:
            return "https://www.google.com/search?q={query}";
        case SearchStartpage:
            return "https://www.startpage.com/do/search?q={query}";
        case SearchBing:
            return "https://www.bing.com/search?q={query}";
        case SearchCustom:
            if (!customTemplate.empty()) return customTemplate;
            return "https://duckduckgo.com/?q={query}";
        case SearchDuckDuckGo:
        default:
            return "https://duckduckgo.com/?q={query}";
    }
}

} // namespace

SearchEngine UrlResolver::engineFromString(const std::string& name) {
    std::string low = toLowerAscii(trimWhitespace(name));
    if (low == "google") return SearchGoogle;
    if (low == "startpage") return SearchStartpage;
    if (low == "bing") return SearchBing;
    if (low == "custom") return SearchCustom;
    return SearchDuckDuckGo;
}

std::string UrlResolver::engineToString(SearchEngine engine) {
    switch (engine) {
        case SearchGoogle: return "google";
        case SearchStartpage: return "startpage";
        case SearchBing: return "bing";
        case SearchCustom: return "custom";
        case SearchDuckDuckGo:
        default: return "duckduckgo";
    }
}

std::string UrlResolver::percentEncodeUtf8(const std::string& raw) {
    static const char* kHex = "0123456789ABCDEF";
    std::string out;
    out.reserve(raw.size() * 2);
    for (size_t i = 0; i < raw.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(raw[i]);
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(kHex[(c >> 4) & 0x0F]);
            out.push_back(kHex[c & 0x0F]);
        }
    }
    return out;
}

std::string UrlResolver::extractHost(const std::string& url) {
    size_t schemePos = url.find("://");
    size_t start = (schemePos == std::string::npos) ? 0 : (schemePos + 3);
    size_t end = url.find_first_of("/?#", start);
    std::string authority = (end == std::string::npos) ? url.substr(start) : url.substr(start, end - start);
    size_t atPos = authority.find('@');
    if (atPos != std::string::npos) {
        authority = authority.substr(atPos + 1);
    }
    size_t colonPos = authority.find(':');
    if (colonPos != std::string::npos) {
        authority = authority.substr(0, colonPos);
    }
    return toLowerAscii(authority);
}

UrlResolveResult UrlResolver::resolve(
    const std::string& input,
    SearchEngine engine,
    const std::string& customTemplate) {
    UrlResolveResult res;
    std::string clean = trimWhitespace(input);
    if (clean.empty()) {
        res.resolvedUrl = "about:blank";
        return res;
    }

    if (startsWithNoCase(clean, "http://") ||
        startsWithNoCase(clean, "https://") ||
        startsWithNoCase(clean, "about:") ||
        startsWithNoCase(clean, "file://") ||
        startsWithNoCase(clean, "data:")) {
        res.isSearch = false;
        res.resolvedUrl = clean;
        if (startsWithNoCase(clean, "http://") || startsWithNoCase(clean, "https://")) {
            res.host = extractHost(clean);
        }
        return res;
    }

    std::string detectedHost;
    bool isLocal = false;
    if (looksLikeHostWithPathOrPort(clean, detectedHost, isLocal)) {
        res.isSearch = false;
        res.host = detectedHost;
        res.resolvedUrl = (isLocal ? "http://" : "https://") + clean;
        return res;
    }

    res.isSearch = true;
    std::string tpl = searchTemplateFor(engine, customTemplate);
    std::string encoded = percentEncodeUtf8(clean);
    size_t pos = tpl.find("{query}");
    if (pos != std::string::npos) {
        res.resolvedUrl = tpl.substr(0, pos) + encoded + tpl.substr(pos + 7);
    } else {
        res.resolvedUrl = tpl + encoded;
    }
    res.host = extractHost(res.resolvedUrl);
    return res;
}

} // namespace core
} // namespace estagibrowser
