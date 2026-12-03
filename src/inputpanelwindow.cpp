/*
    SPDX-FileCopyrightText: 2025 Devin Lin <devin@kde.org>
    SPDX-FileCopyrightText: 2026 Kristen McWilliam <kristen@kde.org>

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "inputpanelwindow.h"

#include "inputpanelintegration.h"

#include <KSandbox>
#include <QDesktopServices>
#include <QProcess>
#include <QScreen>
#include <qnamespace.h>

InputPanelWindow::InputPanelWindow(QWindow *parent)
    : QQuickWindow{parent}
{
    setFlag(Qt::FramelessWindowHint);

    connect(this, &QWindow::screenChanged, this, &InputPanelWindow::trackScreen);
}

QRect InputPanelWindow::interactiveRegion() const
{
    return m_interactiveRegion;
}

void InputPanelWindow::setInteractiveRegion(QRect interactiveRegion)
{
    if (interactiveRegion == m_interactiveRegion) {
        return;
    }
    m_interactiveRegion = interactiveRegion;
    Q_EMIT interactiveRegionChanged();

    // Set only a part of the window to be interactive
    setMask(QRegion(m_interactiveRegion));
}

bool InputPanelWindow::fillScreen() const
{
    return m_fillScreen;
}

void InputPanelWindow::setFillScreen(bool fillScreen)
{
    if (fillScreen == m_fillScreen) {
        return;
    }
    m_fillScreen = fillScreen;
    trackScreen();
    Q_EMIT fillScreenChanged();
}

void InputPanelWindow::trackScreen()
{
    disconnect(m_screenGeometryConnection);
    if (m_fillScreen && screen()) {
        m_screenGeometryConnection = connect(screen(), &QScreen::geometryChanged, this, &InputPanelWindow::fitToScreen);
    }
    fitToScreen();
}

void InputPanelWindow::fitToScreen()
{
    if (!m_fillScreen || !screen()) {
        return;
    }

    // On Wayland, resizing a hidden window changes its size without emitting widthChanged()/heightChanged().
    // Showing it reports the size only if it differs from the last reported one, so after the screen was
    // rotated and rotated back while the window was hidden, bindings that read the window size can keep a value
    // from the other orientation (the keyboard panel ends up shifted and cut off). The window is therefore
    // resized only while it is visible: when the screen geometry changes, and in showEvent(), which runs after
    // the window became visible and before the platform window is mapped. The size is set as a whole, without
    // an intermediate size made of the new width and the old height.
    if (handle() && !isVisible()) {
        return;
    }
    resize(screen()->size());
}

void InputPanelWindow::showEvent(QShowEvent *event)
{
    fitToScreen();
    QQuickWindow::showEvent(event);
}

void InputPanelWindow::showSettings()
{
    if (KSandbox::isInside()) {
        QProcess::startDetached(QStringLiteral("kcmshell6"), {QStringLiteral("kcm_keyloom")});
    } else {
        QDesktopServices::openUrl(QUrl(QStringLiteral("systemsettings:kcm_keyloom")));
    }
}

bool InputPanelWindow::initInputPanel(InputPanelRole::Role role)
{
    return initInputPanelIntegration(this, role);
}

#include "moc_inputpanelwindow.cpp"
