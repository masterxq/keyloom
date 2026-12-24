/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "recorder.h"
#include "speech/numbers.h"
#include "speech/transducer.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSource>
#include <QFile>
#include <QLoggingCategory>
#include <QMediaDevices>
#include <QStandardPaths>

#include <algorithm>
#include <cmath>
#include <utility>

#ifdef __GLIBC__
#include <malloc.h>
#endif

Q_LOGGING_CATEGORY(Speech, "io.github.masterxq.keyloom.speech", QtWarningMsg)

namespace speech
{

namespace
{
constexpr int SampleRate = Segmenter::SampleRate;
constexpr int PartialStepSamples = SampleRate; // new audio between partial results
constexpr int AudioTimeout = 5000; // ms without audio after which the microphone counts as gone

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

QAudioDevice findSource(const QString &name)
{
    if (name.isEmpty()) {
        return QMediaDevices::defaultAudioInput();
    }
    const QList<QAudioDevice> devices = QMediaDevices::audioInputs();
    for (const QAudioDevice &d : devices) {
        if (QString::fromUtf8(d.id()) == name) {
            return d;
        }
    }
    for (const QAudioDevice &d : devices) {
        qCDebug(Speech) << "audio source" << d.id() << d.description();
    }
    return {};
}
} // namespace

/**
 * Runs on its own thread: loads the model, recognises audio.
 */
class RecognitionWorker : public QObject
{
    Q_OBJECT
public:
    /// @p current is the number of the current recording; audio of older ones is not recognised.
    explicit RecognitionWorker(const std::atomic_int &current)
        : m_current(current)
    {
    }

    void load(int load, const QString &language, int threads)
    {
        if (m_model) {
            m_model.reset();
#ifdef __GLIBC__
            // The weights are large heap blocks; give them back before the next model comes
            malloc_trim(0);
#endif
        }
        auto model = std::make_unique<TransducerModel>();
        std::string error;
        if (!model->load(QFile::encodeName(Recorder::modelDirectory(language)).toStdString(), threads, &error)) {
            Q_EMIT loaded(load, false, QString::fromStdString(error));
            return;
        }
        m_model = std::move(model);
        Q_EMIT loaded(load, true, QString());
    }

    void recognize(int sequence, int utterance, bool final, const RecordingOptions &options, const std::vector<float> &audio)
    {
        QString text;
        if (m_model && !audio.empty() && sequence == m_current) {
            RecognitionTiming timing;
            text = tidy(QString::fromStdString(m_model->recognize(audio.data(), audio.size(), &timing)));
            // The models write numbers as words
            if (options.numbers && options.language == QLatin1String("de")) {
                text = writeNumbers(text);
            } else if (options.numbers && options.language == QLatin1String("en")) {
                text = writeNumbersEnglish(text);
            }
            qCDebug(Speech) << (final ? "final" : "partial") << audio.size() / double(SampleRate) << "s audio," << timing.encoderMs + timing.decoderMs << "ms";
        }
        Q_EMIT result(sequence, utterance, final, text);
    }

Q_SIGNALS:
    void loaded(int load, bool ok, const QString &error);
    void result(int sequence, int utterance, bool final, const QString &text);

private:
    const std::atomic_int &m_current;
    std::unique_ptr<TransducerModel> m_model;
};

Recorder::Recorder(QObject *parent)
    : QObject(parent)
{
    m_worker = new RecognitionWorker(m_sequence);
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(m_worker, &RecognitionWorker::loaded, this, &Recorder::onModelLoaded, Qt::QueuedConnection);
    connect(m_worker, &RecognitionWorker::result, this, &Recorder::onWorkerResult, Qt::QueuedConnection);
    m_thread.setObjectName(QStringLiteral("speech"));
    m_thread.start(QThread::LowPriority);

    m_audioTimer.setSingleShot(true);
    m_audioTimer.setInterval(AudioTimeout);
    connect(&m_audioTimer, &QTimer::timeout, this, [this] {
        microphoneFailed(QStringLiteral("no audio from the microphone"));
    });
}

Recorder::~Recorder()
{
    cancel();
    m_thread.quit();
    m_thread.wait();
}

QString Recorder::modelDirectory(const QString &language)
{
    return QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("keyloom/speech/") + language, QStandardPaths::LocateDirectory);
}

void Recorder::setState(State s)
{
    if (m_state != s) {
        m_state = s;
        Q_EMIT stateChanged();
    }
}

bool Recorder::start(const RecordingOptions &options, QString *error)
{
    cancel();
    if (options.language.isEmpty() || options.language.startsWith(QLatin1Char('.')) || options.language.contains(QLatin1Char('/'))
        || modelDirectory(options.language).isEmpty()) {
        *error = QStringLiteral("no speech model installed");
        return false;
    }
    m_options = options;
    m_segmenter.reset();
    m_frameBuffer.clear();
    m_lastPartialSize = 0;

    QAudioFormat format;
    format.setSampleRate(SampleRate);
    format.setChannelCount(1);
    format.setSampleFormat(QAudioFormat::Int16);
    const QAudioDevice device = findSource(options.source);
    if (device.isNull()) {
        *error = QStringLiteral("no microphone");
        return false;
    }
    m_source = new QAudioSource(device, format, this);
    m_source->setBufferSize(SampleRate / 5 * 2); // 200 ms
    m_device = m_source->start();
    if (!m_device) {
        *error = QStringLiteral("cannot open the microphone");
        delete m_source;
        m_source = nullptr;
        return false;
    }
    connect(m_device, &QIODevice::readyRead, this, &Recorder::onAudio);
    connect(
        m_source,
        &QAudioSource::stateChanged,
        this,
        [this, source = m_source](QtAudio::State state) {
            if (state == QtAudio::StoppedState && source == m_source) {
                microphoneFailed(QStringLiteral("the microphone is gone"));
            }
        },
        Qt::QueuedConnection);
    m_audioTimer.start();

    if (m_loadedLanguage != options.language) {
        m_modelLoaded = false;
        m_loadedLanguage = options.language;
        // With two big and several little cores the encoder is fastest on two threads;
        // more threads put work on the little cores, which then hold the big ones up.
        const int threads = std::min(QThread::idealThreadCount(), 2);
        QMetaObject::invokeMethod(
            m_worker,
            [worker = m_worker, load = ++m_load, language = options.language, threads] {
                worker->load(load, language, threads);
            },
            Qt::QueuedConnection);
    }
    setState(m_modelLoaded ? Listening : Loading);
    return true;
}

void Recorder::onModelLoaded(int load, bool ok, const QString &error)
{
    if (load != m_load) {
        return;
    }
    if (!ok) {
        qCWarning(Speech) << "cannot load speech model:" << error;
        m_loadedLanguage.clear();
        if (m_state != Idle) {
            Q_EMIT failed(error);
        }
        cancel();
        return;
    }
    m_modelLoaded = true;
    if (m_state == Loading) {
        setState(Listening);
    }
    // Utterances recorded while loading
    if (!m_pending.empty()) {
        std::vector<float> audio;
        audio.swap(m_pending);
        recognize(++m_utterance, true, std::move(audio));
    } else if (m_state == Finishing && m_finalsOutstanding == 0) {
        setState(Idle);
    }
}

void Recorder::microphoneFailed(const QString &error)
{
    if (!m_source) {
        return;
    }
    qCWarning(Speech) << error;
    Q_EMIT failed(error);
    stop();
}

void Recorder::closeMicrophone()
{
    m_audioTimer.stop();
    if (QAudioSource *source = std::exchange(m_source, nullptr)) {
        m_device = nullptr;
        if (source->state() == QtAudio::StoppedState) {
            // The audio source of the system is gone. Qt 6.11 with PipeWire crashes when such an
            // object is destroyed, so it stays until the process ends.
            source->setParent(nullptr);
        } else {
            source->stop();
            source->deleteLater();
        }
        Q_EMIT level(0);
    }
}

void Recorder::stop()
{
    if (m_state != Listening && m_state != Loading) {
        return;
    }
    closeMicrophone();
    if (m_segmenter.inSpeech()) {
        endUtterance();
    }
    setState(m_finalsOutstanding == 0 && m_pending.empty() ? Idle : Finishing);
}

void Recorder::cancel()
{
    closeMicrophone();
    ++m_sequence; // results of earlier utterances are dropped
    m_finalsOutstanding = 0;
    m_pending.clear();
    m_segmenter.reset();
    m_partialShown = false;
    setState(Idle);
}

void Recorder::onAudio()
{
    if (!m_device) {
        return;
    }
    const QByteArray data = m_device->readAll();
    if (!data.isEmpty()) {
        m_audioTimer.start();
    }
    const auto *pcm = reinterpret_cast<const int16_t *>(data.constData());
    const int n = int(data.size() / 2);
    double peak = 0;
    for (int i = 0; i < n; ++i) {
        const float v = pcm[i] / 32768.0f;
        m_frameBuffer.push_back(v);
        peak = std::max(peak, double(std::abs(v)));
        if (int(m_frameBuffer.size()) < Segmenter::FrameSamples) {
            continue;
        }
        const Segmenter::Event event = m_segmenter.process(m_frameBuffer.data());
        m_frameBuffer.clear();
        switch (event) {
        case Segmenter::Started:
            ++m_utterance;
            m_lastPartialSize = 0;
            break;
        case Segmenter::Ended:
            endUtterance();
            if (m_options.single && (m_finalsOutstanding > 0 || !m_pending.empty())) {
                stop();
                return;
            }
            break;
        case Segmenter::Silence:
            stop();
            return;
        case Segmenter::None:
            if (m_segmenter.inSpeech() && m_segmenter.current().size() >= m_lastPartialSize + PartialStepSamples) {
                requestPartial();
            }
            break;
        }
    }
    Q_EMIT level(std::min(1.0, std::sqrt(peak) * 1.2));
}

void Recorder::endUtterance()
{
    std::vector<float> audio = m_segmenter.take();
    const bool partialShown = std::exchange(m_partialShown, false);
    if (audio.empty()) {
        if (partialShown) {
            Q_EMIT partialResult(QString());
        }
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
    recognize(m_utterance, true, std::move(audio));
}

void Recorder::requestPartial()
{
    if (!m_options.partial || !m_modelLoaded || m_workerBusy) {
        return;
    }
    m_lastPartialSize = m_segmenter.current().size();
    recognize(m_utterance, false, m_segmenter.current());
}

void Recorder::recognize(int utterance, bool final, std::vector<float> audio)
{
    if (final) {
        ++m_finalsOutstanding;
    }
    m_workerBusy = true;
    QMetaObject::invokeMethod(
        m_worker,
        [worker = m_worker, seq = m_sequence.load(), utterance, final, options = m_options, audio = std::move(audio)] {
            worker->recognize(seq, utterance, final, options, audio);
        },
        Qt::QueuedConnection);
}

void Recorder::onWorkerResult(int sequence, int utterance, bool final, const QString &text)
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
        }
    } else if (m_segmenter.inSpeech() && utterance == m_utterance) {
        m_partialShown = !text.isEmpty();
        Q_EMIT partialResult(text);
    }
}

} // namespace speech

#include "recorder.moc"
