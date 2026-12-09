/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include <QObject>
#include <QStringList>
#include <QTimer>
#include <qqmlintegration.h>

/**
 * Clipboard as the keyboard offers it: the text copied last (for the chip in the strip, for a limited
 * time after it changed), the history of Klipper (org.kde.klipper on the session bus) and whether the
 * screen is locked (org.freedesktop.ScreenSaver). Without the screen saver service the screen counts as
 * locked, so the clipboard never shows on a lock screen. Without Klipper there is no history; the chip and
 * pasting use the clipboard directly (data control protocol).
 */
class Clipboard : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by the keyboard")

    Q_PROPERTY(QStringList history READ history NOTIFY historyChanged)
    Q_PROPERTY(bool historyAvailable READ historyAvailable NOTIFY historyChanged)
    Q_PROPERTY(bool locked READ locked NOTIFY lockedChanged)
    Q_PROPERTY(bool hasText READ hasText NOTIFY changed)

public:
    static constexpr int HistorySize = 5;

    explicit Clipboard(QObject *parent = nullptr);

    QStringList history() const
    {
        return m_history;
    }
    bool historyAvailable() const
    {
        return m_historyAvailable;
    }
    bool locked() const
    {
        return m_locked;
    }
    bool hasText() const
    {
        return !m_text.isEmpty();
    }
    QString text() const
    {
        return m_text;
    }
    /// Copied text that is still new (the time since it was copied has not run out)
    bool fresh() const
    {
        return m_fresh;
    }
    /// Copied by a password manager
    bool secret() const
    {
        return m_secret;
    }
    int freshCount() const
    {
        return m_freshCount;
    }

    /// Makes @p text the clipboard content
    Q_INVOKABLE void setText(const QString &text);
    /// Asks the screen saver whether the screen is locked
    void checkLocked();

public Q_SLOTS:
    void refreshHistory();

Q_SIGNALS:
    void changed();
    void historyChanged();
    void lockedChanged();

private Q_SLOTS:
    void setLocked(bool locked);

private:
    void read();

    QString m_text;
    bool m_secret = false;
    bool m_fresh = false;
    int m_freshCount = 0;
    QTimer m_freshTimer;
    QStringList m_history;
    bool m_historyAvailable = false;
    bool m_locked = true;
};
