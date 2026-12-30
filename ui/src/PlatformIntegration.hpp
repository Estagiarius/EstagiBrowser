/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef ESTAGIBROWSER_UI_PLATFORMINTEGRATION_HPP
#define ESTAGIBROWSER_UI_PLATFORMINTEGRATION_HPP

#include <bb/multimedia/MediaKey>
#include <bb/system/InvokeRequest>
#include <QObject>
#include <QString>

namespace bb {
namespace multimedia { class MediaKeyWatcher; }
namespace platform { class Notification; }
namespace system { class Clipboard; class InvokeManager; }
}

class PlatformIntegration : public QObject {
    Q_OBJECT

public:
    explicit PlatformIntegration(QObject* appObj, QObject* parent = 0);
    virtual ~PlatformIntegration();

    void copyToClipboard(const QString& text);
    QString readFromClipboard() const;

    void openDownloadedFile(const QString& localPath, const QString& mimeType);
    void shareUrl(const QString& url, const QString& title);
    void notifyDownloadComplete(const QString& filename, bool success);

    void setMediaVolumeCaptureEnabled(bool enabled);

signals:
    void externalUrlRequested(const QString& url);
    void lifecycleStateChanged(const QString& state); // "foreground", "background", "asleep"
    void mediaVolumeKeyPressed(int delta);

private slots:
    void onInvoked(const bb::system::InvokeRequest& request);
    void onThumbnail();
    void onFullscreen();
    void onInvisible();
    void onAsleep();
    void onAwake();
    void onVolumeShortPress(bb::multimedia::MediaKey::Type key);

private:
    bb::system::Clipboard* m_clipboard;
    bb::system::InvokeManager* m_invokeManager;
    bb::platform::Notification* m_notification;
    bb::multimedia::MediaKeyWatcher* m_volUpWatcher;
    bb::multimedia::MediaKeyWatcher* m_volDownWatcher;
    bool m_mediaCaptureEnabled;
};

#endif // ESTAGIBROWSER_UI_PLATFORMINTEGRATION_HPP
