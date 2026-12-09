/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "clipboard.h"

#include <KSystemClipboard>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QMimeData>

namespace
{
const QString KlipperService = QStringLiteral("org.kde.klipper");
const QString KlipperPath = QStringLiteral("/klipper");
const QString KlipperInterface = QStringLiteral("org.kde.klipper.klipper");
const QString ScreenSaverService = QStringLiteral("org.freedesktop.ScreenSaver");
const QString ScreenSaverPath = QStringLiteral("/ScreenSaver");
const QString ScreenSaverInterface = QStringLiteral("org.freedesktop.ScreenSaver");
// Mime type password managers set on copied secrets (value "secret"); Klipper does not keep such entries
const QString PasswordManagerHint = QStringLiteral("x-kde-passwordManagerHint");
// How long copied text is offered in the strip
constexpr int FreshMs = 2 * 60 * 1000;
}

Clipboard::Clipboard(QObject *parent)
    : QObject(parent)
{
    m_freshTimer.setSingleShot(true);
    const int ttl = qEnvironmentVariableIntValue("KEYLOOM_CHIP_TTL_MS");
    m_freshTimer.setInterval(ttl > 0 ? ttl : FreshMs);
    connect(&m_freshTimer, &QTimer::timeout, this, [this] {
        m_fresh = false;
        Q_EMIT changed();
    });

    connect(KSystemClipboard::instance(), &KSystemClipboard::changed, this, [this](QClipboard::Mode mode) {
        if (mode == QClipboard::Clipboard) {
            read();
        }
    });
    // Present content is not new
    const QMimeData *data = KSystemClipboard::instance()->mimeData(QClipboard::Clipboard);
    if (data && data->hasText()) {
        m_text = data->text();
        m_secret = data->data(PasswordManagerHint) == "secret";
    }

    auto bus = QDBusConnection::sessionBus();
    bus.connect(KlipperService, KlipperPath, KlipperInterface, QStringLiteral("clipboardHistoryUpdated"), this, SLOT(refreshHistory()));
    bus.connect(ScreenSaverService, ScreenSaverPath, ScreenSaverInterface, QStringLiteral("ActiveChanged"), this, SLOT(setLocked(bool)));
    checkLocked();
}

void Clipboard::read()
{
    const QMimeData *data = KSystemClipboard::instance()->mimeData(QClipboard::Clipboard);
    const QString text = data && data->hasText() ? data->text() : QString();
    if (text.isEmpty()) {
        if (!m_text.isEmpty()) {
            m_text.clear();
            m_fresh = false;
            m_freshTimer.stop();
            Q_EMIT changed();
        }
        return;
    }
    // Klipper restores the content when the application that owned it exits: same text, not new
    if (text == m_text) {
        return;
    }
    m_text = text;
    m_secret = data->data(PasswordManagerHint) == "secret";
    m_fresh = true;
    ++m_freshCount;
    m_freshTimer.start();
    Q_EMIT changed();
}

void Clipboard::refreshHistory()
{
    auto msg = QDBusMessage::createMethodCall(KlipperService, KlipperPath, KlipperInterface, QStringLiteral("getClipboardHistoryMenu"));
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg, 1000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<QStringList> reply = *w;
        QStringList history;
        if (reply.isValid()) {
            for (const QString &s : reply.value()) {
                if (!s.trimmed().isEmpty()) {
                    history.append(s);
                }
                if (history.size() == HistorySize) {
                    break;
                }
            }
        }
        const bool available = reply.isValid();
        if (history != m_history || available != m_historyAvailable) {
            m_history = history;
            m_historyAvailable = available;
            Q_EMIT historyChanged();
        }
    });
}

void Clipboard::setText(const QString &text)
{
    // Klipper takes it into the history itself
    auto *data = new QMimeData;
    data->setText(text);
    KSystemClipboard::instance()->setMimeData(data, QClipboard::Clipboard);
}

void Clipboard::checkLocked()
{
    auto msg = QDBusMessage::createMethodCall(ScreenSaverService, ScreenSaverPath, ScreenSaverInterface, QStringLiteral("GetActive"));
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg, 1000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<bool> reply = *w;
        // Unknown counts as locked
        setLocked(!reply.isValid() || reply.value());
    });
}

void Clipboard::setLocked(bool locked)
{
    if (locked != m_locked) {
        m_locked = locked;
        Q_EMIT lockedChanged();
    }
}

#include "moc_clipboard.cpp"
