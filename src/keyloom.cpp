/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "keyloom.h"

#include "assist/assist.h"
#include "assist/clipboard.h"
#include "core/fieldsession.h"
#include "feedback.h"
#include "inputmethod_p.h"
#include "inputplugin.h"
#include "keyboard/keyboardengine.h"
#include "testport.h"

#include <KSandbox>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDesktopServices>
#include <QProcess>
#include <QQuickWindow>
#include <QUrl>

Q_GLOBAL_STATIC(InputMethod, s_im)

namespace
{
const QString KWinService = QStringLiteral("org.kde.KWin");
const QString VirtualKeyboardPath = QStringLiteral("/VirtualKeyboard");
const QString VirtualKeyboardInterface = QStringLiteral("org.kde.kwin.VirtualKeyboard");
}

Keyloom::Keyloom(QObject *parent)
    : QObject(parent)
    , m_input(std::make_unique<InputPlugin>(&(*s_im)))
    , m_session(new FieldSession(m_input.get(), this))
    , m_clipboard(new Clipboard(this))
    , m_assist(new Assist(m_session, m_clipboard, this))
    , m_engine(new KeyboardEngine(m_session, m_assist, this))
    , m_feedback(new Feedback(this))
{
    connect(m_input.get(), &InputPlugin::contextChanged, this, [this] {
        if (m_input->hasContext()) {
            m_userHidden = false;
            show();
        } else if (m_window) {
            m_window->setVisible(false);
            panelHidden();
        }
    });
    connect(m_input.get(), &InputPlugin::surroundingTextChanged, this, [this] {
        if (m_input->hasContext() && m_window && !m_window->isVisible() && m_showOnText) {
            show();
        }
    });

    // The compositor hides the panel on its own (navigation bar of Plasma Mobile)
    QDBusConnection::sessionBus()
        .connect(KWinService, VirtualKeyboardPath, VirtualKeyboardInterface, QStringLiteral("visibleChanged"), this, SLOT(compositorVisibilityChanged()));

    const QString socket = qEnvironmentVariable("KEYLOOM_TEST_SOCKET");
    if (!socket.isEmpty()) {
        m_testPort = new TestPort(this, socket, this);
    }
}

Keyloom::~Keyloom() = default;

void Keyloom::setWindow(QQuickWindow *window)
{
    m_window = window;
    if (m_testPort) {
        m_testPort->watchWindow(window);
    }
    connect(window, &QWindow::visibleChanged, this, [this](bool visible) {
        if (!visible) {
            panelHidden();
        }
    });
}

void Keyloom::compositorVisibilityChanged()
{
    auto msg = QDBusMessage::createMethodCall(KWinService, VirtualKeyboardPath, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
    msg << VirtualKeyboardInterface << QStringLiteral("visible");
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg, 1000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<QDBusVariant> reply = *w;
        if (reply.isValid() && !reply.value().variant().toBool()) {
            panelHidden();
        }
    });
}

void Keyloom::panelHidden()
{
    m_engine->setView(QStringLiteral("keys"));
    m_assist->panelHidden();
}

void Keyloom::hide()
{
    m_userHidden = true;
    if (m_window) {
        m_window->setVisible(false);
    }
    panelHidden();
}

void Keyloom::show()
{
    if (!m_window || !m_input->hasContext()) {
        return;
    }
    m_userHidden = false;
    m_window->setVisible(true);
}

void Keyloom::showSettings()
{
    if (KSandbox::isInside()) {
        QProcess::startDetached(QStringLiteral("kcmshell6"), {QStringLiteral("kcm_keyloom")});
    } else {
        QDesktopServices::openUrl(QUrl(QStringLiteral("systemsettings:kcm_keyloom")));
    }
}

#include "moc_keyloom.cpp"
