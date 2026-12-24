/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include "recorder.h"

#include <QDBusContext>
#include <QDBusServiceWatcher>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>

/**
 * io.github.masterxq.Speech1: speech recognition for the programs of the session, one
 * recording at a time. Results go only to the program that started the recording, by
 * signals addressed to it. The service is started by D-Bus on demand and quits after a time
 * without use, which gives back all memory of the model.
 */
class SpeechService : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.masterxq.Speech1")
    /// Languages with an installed model (ISO 639-1 codes)
    Q_PROPERTY(QStringList Languages READ languages)

public:
    explicit SpeechService(QObject *parent = nullptr);
    bool registerService();
    QStringList languages() const;

public Q_SLOTS:
    /**
     * Starts recording and returns the id of the recording. Options: "language" (s), "source"
     * (s, name of the audio source, default: the default microphone), "single" (b, end after
     * the first utterance), "partial" (b, default true), "numbers" (b, numbers as digits,
     * default true).
     */
    Q_SCRIPTABLE uint Start(const QVariantMap &options);
    /// Stops recording; the utterance in progress is still recognised.
    Q_SCRIPTABLE void Stop(uint id);
    /// Stops recording and drops pending results.
    Q_SCRIPTABLE void Cancel(uint id);

Q_SIGNALS:
    // For the introspection; sent addressed to the owner of the recording (tell())
    Q_SCRIPTABLE void StateChanged(uint id, const QString &state); // "loading", "listening", "finishing"
    Q_SCRIPTABLE void Level(uint id, double level);
    Q_SCRIPTABLE void Partial(uint id, const QString &text);
    Q_SCRIPTABLE void Final(uint id, const QString &text);
    Q_SCRIPTABLE void Finished(uint id, const QString &error); // error is empty after a normal end

private:
    bool ownRecording(uint id) const;
    void tell(const QString &signal, const QVariant &value);
    void onStateChanged();

    QDBusServiceWatcher m_owners;
    QTimer m_quitTimer;
    QString m_owner; // unique bus name, empty without a recording
    uint m_id = 0;
    QString m_error; // why the recording ended early
    bool m_starting = false;
    speech::Recorder m_recorder; // last, because it reports until it is gone
};
