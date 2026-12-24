/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include "segmenter.h"

#include <QObject>
#include <QPointer>
#include <QString>
#include <QThread>
#include <QTimer>

#include <atomic>
#include <memory>
#include <vector>

class QAudioSource;
class QIODevice;

namespace speech
{

class RecognitionWorker;

struct RecordingOptions {
    QString language = QStringLiteral("de"); // ISO 639-1 code of the model
    QString source; // name of the audio source, empty: the default microphone
    bool single = false; // ends after the first utterance
    bool partial = true; // results while an utterance is spoken
    bool numbers = true; // numbers as digits
};

/**
 * Records from a microphone, cuts the audio into utterances at pauses and recognises them on
 * a worker thread. While an utterance is spoken, partial results are produced from the audio
 * so far; the final result follows the pause. The microphone opens at once; the model loads
 * meanwhile and stays loaded.
 */
class Recorder : public QObject
{
    Q_OBJECT

public:
    enum State {
        Idle,
        Loading, // recording, the model is not there yet
        Listening,
        Finishing, // no longer recording, results are outstanding
    };

    explicit Recorder(QObject *parent = nullptr);
    ~Recorder() override;

    State state() const
    {
        return m_state;
    }
    /// False with the reason in @p error if recording cannot start.
    bool start(const RecordingOptions &options, QString *error);
    /// Stops recording; the utterance in progress is still recognised.
    void stop();
    /// Stops recording and drops pending results.
    void cancel();

    static QString modelDirectory(const QString &language);

Q_SIGNALS:
    void stateChanged();
    void level(double level);
    /// Text recognised so far for the utterance in progress (replaces the previous partial result);
    /// empty when the utterance turned out not to be speech.
    void partialResult(const QString &text);
    /// Final text of an utterance.
    void finalResult(const QString &text);
    /// The model cannot be loaded or the microphone is gone; recording ends.
    void failed(const QString &error);

private:
    void setState(State s);
    void closeMicrophone();
    void onAudio();
    void endUtterance();
    void requestPartial();
    void recognize(int utterance, bool final, std::vector<float> audio);
    void onWorkerResult(int sequence, int utterance, bool final, const QString &text);
    void onModelLoaded(int load, bool ok, const QString &error);
    void microphoneFailed(const QString &error);

    State m_state = Idle;
    RecordingOptions m_options;

    QThread m_thread;
    RecognitionWorker *m_worker = nullptr;
    bool m_modelLoaded = false;
    QString m_loadedLanguage; // language of the model the worker holds or loads
    int m_load = 0; // the last load; reports of older ones are dropped
    bool m_workerBusy = false;

    QAudioSource *m_source = nullptr;
    QPointer<QIODevice> m_device;
    QTimer m_audioTimer; // runs out when the microphone delivers nothing

    Segmenter m_segmenter;
    std::vector<float> m_frameBuffer;
    std::vector<float> m_pending; // utterances recorded while the model loads
    size_t m_lastPartialSize = 0;
    bool m_partialShown = false; // of the utterance in progress
    std::atomic_int m_sequence = 0; // recording; results of older ones are dropped
    int m_utterance = 0;
    int m_finalsOutstanding = 0;
};

} // namespace speech
