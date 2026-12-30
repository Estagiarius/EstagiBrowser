/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "ForeignViewportController.hpp"

#include <bb/cascades/Application>
#include <bb/cascades/ForeignWindowControl>
#include <bb/cascades/Window>

using namespace bb::cascades;

ForeignViewportController::ForeignViewportController(QObject* parent)
    : QObject(parent),
      m_control(0),
      m_windowId("estagibrowser_viewport"),
      m_boundToWindow(false),
      m_width(720),
      m_height(556) {
    Window* mainWin = Application::instance()->mainWindow();
    if (mainWin) {
        m_windowGroup = mainWin->groupId();
        connect(mainWin, SIGNAL(posted()), this, SLOT(onMainWindowPosted()));
    }
}

void ForeignViewportController::attachControl(ForeignWindowControl* control) {
    m_control = control;
    if (!m_control) return;

    if (!m_windowGroup.isEmpty()) {
        m_control->setWindowGroup(m_windowGroup);
    }
    m_control->setWindowId(m_windowId);

    connect(m_control, SIGNAL(windowAttached(screen_window_t, QString, QString)),
            this, SLOT(onWindowAttached(screen_window_t, QString, QString)));
    connect(m_control, SIGNAL(windowDetached()),
            this, SLOT(onWindowDetached()));
    connect(m_control, SIGNAL(boundToWindowChanged(bool)),
            this, SLOT(onBoundChanged(bool)));
}

void ForeignViewportController::updateViewportSize(int width, int height) {
    if (width <= 0 || height <= 0) return;
    if (m_width == width && m_height == height) return;
    m_width = width;
    m_height = height;
    emit sizeChanged(m_width, m_height);
}

void ForeignViewportController::onMainWindowPosted() {
    Window* mainWin = Application::instance()->mainWindow();
    if (!mainWin) return;
    QString grp = mainWin->groupId();
    if (!grp.isEmpty() && grp != m_windowGroup) {
        m_windowGroup = grp;
        if (m_control) {
            m_control->setWindowGroup(m_windowGroup);
        }
        emit windowGroupChanged(m_windowGroup);
    }
}

void ForeignViewportController::onWindowAttached(screen_window_t /*handle*/,
                                                 const QString& /*group*/,
                                                 const QString& /*id*/) {
    m_boundToWindow = true;
    emit boundChanged(true);
}

void ForeignViewportController::onWindowDetached() {
    m_boundToWindow = false;
    emit boundChanged(false);
}

void ForeignViewportController::onBoundChanged(bool bound) {
    if (m_boundToWindow == bound) return;
    m_boundToWindow = bound;
    emit boundChanged(bound);
}
