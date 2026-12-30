/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef ESTAGIBROWSER_CORE_IPCTRANSPORT_HPP
#define ESTAGIBROWSER_CORE_IPCTRANSPORT_HPP

#include <string>
#include <vector>

namespace estagibrowser {
namespace core {

class IpcServer {
public:
    IpcServer();
    ~IpcServer();

    bool listenOn(const std::string& socketPath, std::string* err = NULL);
    bool acceptPending();
    bool hasClient() const { return clientFd_ >= 0; }
    int listenFd() const { return listenFd_; }
    int clientFd() const { return clientFd_; }

    bool sendLine(const std::string& line);
    bool pollRead(std::vector<std::string>& outLines, bool& disconnected, int timeoutMs);

    void closeClient();
    void closeAll();

private:
    IpcServer(const IpcServer&);
    IpcServer& operator=(const IpcServer&);

    int listenFd_;
    int clientFd_;
    std::string socketPath_;
    std::string readBuf_;
};

class IpcClient {
public:
    IpcClient();
    ~IpcClient();

    bool connectTo(const std::string& socketPath, int timeoutMs = 2000, std::string* err = NULL);
    bool isConnected() const { return fd_ >= 0; }
    int fd() const { return fd_; }

    bool sendLine(const std::string& line);
    bool pollRead(std::vector<std::string>& outLines, bool& disconnected, int timeoutMs);
    void close();

private:
    IpcClient(const IpcClient&);
    IpcClient& operator=(const IpcClient&);

    int fd_;
    std::string readBuf_;
};

} // namespace core
} // namespace estagibrowser

#endif // ESTAGIBROWSER_CORE_IPCTRANSPORT_HPP
