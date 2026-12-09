/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include <QObject>
#include <QPointer>
#include <QThread>
#include <QTimer>
#include <qqmlintegration.h>

#include <memory>
#include <vector>

class QAudioSource;
class QIODevice;

namespace speech
{

class RecognitionWorker;

/**
 * Dictation: records from the default microphone, cuts the audio into utterances at pauses
 * (energy based voice activity detection with an adaptive noise floor) and recognises them
 * on a worker thread. While an utterance is spoken, partial results are produced from the
 * audio so far; the final result follows the pause. The model is loaded when listening starts
 * and released after a period without use.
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
        return m_source != nullptr;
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

    /// Seconds without use after which the model is unloaded.
    void setUnloadDelay(int seconds);

    /// Language of the model used by the next start() (ISO 639-1 code); a model of another language is unloaded.
    void setLanguage(const QString &language);
    QString language() const
    {
        return m_language;
    }

Q_SIGNALS:
    void stateChanged();
    void availableChanged();
    void levelChanged();
    /// Text recognised so far for the utterance in progress (replaces the previous partial result).
    void partialResult(const QString &text);
    /// Final text of an utterance.
    void finalResult(const QString &text);

private:
    void setState(State s);
    void onAudio();
    void processFrame(const float *frame, int n);
    void startSegment();
    void finishSegment();
    void requestPartial();
    void onWorkerResult(int sequence, int utterance, bool final, const QString &text);
    void onModelLoaded(bool ok, const QString &error);
    QString modelDirectory() const;

    State m_state = Idle;
    QString m_error;
    qreal m_level = 0;

    QThread m_thread;
    RecognitionWorker *m_worker = nullptr;
    bool m_modelLoaded = false;
    QString m_language = QStringLiteral("de");
    QString m_loadedLanguage; // language of the model the worker holds
    bool m_workerBusy = false;
    QTimer m_unloadTimer;

    QAudioSource *m_source = nullptr;
    QPointer<QIODevice> m_device;

    // Segmentation
    std::vector<float> m_preroll; // recent audio before speech starts
    std::vector<float> m_segment; // current utterance
    std::vector<float> m_pending; // utterances recorded while the model loads
    std::vector<float> m_frameBuffer;
    bool m_inSpeech = false;
    int m_speechFrames = 0;
    int m_silenceFrames = 0;
    int m_quietFrames = 0; // frames outside of utterances since the last one or the start
    bool m_heardSpeech = false;
    double m_noise = -1;
    size_t m_lastPartialSize = 0;
    int m_sequence = 0; // listening session; results of older sessions are dropped
    int m_utterance = 0; // utterance within the session
    int m_finalsOutstanding = 0;
    bool m_stopRequested = false;
};

} // namespace speech
