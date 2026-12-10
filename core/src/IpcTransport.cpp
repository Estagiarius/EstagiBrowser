/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "estagibrowser/core/IpcTransport.hpp"
#include "estagibrowser/core/IpcProtocol.hpp"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace estagibrowser {
namespace core {

namespace {

void ignoreSigpipeOnce() {
    static bool initialized = false;
    if (!initialized) {
        ::signal(SIGPIPE, SIG_IGN);
        initialized = true;
    }
}

bool setNonBlocking(int fd) {
    int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags < 0) return false;
    return ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

bool sendAll(int fd, const std::string& data) {
    if (fd < 0) return false;
    ignoreSigpipeOnce();
    size_t sent = 0;
    int retries = 0;
    while (sent < data.size()) {
        ssize_t n = ::send(fd, data.data() + sent, data.size() - sent, 0);
        if (n > 0) {
            sent += static_cast<size_t>(n);
            retries = 0;
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            if (++retries > 200) return false;
            struct pollfd pfd;
            pfd.fd = fd;
            pfd.events = POLLOUT;
            pfd.revents = 0;
            ::poll(&pfd, 1, 10);
        } else {
            return false;
        }
    }
    return true;
}

bool readAvailableLines(int fd, std::string& buf, std::vector<std::string>& outLines,
                        bool& disconnected, int timeoutMs) {
    disconnected = false;
    if (fd < 0) {
        disconnected = true;
        return false;
    }

    if (timeoutMs != 0) {
        struct pollfd pfd;
        pfd.fd = fd;
        pfd.events = POLLIN;
        pfd.revents = 0;
        int rc = ::poll(&pfd, 1, timeoutMs);
        if (rc < 0) {
            if (errno == EINTR) return true;
            disconnected = true;
            return false;
        }
        if (rc == 0) {
            return true;
        }
    }

    char tmp[4096];
    while (true) {
        ssize_t n = ::recv(fd, tmp, sizeof(tmp), 0);
        if (n > 0) {
            buf.append(tmp, static_cast<size_t>(n));
            if (buf.size() > IpcProtocol::kMaxLineBytes * 2U) {
                disconnected = true;
                return false;
            }
            size_t pos = 0;
            while (true) {
                size_t nl = buf.find('\n', pos);
                if (nl == std::string::npos) break;
                std::string line = buf.substr(pos, nl - pos);
                if (!line.empty() && line[line.size() - 1] == '\r') {
                    line.erase(line.size() - 1);
                }
                if (line.size() <= IpcProtocol::kMaxLineBytes && !line.empty()) {
                    outLines.push_back(line);
                }
                pos = nl + 1;
            }
            if (pos > 0) {
                buf.erase(0, pos);
            }
        } else if (n == 0) {
            disconnected = true;
            return false;
        } else {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            disconnected = true;
            return false;
        }
    }
    return true;
}

bool makeParentDirIfNeeded(const std::string& path) {
    size_t slash = path.rfind('/');
    if (slash == std::string::npos || slash == 0) return true;
    std::string dir = path.substr(0, slash);
    size_t pos = 1;
    while (pos <= dir.size()) {
        size_t next = dir.find('/', pos);
        std::string sub = (next == std::string::npos) ? dir : dir.substr(0, next);
        if (!sub.empty()) {
            ::mkdir(sub.c_str(), 0700);
        }
        if (next == std::string::npos) break;
        pos = next + 1;
    }
    return true;
}

} // namespace

IpcServer::IpcServer()
    : listenFd_(-1), clientFd_(-1) {}

IpcServer::~IpcServer() {
    closeAll();
}

bool IpcServer::listenOn(const std::string& socketPath, std::string* err) {
    closeAll();
    makeParentDirIfNeeded(socketPath);
    ::unlink(socketPath.c_str());

    struct sockaddr_un addr;
    std::memset(&addr, 0, sizeof(addr));
    if (socketPath.size() >= sizeof(addr.sun_path)) {
        if (err) *err = "UDS path too long";
        return false;
    }

    int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
        if (err) *err = std::strerror(errno);
        return false;
    }

    addr.sun_family = AF_UNIX;
    std::strncpy(addr.sun_path, socketPath.c_str(), sizeof(addr.sun_path) - 1);

    if (::bind(fd, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) != 0) {
        if (err) *err = std::strerror(errno);
        ::close(fd);
        return false;
    }
    ::chmod(socketPath.c_str(), 0600);

    if (::listen(fd, 4) != 0) {
        if (err) *err = std::strerror(errno);
        ::close(fd);
        ::unlink(socketPath.c_str());
        return false;
    }

    setNonBlocking(fd);
    listenFd_ = fd;
    socketPath_ = socketPath;
    return true;
}

bool IpcServer::acceptPending() {
    if (listenFd_ < 0) return false;
    int cfd = ::accept(listenFd_, NULL, NULL);
    if (cfd < 0) return false;
    closeClient();
    setNonBlocking(cfd);
    clientFd_ = cfd;
    readBuf_.clear();
    return true;
}

bool IpcServer::sendLine(const std::string& line) {
    if (clientFd_ < 0) return false;
    return sendAll(clientFd_, line);
}

bool IpcServer::pollRead(std::vector<std::string>& outLines, bool& disconnected, int timeoutMs) {
    bool ok = readAvailableLines(clientFd_, readBuf_, outLines, disconnected, timeoutMs);
    if (disconnected) {
        closeClient();
    }
    return ok;
}

void IpcServer::closeClient() {
    if (clientFd_ >= 0) {
        ::close(clientFd_);
        clientFd_ = -1;
    }
    readBuf_.clear();
}

void IpcServer::closeAll() {
    closeClient();
    if (listenFd_ >= 0) {
        ::close(listenFd_);
        listenFd_ = -1;
    }
    if (!socketPath_.empty()) {
        ::unlink(socketPath_.c_str());
        socketPath_.clear();
    }
}

IpcClient::IpcClient() : fd_(-1) {}

IpcClient::~IpcClient() {
    close();
}

bool IpcClient::connectTo(const std::string& socketPath, int timeoutMs, std::string* err) {
    close();
    struct sockaddr_un addr;
    std::memset(&addr, 0, sizeof(addr));
    if (socketPath.size() >= sizeof(addr.sun_path)) {
        if (err) *err = "UDS path too long";
        return false;
    }

    int elapsed = 0;
    while (true) {
        int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
        if (fd < 0) {
            if (err) *err = std::strerror(errno);
            return false;
        }
        addr.sun_family = AF_UNIX;
        std::strncpy(addr.sun_path, socketPath.c_str(), sizeof(addr.sun_path) - 1);

        if (::connect(fd, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) == 0) {
            setNonBlocking(fd);
            fd_ = fd;
            readBuf_.clear();
            return true;
        }

        int savedErr = errno;
        ::close(fd);
        if (elapsed >= timeoutMs) {
            if (err) *err = std::strerror(savedErr);
            return false;
        }
        ::usleep(20000);
        elapsed += 20;
    }
}

bool IpcClient::sendLine(const std::string& line) {
    if (fd_ < 0) return false;
    return sendAll(fd_, line);
}

bool IpcClient::pollRead(std::vector<std::string>& outLines, bool& disconnected, int timeoutMs) {
    bool ok = readAvailableLines(fd_, readBuf_, outLines, disconnected, timeoutMs);
    if (disconnected) {
        close();
    }
    return ok;
}

void IpcClient::close() {
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
    readBuf_.clear();
}

} // namespace core
} // namespace estagibrowser
