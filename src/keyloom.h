/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include <QObject>
#include <QPointer>
#include <qqmlintegration.h>

#include <memory>

class Assist;
class Clipboard;
class Feedback;
class FieldSession;
class InputMethod;
class InputPlugin;
class KeyboardEngine;
class QQuickWindow;
class TestPort;

/**
 * The keyboard: owns the parts and decides when the panel window is shown. The window is shown when a field
 * activates the input method and hidden when it deactivates or the user hides the keyboard; while a field is
 * active, a new report of its text shows a hidden panel again (the compositor decides whether it appears).
 */
class Keyloom : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by the application")

    Q_PROPERTY(FieldSession *session READ session CONSTANT)
    Q_PROPERTY(KeyboardEngine *engine READ engine CONSTANT)
    Q_PROPERTY(Assist *assist READ assist CONSTANT)
    Q_PROPERTY(Clipboard *clipboard READ clipboard CONSTANT)
    Q_PROPERTY(Feedback *feedback READ feedback CONSTANT)

public:
    explicit Keyloom(QObject *parent = nullptr);
    ~Keyloom() override;

    FieldSession *session() const
    {
        return m_session;
    }
    KeyboardEngine *engine() const
    {
        return m_engine;
    }
    Assist *assist() const
    {
        return m_assist;
    }
    Clipboard *clipboard() const
    {
        return m_clipboard;
    }
    Feedback *feedback() const
    {
        return m_feedback;
    }
    InputPlugin *input() const
    {
        return m_input.get();
    }
    QQuickWindow *window() const
    {
        return m_window;
    }
    void setWindow(QQuickWindow *window);

    bool userHidden() const
    {
        return m_userHidden;
    }
    /// Whether a report of the field text shows a panel the user hid (on by default)
    void setShowOnText(bool on)
    {
        m_showOnText = on;
    }

    /// The user hides the keyboard
    Q_INVOKABLE void hide();
    /// Shows the panel for the active field
    Q_INVOKABLE void show();
    Q_INVOKABLE void showSettings();

private Q_SLOTS:
    void compositorVisibilityChanged();

private:
    void panelHidden();

    std::unique_ptr<InputPlugin> m_input;
    FieldSession *m_session;
    Clipboard *m_clipboard;
    Assist *m_assist;
    KeyboardEngine *m_engine;
    Feedback *m_feedback;
    TestPort *m_testPort = nullptr;
    QPointer<QQuickWindow> m_window;
    bool m_userHidden = false;
    bool m_showOnText = true;
};
