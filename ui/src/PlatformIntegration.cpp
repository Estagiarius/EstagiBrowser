/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "PlatformIntegration.hpp"

#include <bb/multimedia/MediaKeyWatcher>
#include <bb/platform/Notification>
#include <bb/system/Clipboard>
#include <bb/system/InvokeManager>
#include <QUrl>

using namespace bb::multimedia;
using namespace bb::platform;
using namespace bb::system;

PlatformIntegration::PlatformIntegration(QObject* appObj, QObject* parent)
    : QObject(parent),
      m_clipboard(new Clipboard(this)),
      m_invokeManager(new InvokeManager(this)),
      m_notification(new Notification(this)),
      m_volUpWatcher(0),
      m_volDownWatcher(0),
      m_mediaCaptureEnabled(false) {
    connect(m_invokeManager, SIGNAL(invoked(const bb::system::InvokeRequest&)),
            this, SLOT(onInvoked(const bb::system::InvokeRequest&)));

    if (appObj) {
        connect(appObj, SIGNAL(thumbnail()), this, SLOT(onThumbnail()));
        connect(appObj, SIGNAL(fullscreen()), this, SLOT(onFullscreen()));
        connect(appObj, SIGNAL(invisible()), this, SLOT(onInvisible()));
        connect(appObj, SIGNAL(asleep()), this, SLOT(onAsleep()));
        connect(appObj, SIGNAL(awake()), this, SLOT(onAwake()));
    }
}

PlatformIntegration::~PlatformIntegration() {}

void PlatformIntegration::copyToClipboard(const QString& text) {
    if (!m_clipboard) return;
    m_clipboard->clear();
    m_clipboard->insert("text/plain", text.toUtf8());
}

QString PlatformIntegration::readFromClipboard() const {
    if (!m_clipboard || !m_clipboard->contains("text/plain")) return "";
    return QString::fromUtf8(m_clipboard->value("text/plain"));
}

void PlatformIntegration::openDownloadedFile(const QString& localPath, const QString& mimeType) {
    if (!m_invokeManager || localPath.isEmpty()) return;
    InvokeRequest req;
    req.setAction("bb.action.VIEW");
    if (!mimeType.isEmpty()) req.setMimeType(mimeType);
    req.setUri(QUrl::fromLocalFile(localPath));
    m_invokeManager->invoke(req);
}

void PlatformIntegration::shareUrl(const QString& url, const QString& title) {
    if (!m_invokeManager || url.isEmpty()) return;
    InvokeRequest req;
    req.setAction("bb.action.SHARE");
    req.setMimeType("text/plain");
    QString payload = title.isEmpty() ? url : (title + "\n" + url);
    req.setData(payload.toUtf8());
    m_invokeManager->invoke(req);
}

void PlatformIntegration::notifyDownloadComplete(const QString& filename, bool success) {
    if (!m_notification) return;
    m_notification->setTitle(success ? "Download concluido" : "Falha no download");
    m_notification->setBody(filename);
    m_notification->notify();
}

void PlatformIntegration::setMediaVolumeCaptureEnabled(bool enabled) {
    if (m_mediaCaptureEnabled == enabled) return;
    m_mediaCaptureEnabled = enabled;
    if (enabled) {
        if (!m_volUpWatcher) {
            m_volUpWatcher = new MediaKeyWatcher(MediaKey::VolumeUp, this);
            connect(m_volUpWatcher, SIGNAL(shortPress(bb::multimedia::MediaKey::Type)),
                    this, SLOT(onVolumeShortPress(bb::multimedia::MediaKey::Type)));
        }
        if (!m_volDownWatcher) {
            m_volDownWatcher = new MediaKeyWatcher(MediaKey::VolumeDown, this);
            connect(m_volDownWatcher, SIGNAL(shortPress(bb::multimedia::MediaKey::Type)),
                    this, SLOT(onVolumeShortPress(bb::multimedia::MediaKey::Type)));
        }
    } else {
        if (m_volUpWatcher) {
            m_volUpWatcher->deleteLater();
            m_volUpWatcher = 0;
        }
        if (m_volDownWatcher) {
            m_volDownWatcher->deleteLater();
            m_volDownWatcher = 0;
        }
    }
}

void PlatformIntegration::onInvoked(const InvokeRequest& request) {
    QString uriStr = request.uri().toString().trimmed();
    if (uriStr.startsWith("http://", Qt::CaseInsensitive) ||
        uriStr.startsWith("https://", Qt::CaseInsensitive)) {
        emit externalUrlRequested(uriStr);
        return;
    }
    if (!request.data().isEmpty()) {
        QString txt = QString::fromUtf8(request.data()).trimmed();
        if (!txt.isEmpty()) {
            emit externalUrlRequested(txt);
        }
    }
}

void PlatformIntegration::onThumbnail() {
    emit lifecycleStateChanged("background");
}

void PlatformIntegration::onFullscreen() {
    emit lifecycleStateChanged("foreground");
}

void PlatformIntegration::onInvisible() {
    emit lifecycleStateChanged("background");
}

void PlatformIntegration::onAsleep() {
    emit lifecycleStateChanged("asleep");
}

void PlatformIntegration::onAwake() {
    emit lifecycleStateChanged("foreground");
}

void PlatformIntegration::onVolumeShortPress(MediaKey::Type key) {
    if (key == MediaKey::VolumeUp) emit mediaVolumeKeyPressed(1);
    else if (key == MediaKey::VolumeDown) emit mediaVolumeKeyPressed(-1);
}
