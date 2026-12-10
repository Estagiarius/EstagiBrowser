/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "EngineSupervisor.hpp"
#include "estagibrowser/core/DownloadUtil.hpp"
#include "estagibrowser/core/MemoryGovernor.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSocketNotifier>
#include <QTimer>
#include <QVariantList>

#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

using namespace estagibrowser::core;

EngineSupervisor::EngineSupervisor(QObject* parent)
    : QObject(parent),
      m_acceptNotifier(0),
      m_readNotifier(0),
      m_watchdogTimer(new QTimer(this)),
      m_childPid(-1),
      m_seq(1),
      m_engineRssKb(0),
      m_startMs(0),
      m_connected(false),
      m_crashed(false),
      m_stopping(false),
      m_useChromium(false),
      m_forceSoftwareGpu(false),
      m_autoFallbackSoftware(false),
      m_desktopUaDefault(false),
      m_adblockEnabled(true),
      m_viewW(720),
      m_viewH(556),
      m_engineMode("stub"),
      m_gpuBackend("skia_cpu") {
    m_watchdogTimer->setInterval(2000);
    connect(m_watchdogTimer, SIGNAL(timeout()), this, SLOT(onWatchdogTick()));
}

EngineSupervisor::~EngineSupervisor() {
    stopEngine();
}

QString EngineSupervisor::resolveNativeDir() {
    char buf[1024];
    int fd = ::open("/proc/self/exefile", O_RDONLY);
    if (fd >= 0) {
        ssize_t n = ::read(fd, buf, sizeof(buf) - 1);
        ::close(fd);
        if (n > 0) {
            buf[n] = '\0';
            QString p = QString::fromUtf8(buf).trimmed();
            int sl = p.lastIndexOf('/');
            if (sl > 0) return p.left(sl);
        }
    }
    return QCoreApplication::applicationDirPath();
}

QString EngineSupervisor::resolveDataDir() {
    QString home = QString::fromUtf8(::getenv("HOME") ? ::getenv("HOME") : "");
    if (home.isEmpty()) home = QDir::homePath();
    QDir().mkpath(home + "/ipc");
    return home;
}

bool EngineSupervisor::startEngine(const QString& windowGroup,
                                   const QString& windowId,
                                   int width,
                                   int height,
                                   bool forceSoftwareGpu,
                                   bool desktopUaDefault,
                                   bool adblockEnabled) {
    stopEngine();

    m_stopping = false;
    m_crashed = false;
    m_connected = false;
    m_crashMessage.clear();
    m_windowGroup = windowGroup;
    m_windowId = windowId;
    m_viewW = width > 0 ? width : 720;
    m_viewH = height > 0 ? height : 556;
    m_forceSoftwareGpu = forceSoftwareGpu;
    m_desktopUaDefault = desktopUaDefault;
    m_adblockEnabled = adblockEnabled;

    QString dataDir = resolveDataDir();
    QString tmpDir = dataDir + "/tmp";
    QString profileDir = dataDir + "/chromium_profile";
    QString logDir = dataDir + "/logs";
    QString logPath = logDir + "/engine.log";
    QDir().mkpath(tmpDir);
    QDir().mkpath(profileDir);
    QDir().mkpath(logDir);

    m_socketPath = dataDir + "/ipc/eng.sock";
    std::string err;
    if (!m_server.listenOn(m_socketPath.toUtf8().constData(), &err)) {
        m_crashed = true;
        m_crashMessage = QString("Falha ao abrir socket IPC: %1").arg(QString::fromUtf8(err.c_str()));
        emit stateChanged();
        emit engineCrashed(m_crashMessage);
        return false;
    }

    if (m_acceptNotifier) {
        m_acceptNotifier->setEnabled(false);
        m_acceptNotifier->deleteLater();
        m_acceptNotifier = 0;
    }
    m_acceptNotifier = new QSocketNotifier(m_server.listenFd(), QSocketNotifier::Read, this);
    connect(m_acceptNotifier, SIGNAL(activated(int)), this, SLOT(onAcceptReady(int)));

    QString nativeDir = resolveNativeDir();
    QString chromiumBin = nativeDir + "/chromium/content_shell";
    QString stubBin = nativeDir + "/content_shell_stub";
    m_useChromium = QFileInfo(chromiumBin).exists() && QFileInfo(chromiumBin).isExecutable();
    QString targetBin = m_useChromium ? chromiumBin : stubBin;
    m_engineMode = m_useChromium ? "chromium" : "stub";

    if (!QFileInfo(targetBin).exists()) {
        m_crashed = true;
        m_crashMessage = QString("Binario do motor ausente: %1").arg(targetBin);
        emit stateChanged();
        emit engineCrashed(m_crashMessage);
        return false;
    }

    QString caBundle = nativeDir + "/assets/certs/cacert.pem";
    bool caExists = QFileInfo(caBundle).exists();
    QString dlDir = QString::fromUtf8(DownloadUtil::defaultDownloadDir().c_str());
    QDir().mkpath(dlDir);

    // Pre-allocate ALL strings and argv BEFORE fork() so child executes strictly async-signal-safe POSIX calls.
    QByteArray binBa = targetBin.toUtf8();
    QByteArray dataDirBa = dataDir.toUtf8();
    QByteArray tmpDirBa = tmpDir.toUtf8();
    QByteArray logPathBa = logPath.toUtf8();
    QByteArray sockBa = m_socketPath.toUtf8();
    QByteArray grpBa = m_windowGroup.toUtf8();
    QByteArray widBa = m_windowId.toUtf8();
    QByteArray caBa = caBundle.toUtf8();
    QByteArray dlBa = dlDir.toUtf8();
    QByteArray ldBa = (nativeDir + "/lib:" + nativeDir + "/chromium:/usr/lib/qt4/lib").toUtf8();
    QByteArray wBa = QByteArray::number(m_viewW);
    QByteArray hBa = QByteArray::number(m_viewH);

    bool useSoftware = m_forceSoftwareGpu || m_autoFallbackSoftware;
    std::vector<QByteArray> argStorage;
    argStorage.push_back(binBa);
    if (m_useChromium) {
        argStorage.push_back(QByteArray("--single-process"));
        argStorage.push_back(QByteArray("--no-sandbox"));
        argStorage.push_back(QByteArray("--no-zygote"));
        argStorage.push_back(QByteArray("--ozone-platform=qnx_screen"));
        argStorage.push_back(QByteArray("--user-data-dir=") + profileDir.toUtf8());
        argStorage.push_back(QByteArray("--js-flags=--max-old-space-size=192 --optimize-for-size"));
        argStorage.push_back(QByteArray("--disk-cache-size=67108864"));
        argStorage.push_back(QByteArray("--disable-features=ServiceWorker,NetworkServiceDedicatedThread,MojoIpcz"));
        if (useSoftware) {
            argStorage.push_back(QByteArray("--disable-gpu"));
        } else {
            argStorage.push_back(QByteArray("--use-gl=egl"));
            argStorage.push_back(QByteArray("--ignore-gpu-blocklist"));
        }
        argStorage.push_back(QByteArray("about:blank"));
    }

    std::vector<char*> argv;
    for (size_t i = 0; i < argStorage.size(); ++i) {
        argv.push_back(const_cast<char*>(argStorage[i].constData()));
    }
    argv.push_back(0);

    m_startMs = QDateTime::currentMSecsSinceEpoch();
    pid_t pid = ::fork();
    if (pid == 0) {
        ::chdir(dataDirBa.constData());
        ::setenv("TMPDIR", tmpDirBa.constData(), 1);
        ::setenv("BB10_IPC_SOCKET", sockBa.constData(), 1);
        if (!grpBa.isEmpty()) ::setenv("BB10_WINDOW_GROUP", grpBa.constData(), 1);
        ::setenv("BB10_WINDOW_ID", widBa.constData(), 1);
        ::setenv("QNX_SCREEN_WIDTH", wBa.constData(), 1);
        ::setenv("QNX_SCREEN_HEIGHT", hBa.constData(), 1);
        ::setenv("ESTAGIBROWSER_DOWNLOAD_DIR", dlBa.constData(), 1);
        ::setenv("LD_LIBRARY_PATH", ldBa.constData(), 1);
        if (caExists) {
            ::setenv("SSL_CERT_FILE", caBa.constData(), 1);
            ::setenv("QNX_CA_BUNDLE", caBa.constData(), 1);
        }
        int lfd = ::open(logPathBa.constData(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (lfd >= 0) {
            ::dup2(lfd, 2);
            if (lfd > 2) ::close(lfd);
        }
        ::execv(binBa.constData(), &argv[0]);
        ::_exit(127);
    }

    if (pid < 0) {
        m_crashed = true;
        m_crashMessage = "Falha em fork() ao iniciar o processo do motor.";
        emit stateChanged();
        emit engineCrashed(m_crashMessage);
        return false;
    }

    m_childPid = static_cast<qint64>(pid);
    m_watchdogTimer->start();
    emit stateChanged();
    return true;
}

void EngineSupervisor::stopEngine() {
    m_stopping = true;
    m_watchdogTimer->stop();
    resetClientNotifier();
    if (m_acceptNotifier) {
        m_acceptNotifier->setEnabled(false);
        m_acceptNotifier->deleteLater();
        m_acceptNotifier = 0;
    }
    m_server.closeAll();

    if (m_childPid > 0) {
        pid_t pid = static_cast<pid_t>(m_childPid);
        ::kill(pid, SIGTERM);
        int status = 0;
        bool reaped = false;
        for (int i = 0; i < 15; ++i) {
            if (::waitpid(pid, &status, WNOHANG) > 0) {
                reaped = true;
                break;
            }
            ::usleep(20000);
        }
        if (!reaped) {
            ::kill(pid, SIGKILL);
            ::waitpid(pid, &status, 0);
        }
        m_childPid = -1;
    }
    m_connected = false;
    m_engineRssKb = 0;
    emit stateChanged();
}

void EngineSupervisor::resetClientNotifier() {
    if (m_readNotifier) {
        m_readNotifier->setEnabled(false);
        m_readNotifier->deleteLater();
        m_readNotifier = 0;
    }
}

qint64 EngineSupervisor::nextSeq() {
    return m_seq++;
}

bool EngineSupervisor::sendMessage(const IpcMessage& msg) {
    if (!m_server.hasClient()) return false;
    return m_server.sendLine(IpcProtocol::serializeLine(msg));
}

void EngineSupervisor::onAcceptReady(int /*fd*/) {
    if (m_server.acceptPending()) {
        resetClientNotifier();
        m_readNotifier = new QSocketNotifier(m_server.clientFd(), QSocketNotifier::Read, this);
        connect(m_readNotifier, SIGNAL(activated(int)), this, SLOT(onClientReadable(int)));
        m_connected = true;
        m_crashed = false;
        sendMessage(IpcProtocol::makeHello(
            nextSeq(),
            m_windowGroup.toUtf8().constData(),
            m_windowId.toUtf8().constData(),
            m_viewW,
            m_viewH,
            1.0,
            m_desktopUaDefault,
            m_adblockEnabled));
        emit stateChanged();
    }
}

void EngineSupervisor::onClientReadable(int /*fd*/) {
    std::vector<std::string> lines;
    bool disconnected = false;
    m_server.pollRead(lines, disconnected, 0);

    for (size_t i = 0; i < lines.size(); ++i) {
        IpcMessage msg;
        if (!IpcProtocol::parseLine(lines[i], msg)) continue;

        QString qType = QString::fromUtf8(msg.type.c_str());
        QVariantMap map = jsonObjToVariantMap(msg.payload);

        if (qType == "ready") {
            m_engineMode = map.value("engine_mode", m_engineMode).toString();
            m_gpuBackend = map.value("gpu_backend", m_gpuBackend).toString();
            bool attached = map.value("window_attached", false).toBool();
            emit stateChanged();
            emit engineReady(m_engineMode, m_gpuBackend, attached);
        } else if (qType == "pong") {
            qint64 rss = map.value("rss_kb", 0).toLongLong();
            if (rss > 0) m_engineRssKb = rss;
        } else if (qType == "memory_stats") {
            qint64 rss = map.value("rss_kb", 0).toLongLong();
            if (rss > 0) m_engineRssKb = rss;
        }
        emit messageReceived(qType, static_cast<qint64>(msg.tabId), map);
    }

    if (disconnected && !m_stopping) {
        handleDisconnect("Conexao IPC com o motor foi encerrada inesperadamente.");
    }
}

void EngineSupervisor::onWatchdogTick() {
    if (m_stopping) return;

    if (m_childPid > 0) {
        int status = 0;
        pid_t r = ::waitpid(static_cast<pid_t>(m_childPid), &status, WNOHANG);
        if (r > 0) {
            m_childPid = -1;
            QString reason = WIFSIGNALED(status)
                ? QString("Processo do motor encerrado por sinal %1 (possivel OOM/falha).").arg(WTERMSIG(status))
                : QString("Processo do motor encerrou com codigo %1.").arg(WEXITSTATUS(status));
            handleDisconnect(reason);
            return;
        }
    }

    qint64 uiRss = static_cast<qint64>(MemoryGovernor::readProcessRssKb(static_cast<int64_t>(::getpid())));
    if (m_childPid > 0) {
        qint64 procRss = static_cast<qint64>(MemoryGovernor::readProcessRssKb(static_cast<int64_t>(m_childPid)));
        if (procRss > 0) m_engineRssKb = procRss;
    }

    if (m_connected) {
        sendMessage(IpcProtocol::makePing(nextSeq(), QDateTime::currentMSecsSinceEpoch()));
    }
    emit rssUpdated(uiRss, m_engineRssKb);
}

void EngineSupervisor::handleDisconnect(const QString& reason) {
    resetClientNotifier();
    m_server.closeClient();
    m_connected = false;
    if (m_childPid > 0) {
        int status = 0;
        if (::waitpid(static_cast<pid_t>(m_childPid), &status, WNOHANG) > 0) {
            m_childPid = -1;
        }
    }

    qint64 elapsedMs = QDateTime::currentMSecsSinceEpoch() - m_startMs;
    if (m_useChromium && !m_forceSoftwareGpu && !m_autoFallbackSoftware && elapsedMs < 8000) {
        m_autoFallbackSoftware = true;
        m_gpuBackend = "skia_cpu";
        emit gpuFallbackTriggered();
        startEngine(m_windowGroup, m_windowId, m_viewW, m_viewH,
                    true, m_desktopUaDefault, m_adblockEnabled);
        return;
    }

    m_crashed = true;
    m_crashMessage = reason;
    emit stateChanged();
    emit engineCrashed(reason);
}

QVariantMap EngineSupervisor::jsonObjToVariantMap(const JsonValue& v) {
    QVariantMap out;
    if (!v.isObject()) return out;
    const JsonValue::Object& obj = v.asObject();
    for (JsonValue::Object::const_iterator it = obj.begin(); it != obj.end(); ++it) {
        QString k = QString::fromUtf8(it->first.c_str());
        const JsonValue& val = it->second;
        if (val.isBool()) {
            out.insert(k, val.asBool());
        } else if (val.type() == JsonValue::TypeInt) {
            out.insert(k, static_cast<qlonglong>(val.asInt()));
        } else if (val.type() == JsonValue::TypeDouble) {
            out.insert(k, val.asDouble());
        } else if (val.isString()) {
            out.insert(k, QString::fromUtf8(val.asString().c_str()));
        } else if (val.isArray()) {
            QVariantList lst;
            const JsonValue::Array& arr = val.asArray();
            for (size_t i = 0; i < arr.size(); ++i) {
                lst.append(QString::fromUtf8(arr[i].asString().c_str()));
            }
            out.insert(k, lst);
        }
    }
    return out;
}
