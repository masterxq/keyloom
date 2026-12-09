/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "speechcontroller.h"
#include "numbers.h"
#include "transducer.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSource>
#include <QDir>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QMediaDevices>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>

#ifdef __GLIBC__
#include <malloc.h>
#endif

Q_LOGGING_CATEGORY(Speech, "io.github.masterxq.keyloom.speech", QtWarningMsg)

namespace speech
{

namespace
{
constexpr int SampleRate = 16000;
constexpr int FrameSamples = 320; // 20 ms
constexpr int StartFrames = 3; // speech frames that open an utterance
constexpr int EndFrames = 35; // silent frames that close it (700 ms)
constexpr int PrerollSamples = SampleRate * 3 / 10;
constexpr int MaxSegmentSamples = SampleRate * 25;
constexpr int PartialStepSamples = SampleRate; // new audio between partial results
constexpr double MinSpeechRms = 0.004;
constexpr double SpeechOverNoise = 2.5;
// Recording ends after this much silence following the last utterance, or without any speech since the start
constexpr int SilenceAfterSpeechFrames = 4 * SampleRate / FrameSamples;
constexpr int SilenceWithoutSpeechFrames = 8 * SampleRate / FrameSamples;

/// Model output clean-up: no space before punctuation.
QString tidy(QString t)
{
    static const QList<QPair<QString, QString>> fix = {
        {QStringLiteral(" ."), QStringLiteral(".")},
        {QStringLiteral(" ,"), QStringLiteral(",")},
        {QStringLiteral(" ?"), QStringLiteral("?")},
        {QStringLiteral(" !"), QStringLiteral("!")},
        {QStringLiteral(" :"), QStringLiteral(":")},
        {QStringLiteral(" ;"), QStringLiteral(";")},
    };
    for (const auto &f : fix) {
        t.replace(f.first, f.second);
    }
    return t.simplified();
}
} // namespace

/**
 * Runs on its own thread: loads and unloads the model, recognises audio.
 */
class RecognitionWorker : public QObject
{
    Q_OBJECT
public:
    void load(const QString &dir, const QString &language, int threads)
    {
        if (m_model) {
            Q_EMIT loaded(true, QString());
            return;
        }
        m_language = language;
        auto model = std::make_unique<TransducerModel>();
        std::string error;
        if (!model->load(QFile::encodeName(dir).toStdString(), threads, &error)) {
            Q_EMIT loaded(false, QString::fromStdString(error));
            return;
        }
        m_model = std::move(model);
        Q_EMIT loaded(true, QString());
    }

    void unload()
    {
        m_model.reset();
#ifdef __GLIBC__
        // The model weights and the inference buffers are large heap blocks; give the freed
        // memory back to the system instead of keeping it in the allocator.
        malloc_trim(0);
#endif
    }

    void recognize(int sequence, int utterance, bool final, const std::vector<float> &audio)
    {
        QString text;
        if (m_model && !audio.empty()) {
            RecognitionTiming timing;
            text = tidy(QString::fromStdString(m_model->recognize(audio.data(), audio.size(), &timing)));
            // The models write numbers as words
            if (m_language == QLatin1String("de")) {
                text = writeNumbers(text);
            } else if (m_language == QLatin1String("en")) {
                text = writeNumbersEnglish(text);
            }
            qCDebug(Speech) << (final ? "final" : "partial") << audio.size() / double(SampleRate) << "s audio," << timing.encoderMs + timing.decoderMs
                            << "ms:" << text;
        }
        Q_EMIT result(sequence, utterance, final, text);
    }

Q_SIGNALS:
    void loaded(bool ok, const QString &error);
    void result(int sequence, int utterance, bool final, const QString &text);

private:
    std::unique_ptr<TransducerModel> m_model;
    QString m_language;
};

SpeechController::SpeechController(QObject *parent)
    : QObject(parent)
{
    m_worker = new RecognitionWorker;
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(m_worker, &RecognitionWorker::loaded, this, &SpeechController::onModelLoaded, Qt::QueuedConnection);
    connect(m_worker, &RecognitionWorker::result, this, &SpeechController::onWorkerResult, Qt::QueuedConnection);
    m_thread.setObjectName(QStringLiteral("speech"));
    m_thread.start(QThread::LowPriority);

    m_unloadTimer.setSingleShot(true);
    m_unloadTimer.setInterval(90 * 1000);
    connect(&m_unloadTimer, &QTimer::timeout, this, [this] {
        if (m_state == Idle || m_state == Error) {
            QMetaObject::invokeMethod(m_worker, &RecognitionWorker::unload, Qt::QueuedConnection);
            m_modelLoaded = false;
        }
    });
}

SpeechController::~SpeechController()
{
    cancel();
    m_thread.quit();
    m_thread.wait();
}

void SpeechController::setUnloadDelay(int seconds)
{
    m_unloadTimer.setInterval(seconds * 1000);
}

void SpeechController::setLanguage(const QString &language)
{
    if (m_language == language) {
        return;
    }
    if (m_state == Listening || m_state == Loading || m_state == Finishing) {
        cancel();
    }
    const bool before = available();
    m_language = language;
    if (before != available()) {
        Q_EMIT availableChanged();
    }
}

QString SpeechController::modelDirectory() const
{
    const QString rel = QStringLiteral("keyloom/speech/") + m_language;
    const QString dir = QStandardPaths::locate(QStandardPaths::GenericDataLocation, rel, QStandardPaths::LocateDirectory);
    return dir;
}

bool SpeechController::available() const
{
    return !modelDirectory().isEmpty();
}

void SpeechController::setState(State s)
{
    if (m_state != s) {
        m_state = s;
        Q_EMIT stateChanged();
        if (s == Error) {
            // The error is shown for a moment, then the controller is ready again
            QTimer::singleShot(3000, this, [this] {
                if (m_state == Error) {
                    setState(Idle);
                }
            });
        }
    }
}

void SpeechController::start()
{
    if (m_state == Listening || m_state == Loading) {
        return;
    }
    const QString dir = modelDirectory();
    if (dir.isEmpty()) {
        m_error = QStringLiteral("no speech model installed");
        setState(Error);
        return;
    }
    m_unloadTimer.stop();
    m_stopRequested = false;
    m_inSpeech = false;
    m_speechFrames = 0;
    m_silenceFrames = 0;
    m_quietFrames = 0;
    m_heardSpeech = false;
    m_noise = -1;
    m_segment.clear();
    m_preroll.clear();
    m_pending.clear();
    m_frameBuffer.clear();
    m_lastPartialSize = 0;
    ++m_sequence;

    QAudioFormat format;
    format.setSampleRate(SampleRate);
    format.setChannelCount(1);
    format.setSampleFormat(QAudioFormat::Int16);
    const QAudioDevice device = QMediaDevices::defaultAudioInput();
    if (device.isNull()) {
        m_error = QStringLiteral("no microphone");
        setState(Error);
        return;
    }
    m_source = new QAudioSource(device, format, this);
    m_source->setBufferSize(SampleRate / 5 * 2); // 200 ms
    m_device = m_source->start();
    if (!m_device) {
        m_error = QStringLiteral("cannot open the microphone");
        delete m_source;
        m_source = nullptr;
        setState(Error);
        return;
    }
    connect(m_device, &QIODevice::readyRead, this, &SpeechController::onAudio);

    if (m_modelLoaded && m_loadedLanguage != m_language) {
        QMetaObject::invokeMethod(m_worker, &RecognitionWorker::unload, Qt::QueuedConnection);
        m_modelLoaded = false;
    }
    if (m_modelLoaded) {
        setState(Listening);
    } else {
        setState(Loading);
        m_loadedLanguage = m_language;
        // With two big and several little cores the encoder is fastest on two threads;
        // more threads put work on the little cores, which then hold the big ones up.
        const int threads = std::min(QThread::idealThreadCount(), 2);
        QMetaObject::invokeMethod(
            m_worker,
            [this, dir, language = m_language, threads] {
                m_worker->load(dir, language, threads);
            },
            Qt::QueuedConnection);
    }
}

void SpeechController::onModelLoaded(bool ok, const QString &error)
{
    if (!ok) {
        qCWarning(Speech) << "cannot load speech model:" << error;
        m_error = error;
        cancel();
        setState(Error);
        return;
    }
    m_modelLoaded = true;
    if (m_state == Loading) {
        setState(m_stopRequested ? Finishing : Listening);
    }
    // Utterances recorded while loading
    if (!m_pending.empty()) {
        std::vector<float> audio;
        audio.swap(m_pending);
        ++m_finalsOutstanding;
        m_workerBusy = true;
        const int seq = m_sequence;
        const int utt = ++m_utterance;
        QMetaObject::invokeMethod(
            m_worker,
            [this, seq, utt, audio = std::move(audio)] {
                m_worker->recognize(seq, utt, true, audio);
            },
            Qt::QueuedConnection);
    }
    if (m_stopRequested && !m_source && m_finalsOutstanding == 0 && m_segment.empty()) {
        setState(Idle);
        m_unloadTimer.start();
    }
}

void SpeechController::stop()
{
    if (m_state != Listening && m_state != Loading) {
        return;
    }
    m_stopRequested = true;
    if (m_source) {
        m_source->stop();
        m_source->deleteLater();
        m_source = nullptr;
    }
    if (m_inSpeech || !m_segment.empty()) {
        finishSegment();
    }
    if (m_finalsOutstanding == 0 && m_pending.empty()) {
        setState(Idle);
        m_unloadTimer.start();
    } else {
        setState(Finishing);
    }
    m_level = 0;
    Q_EMIT levelChanged();
}

void SpeechController::cancel()
{
    if (m_source) {
        m_source->stop();
        m_source->deleteLater();
        m_source = nullptr;
    }
    ++m_sequence; // results of earlier utterances are dropped
    m_finalsOutstanding = 0;
    m_segment.clear();
    m_pending.clear();
    m_inSpeech = false;
    if (m_state != Error) {
        setState(Idle);
    }
    m_unloadTimer.start();
}

void SpeechController::onAudio()
{
    if (!m_device) {
        return;
    }
    const QByteArray data = m_device->readAll();
    const auto *pcm = reinterpret_cast<const int16_t *>(data.constData());
    const int n = int(data.size() / 2);
    double peak = 0;
    for (int i = 0; i < n; ++i) {
        const float v = pcm[i] / 32768.0f;
        m_frameBuffer.push_back(v);
        peak = std::max(peak, double(std::abs(v)));
        if (int(m_frameBuffer.size()) == FrameSamples) {
            processFrame(m_frameBuffer.data(), FrameSamples);
            m_frameBuffer.clear();
        }
    }
    m_level = std::min(1.0, std::sqrt(peak) * 1.2);
    Q_EMIT levelChanged();
}

void SpeechController::processFrame(const float *frame, int n)
{
    double sum = 0;
    for (int i = 0; i < n; ++i) {
        sum += double(frame[i]) * frame[i];
    }
    const double rms = std::sqrt(sum / n);
    if (m_noise < 0) {
        m_noise = std::max(rms, 1e-4);
    }
    const bool speech = rms > std::max(MinSpeechRms, m_noise * SpeechOverNoise);
    if (!speech) {
        // Noise floor follows quiet frames slowly, drops quickly
        m_noise = rms < m_noise ? 0.7 * m_noise + 0.3 * rms : 0.98 * m_noise + 0.02 * rms;
    }

    if (!m_inSpeech) {
        ++m_quietFrames;
        if (m_quietFrames >= (m_heardSpeech ? SilenceAfterSpeechFrames : SilenceWithoutSpeechFrames)) {
            QMetaObject::invokeMethod(this, &SpeechController::stop, Qt::QueuedConnection);
            m_quietFrames = 0;
            return;
        }
        m_preroll.insert(m_preroll.end(), frame, frame + n);
        if (int(m_preroll.size()) > PrerollSamples) {
            m_preroll.erase(m_preroll.begin(), m_preroll.end() - PrerollSamples);
        }
        m_speechFrames = speech ? m_speechFrames + 1 : 0;
        if (m_speechFrames >= StartFrames) {
            startSegment();
        }
        return;
    }

    m_segment.insert(m_segment.end(), frame, frame + n);
    m_silenceFrames = speech ? 0 : m_silenceFrames + 1;
    if (m_silenceFrames >= EndFrames || int(m_segment.size()) >= MaxSegmentSamples) {
        finishSegment();
        return;
    }
    if (m_segment.size() >= m_lastPartialSize + PartialStepSamples) {
        requestPartial();
    }
}

void SpeechController::startSegment()
{
    m_inSpeech = true;
    m_heardSpeech = true;
    m_quietFrames = 0;
    ++m_utterance;
    m_silenceFrames = 0;
    m_segment = m_preroll;
    m_preroll.clear();
    m_lastPartialSize = 0;
}

void SpeechController::finishSegment()
{
    m_inSpeech = false;
    m_quietFrames = m_silenceFrames;
    m_speechFrames = 0;
    std::vector<float> audio;
    audio.swap(m_segment);
    // Drop the trailing silence beyond 300 ms
    const size_t keep = size_t(std::max(0, m_silenceFrames - 15)) * FrameSamples;
    if (keep < audio.size()) {
        audio.resize(audio.size() - keep);
    }
    m_silenceFrames = 0;
    if (audio.size() < size_t(SampleRate / 4)) {
        return;
    }
    if (!m_modelLoaded) {
        // Recognised as one piece once the model is there
        if (!m_pending.empty()) {
            m_pending.insert(m_pending.end(), SampleRate / 5, 0.0f);
        }
        m_pending.insert(m_pending.end(), audio.begin(), audio.end());
        return;
    }
    ++m_finalsOutstanding;
    m_workerBusy = true;
    const int seq = m_sequence;
    const int utt = m_utterance;
    QMetaObject::invokeMethod(
        m_worker,
        [this, seq, utt, audio = std::move(audio)] {
            m_worker->recognize(seq, utt, true, audio);
        },
        Qt::QueuedConnection);
}

void SpeechController::requestPartial()
{
    if (!m_modelLoaded || m_workerBusy) {
        return;
    }
    m_lastPartialSize = m_segment.size();
    m_workerBusy = true;
    const int seq = m_sequence;
    const int utt = m_utterance;
    std::vector<float> audio = m_segment;
    QMetaObject::invokeMethod(
        m_worker,
        [this, seq, utt, audio = std::move(audio)] {
            m_worker->recognize(seq, utt, false, audio);
        },
        Qt::QueuedConnection);
}

void SpeechController::onWorkerResult(int sequence, int utterance, bool final, const QString &text)
{
    m_workerBusy = false;
    if (sequence != m_sequence) {
        return;
    }
    if (final) {
        m_finalsOutstanding = std::max(0, m_finalsOutstanding - 1);
        Q_EMIT finalResult(text);
        if (m_state == Finishing && m_finalsOutstanding == 0 && m_pending.empty()) {
            setState(Idle);
            m_unloadTimer.start();
        }
    } else if (m_inSpeech && utterance == m_utterance) {
        Q_EMIT partialResult(text);
    }
}

} // namespace speech

#include "speechcontroller.moc"
