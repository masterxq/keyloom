/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include <QDBusServiceWatcher>
#include <QObject>
#include <qqmlintegration.h>

namespace speech
{

/**
 * Dictation through the speech service (io.github.masterxq.Speech1, src/speechservice): it records
 * from the default microphone and recognises. While an utterance is spoken, partial results
 * arrive; the final result follows the pause. Recording ends by itself after some silence.
 */
class SpeechController : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    Q_PROPERTY(qreal level READ level NOTIFY levelChanged)

public:
    enum State {
        Idle,
        Loading,
        Listening,
        Finishing,
        Error,
    };
    Q_ENUM(State)

    explicit SpeechController(QObject *parent = nullptr);
    ~SpeechController() override;

    State state() const
    {
        return m_state;
    }
    bool available() const;
    qreal level() const
    {
        return m_level;
    }
    /// The microphone is open
    bool recording() const
    {
        return m_id != 0 && (m_state == Loading || m_state == Listening);
    }
    QString errorString() const
    {
        return m_error;
    }

    Q_INVOKABLE void start();
    /// Stops recording; the utterance in progress is still recognised.
    Q_INVOKABLE void stop();
    /// Stops recording and drops pending results.
    Q_INVOKABLE void cancel();

    /// Language of the model used by the next start() (ISO 639-1 code).
    void setLanguage(const QString &language);
    QString language() const
    {
        return m_language;
    }

Q_SIGNALS:
    void stateChanged();
    void availableChanged();
    void levelChanged();
    /// Text recognised so far for the utterance in progress (replaces the previous partial result);
    /// empty when no final result will follow.
    void partialResult(const QString &text);
    /// Final text of an utterance.
    void finalResult(const QString &text);

private Q_SLOTS:
    void onState(uint id, const QString &state);
    void onLevel(uint id, double level);
    void onPartial(uint id, const QString &text);
    void onFinal(uint id, const QString &text);
    void onFinished(uint id, const QString &error);

private:
    void setState(State s);
    void setLevel(qreal level);
    void fail(const QString &error);
    void dropPreview();
    void call(const QString &method, uint id);

    State m_state = Idle;
    QString m_error;
    qreal m_level = 0;
    QString m_language = QStringLiteral("de");
    QDBusServiceWatcher m_watcher;
    uint m_id = 0; // recording of the service, 0 until it answered
    bool m_preview = false; // a partial result is shown that no final result has replaced
    int m_request = 0; // answers to earlier requests are not followed
};

} // namespace speech
