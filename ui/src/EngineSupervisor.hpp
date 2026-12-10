/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef ESTAGIBROWSER_UI_ENGINESUPERVISOR_HPP
#define ESTAGIBROWSER_UI_ENGINESUPERVISOR_HPP

#include "estagibrowser/core/IpcProtocol.hpp"
#include "estagibrowser/core/IpcTransport.hpp"

#include <QObject>
#include <QString>
#include <QVariantMap>

class QSocketNotifier;
class QTimer;

class EngineSupervisor : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool engineRunning READ isEngineRunning NOTIFY stateChanged)
    Q_PROPERTY(bool engineConnected READ isEngineConnected NOTIFY stateChanged)
    Q_PROPERTY(bool engineCrashed READ isEngineCrashed NOTIFY stateChanged)
    Q_PROPERTY(QString engineMode READ engineMode NOTIFY stateChanged)
    Q_PROPERTY(QString gpuBackend READ gpuBackend NOTIFY stateChanged)
    Q_PROPERTY(QString crashMessage READ crashMessage NOTIFY stateChanged)

public:
    explicit EngineSupervisor(QObject* parent = 0);
    virtual ~EngineSupervisor();

    bool startEngine(const QString& windowGroup,
                     const QString& windowId,
                     int width,
                     int height,
                     bool forceSoftwareGpu,
                     bool desktopUaDefault,
                     bool adblockEnabled);
    void stopEngine();

    bool sendMessage(const estagibrowser::core::IpcMessage& msg);
    qint64 nextSeq();

    bool isEngineRunning() const { return m_childPid > 0; }
    bool isEngineConnected() const { return m_connected; }
    bool isEngineCrashed() const { return m_crashed; }
    bool isSoftwareFallbackActive() const { return m_autoFallbackSoftware; }
    QString engineMode() const { return m_engineMode; }
    QString gpuBackend() const { return m_gpuBackend; }
    QString crashMessage() const { return m_crashMessage; }
    qint64 childPid() const { return m_childPid; }
    qint64 lastEngineRssKb() const { return m_engineRssKb; }

signals:
    void stateChanged();
    void engineReady(const QString& engineMode, const QString& gpuBackend, bool windowAttached);
    void messageReceived(const QString& type, qint64 tabId, const QVariantMap& payload);
    void engineCrashed(const QString& reason);
    void gpuFallbackTriggered();
    void rssUpdated(qint64 uiRssKb, qint64 engineRssKb);

private slots:
    void onAcceptReady(int fd);
    void onClientReadable(int fd);
    void onWatchdogTick();

private:
    static QString resolveNativeDir();
    static QString resolveDataDir();
    static QVariantMap jsonObjToVariantMap(const estagibrowser::core::JsonValue& v);
    void handleDisconnect(const QString& reason);
    void resetClientNotifier();

    estagibrowser::core::IpcServer m_server;
    QSocketNotifier* m_acceptNotifier;
    QSocketNotifier* m_readNotifier;
    QTimer* m_watchdogTimer;
    qint64 m_childPid;
    qint64 m_seq;
    qint64 m_engineRssKb;
    qint64 m_startMs;
    bool m_connected;
    bool m_crashed;
    bool m_stopping;
    bool m_useChromium;
    bool m_forceSoftwareGpu;
    bool m_autoFallbackSoftware;
    bool m_desktopUaDefault;
    bool m_adblockEnabled;
    int m_viewW;
    int m_viewH;
    QString m_windowGroup;
    QString m_windowId;
    QString m_socketPath;
    QString m_engineMode;
    QString m_gpuBackend;
    QString m_crashMessage;
};

#endif // ESTAGIBROWSER_UI_ENGINESUPERVISOR_HPP
