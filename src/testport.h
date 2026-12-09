/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>

class Keyloom;
class QLocalServer;
class QQuickWindow;
class QLocalSocket;

/**
 * Test access for automated runs, only when KEYLOOM_TEST_SOCKET names a Unix socket path. One JSON object
 * per line in each direction. Requests: "zustand" (input method state and counters), "log" (events since
 * "ab" ms), "marke", "commit", "preedit", "loeschen" (bytes "vor"/"nach", then "text"), "taste" (key name),
 * "ausblenden", "einblenden", "keyloom_einblenden", "tastatur" (mirror, profile, keys and strip elements in
 * screen coordinates, suggestions, chip, microphone), "ansicht" (view of the panel) and "aktion".
 * The log also holds the panel window: "fenster" (visible, size, interactive region on each change) and
 * "umschalten" (ms from a new layout of the keys to the next frame on screen).
 */
class TestPort : public QObject
{
    Q_OBJECT

public:
    TestPort(Keyloom *keyboard, const QString &path, QObject *parent = nullptr);

    /// The panel window was created
    void watchWindow(QQuickWindow *window);

private:
    QJsonObject handle(const QJsonObject &request);
    QJsonObject keyboardState() const;
    void event(const QString &kind, const QJsonObject &data = {});
    double now() const;

    Keyloom *m_keyboard;
    QLocalServer *m_server;
    QElapsedTimer m_clock;
    QJsonArray m_log;
    bool m_surroundingSeen = false;
    QElapsedTimer m_switch; ///< runs from a new layout of the keys to the next frame
};
