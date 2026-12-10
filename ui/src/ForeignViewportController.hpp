/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef ESTAGIBROWSER_UI_FOREIGNVIEWPORTCONTROLLER_HPP
#define ESTAGIBROWSER_UI_FOREIGNVIEWPORTCONTROLLER_HPP

#include <QObject>
#include <QString>
#include <screen/screen.h>

namespace bb { namespace cascades { class ForeignWindowControl; } }

class ForeignViewportController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString windowGroup READ windowGroup NOTIFY windowGroupChanged)
    Q_PROPERTY(QString windowId READ windowId CONSTANT)
    Q_PROPERTY(bool boundToWindow READ isBoundToWindow NOTIFY boundChanged)
    Q_PROPERTY(int viewportWidth READ viewportWidth NOTIFY sizeChanged)
    Q_PROPERTY(int viewportHeight READ viewportHeight NOTIFY sizeChanged)

public:
    explicit ForeignViewportController(QObject* parent = 0);

    void attachControl(bb::cascades::ForeignWindowControl* control);

    QString windowGroup() const { return m_windowGroup; }
    QString windowId() const { return m_windowId; }
    bool isBoundToWindow() const { return m_boundToWindow; }
    int viewportWidth() const { return m_width; }
    int viewportHeight() const { return m_height; }

    Q_INVOKABLE void updateViewportSize(int width, int height);

signals:
    void windowGroupChanged(const QString& group);
    void boundChanged(bool bound);
    void sizeChanged(int width, int height);

private slots:
    void onMainWindowPosted();
    void onWindowAttached(screen_window_t handle, const QString& group, const QString& id);
    void onWindowDetached();
    void onBoundChanged(bool bound);

private:
    bb::cascades::ForeignWindowControl* m_control;
    QString m_windowGroup;
    QString m_windowId;
    bool m_boundToWindow;
    int m_width;
    int m_height;
};

#endif // ESTAGIBROWSER_UI_FOREIGNVIEWPORTCONTROLLER_HPP
