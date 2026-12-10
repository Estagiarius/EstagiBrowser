/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef ESTAGIBROWSER_CORE_DOWNLOADUTIL_HPP
#define ESTAGIBROWSER_CORE_DOWNLOADUTIL_HPP

#include <string>

namespace estagibrowser {
namespace core {

class DownloadUtil {
public:
    static std::string defaultDownloadDir();
    static std::string sanitizeFilename(const std::string& rawName, const std::string& fallbackUrl);
    static std::string resolveUniquePath(const std::string& dir, const std::string& filename);
    static std::string inferMimeType(const std::string& filename);
};

} // namespace core
} // namespace estagibrowser

#endif // ESTAGIBROWSER_CORE_DOWNLOADUTIL_HPP
