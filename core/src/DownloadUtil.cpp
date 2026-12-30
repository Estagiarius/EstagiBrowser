/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "estagibrowser/core/DownloadUtil.hpp"

#include <cctype>
#include <stdio.h>
#include <cstdlib>
#include <sys/stat.h>

namespace estagibrowser {
namespace core {

namespace {

bool fileExists(const std::string& path) {
    struct stat st;
    return ::stat(path.c_str(), &st) == 0;
}

std::string lowerExtension(const std::string& filename) {
    size_t dot = filename.rfind('.');
    if (dot == std::string::npos || dot + 1 >= filename.size()) return "";
    std::string ext = filename.substr(dot + 1);
    for (size_t i = 0; i < ext.size(); ++i) {
        ext[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(ext[i])));
    }
    return ext;
}

} // namespace

std::string DownloadUtil::defaultDownloadDir() {
    const char* envDir = std::getenv("ESTAGIBROWSER_DOWNLOAD_DIR");
    if (envDir && envDir[0]) return std::string(envDir);
    return "/accounts/1000/shared/downloads";
}

std::string DownloadUtil::sanitizeFilename(const std::string& rawName, const std::string& fallbackUrl) {
    std::string candidate = rawName;
    if (candidate.empty() && !fallbackUrl.empty()) {
        std::string u = fallbackUrl;
        size_t q = u.find_first_of("?#");
        if (q != std::string::npos) u = u.substr(0, q);
        size_t sl = u.rfind('/');
        if (sl != std::string::npos && sl + 1 < u.size()) {
            candidate = u.substr(sl + 1);
        }
    }

    // Keep basename only
    size_t slash = candidate.find_last_of("/\\");
    if (slash != std::string::npos) {
        candidate = candidate.substr(slash + 1);
    }

    std::string clean;
    clean.reserve(candidate.size());
    for (size_t i = 0; i < candidate.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(candidate[i]);
        if (c < 0x20 || c == '/' || c == '\\' || c == ':' || c == '*' ||
            c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
            clean.push_back('_');
        } else {
            clean.push_back(static_cast<char>(c));
        }
    }
    while (!clean.empty() && (clean[0] == '.' || clean[0] == ' ')) {
        clean.erase(0, 1);
    }
    while (!clean.empty() && clean[clean.size() - 1] == ' ') {
        clean.erase(clean.size() - 1);
    }
    if (clean.empty()) {
        clean = "download.bin";
    }
    if (clean.size() > 160) {
        clean = clean.substr(0, 160);
    }
    return clean;
}

std::string DownloadUtil::resolveUniquePath(const std::string& dir, const std::string& filename) {
    std::string baseDir = dir;
    while (baseDir.size() > 1 && baseDir[baseDir.size() - 1] == '/') {
        baseDir.erase(baseDir.size() - 1);
    }
    std::string clean = sanitizeFilename(filename, "");
    std::string candidate = baseDir + "/" + clean;
    if (!fileExists(candidate) && !fileExists(candidate + ".part")) {
        return candidate;
    }

    size_t dot = clean.rfind('.');
    std::string stem = (dot == std::string::npos) ? clean : clean.substr(0, dot);
    std::string ext = (dot == std::string::npos) ? "" : clean.substr(dot);

    for (int n = 1; n < 1000; ++n) {
        char numBuf[32];
        ::snprintf(numBuf, sizeof(numBuf), " (%d)", n);
        std::string next = baseDir + "/" + stem + numBuf + ext;
        if (!fileExists(next) && !fileExists(next + ".part")) {
            return next;
        }
    }
    return candidate;
}

std::string DownloadUtil::inferMimeType(const std::string& filename) {
    std::string ext = lowerExtension(filename);
    if (ext == "pdf") return "application/pdf";
    if (ext == "png") return "image/png";
    if (ext == "jpg" || ext == "jpeg") return "image/jpeg";
    if (ext == "gif") return "image/gif";
    if (ext == "webp") return "image/webp";
    if (ext == "mp3") return "audio/mpeg";
    if (ext == "ogg") return "audio/ogg";
    if (ext == "mp4") return "video/mp4";
    if (ext == "webm") return "video/webm";
    if (ext == "zip") return "application/zip";
    if (ext == "bar") return "application/vnd.rim.bar";
    if (ext == "txt" || ext == "log") return "text/plain";
    if (ext == "html" || ext == "htm") return "text/html";
    return "application/octet-stream";
}

} // namespace core
} // namespace estagibrowser
