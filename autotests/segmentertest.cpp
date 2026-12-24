/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "segmenter.h"

#include <QTest>

#include <cmath>
#include <numbers>
#include <random>

using speech::Segmenter;
using Audio = std::vector<float>;

namespace
{
constexpr int Rate = Segmenter::SampleRate;

/// White noise; @p lowPass between 0 and 1 leaves only the low frequencies (a car).
Audio noise(double seconds, double rms, double lowPass = 0)
{
    std::mt19937 random(1);
    std::normal_distribution<float> normal;
    Audio audio(size_t(seconds * Rate));
    double y[2] = {};
    double sum = 0;
    for (float &v : audio) {
        y[0] += (1 - lowPass) * (normal(random) - y[0]);
        y[1] += (1 - lowPass) * (y[0] - y[1]);
        v = float(y[1]);
        sum += y[1] * y[1];
    }
    const float gain = float(rms / std::sqrt(sum / double(audio.size())));
    for (float &v : audio) {
        v *= gain;
    }
    return audio;
}

/// Sound like a voice: harmonics of 140 Hz in syllables of 200 ms with gaps of 60 ms.
void addVoice(Audio &audio, double start, double seconds, double rms)
{
    const auto first = size_t(start * Rate);
    for (size_t i = 0; i < size_t(seconds * Rate) && first + i < audio.size(); ++i) {
        const double t = double(i) / Rate;
        if (std::fmod(t, 0.26) >= 0.2) {
            continue;
        }
        double v = 0;
        for (int h = 1; h <= 12; ++h) {
            v += std::sin(2 * std::numbers::pi * 140 * h * t + h);
        }
        audio[first + i] += float(v * rms / std::sqrt(6.0));
    }
}

struct Utterance {
    double start;
    double end; // of the audio that take() returned
    double reported; // when the end was reported
};

struct Result {
    std::vector<Utterance> utterances;
    double silence = -1; // when Silence was reported
};

/// Feeds the audio until the segmenter reports Silence.
Result run(const Audio &audio)
{
    Segmenter segmenter;
    Result result;
    for (size_t i = 0; i + Segmenter::FrameSamples <= audio.size(); i += Segmenter::FrameSamples) {
        const double now = double(i + Segmenter::FrameSamples) / Rate;
        const Segmenter::Event event = segmenter.process(&audio[i]);
        if (event == Segmenter::Ended) {
            const double start = now - double(segmenter.current().size()) / Rate;
            const Audio taken = segmenter.take();
            if (!taken.empty()) {
                result.utterances.push_back({start, start + double(taken.size()) / Rate, now});
            }
        } else if (event == Segmenter::Silence) {
            result.silence = now;
            break;
        }
    }
    return result;
}
} // namespace

class SegmenterTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void speech_data()
    {
        QTest::addColumn<double>("noiseRms");
        QTest::addColumn<double>("lowPass");
        QTest::addColumn<double>("voiceRms");
        QTest::addColumn<double>("start");
        QTest::newRow("quiet room") << 0.0004 << 0. << 0.05 << 2.;
        QTest::newRow("low voice in a quiet room") << 0.0003 << 0. << 0.008 << 2.;
        QTest::newRow("steady noise") << 0.01 << 0. << 0.05 << 2.;
        QTest::newRow("steady noise, speech at once") << 0.01 << 0. << 0.05 << 0.1;
        QTest::newRow("car as loud as the voice") << 0.05 << 0.99 << 0.05 << 2.;
        QTest::newRow("loud car, speech at once") << 0.15 << 0.99 << 0.15 << 0.1;
    }

    void speech()
    {
        QFETCH(double, noiseRms);
        QFETCH(double, lowPass);
        QFETCH(double, voiceRms);
        QFETCH(double, start);
        Audio audio = noise(12, noiseRms, lowPass);
        addVoice(audio, start, 2.8, voiceRms);
        const double end = start + 2.8;

        const Result result = run(audio);
        QCOMPARE(result.utterances.size(), size_t(1));
        const Utterance u = result.utterances.front();
        QVERIFY2(u.start <= start && u.start >= start - 0.6, qPrintable(QString::number(u.start)));
        QVERIFY2(u.end >= end - 0.05 && u.end <= end + 0.4, qPrintable(QString::number(u.end)));
        QVERIFY2(std::abs(u.reported - end - 0.7) < 0.1, qPrintable(QString::number(u.reported)));
        // Four seconds of silence after the speech
        QVERIFY2(std::abs(result.silence - end - 4) < 0.1, qPrintable(QString::number(result.silence)));
    }

    void pauses()
    {
        Audio audio = noise(12, 0.0004);
        addVoice(audio, 1, 1.2, 0.05);
        addVoice(audio, 2.7, 1.2, 0.05); // after 500 ms: the same utterance
        addVoice(audio, 4.8, 1.2, 0.05); // after 900 ms: the next one
        const Result result = run(audio);
        QCOMPARE(result.utterances.size(), size_t(2));
        QVERIFY(result.utterances[0].start <= 1 && result.utterances[0].end >= 3.8);
        QVERIFY(result.utterances[1].start <= 4.8 && result.utterances[1].end >= 5.9);
    }

    void microphoneOpensLate()
    {
        // Digital silence, then the noise sets in: it is not speech, and speech in it is found
        Audio audio(size_t(1.5 * Rate));
        const Audio rest = noise(10, 0.02);
        audio.insert(audio.end(), rest.begin(), rest.end());
        QVERIFY(run(audio).utterances.empty());

        addVoice(audio, 2, 2.8, 0.1);
        const Result result = run(audio);
        QCOMPARE(result.utterances.size(), size_t(1));
        QVERIFY(result.utterances[0].start <= 2 && result.utterances[0].end >= 4.75);
    }

    void noSpeech_data()
    {
        QTest::addColumn<double>("rms");
        QTest::addColumn<double>("lowPass");
        QTest::newRow("digital silence") << 0. << 0.;
        QTest::newRow("quiet room") << 0.0004 << 0.;
        QTest::newRow("noise") << 0.03 << 0.;
        QTest::newRow("car") << 0.1 << 0.99;
    }

    void noSpeech()
    {
        QFETCH(double, rms);
        QFETCH(double, lowPass);
        const Result result = run(rms > 0 ? noise(10, rms, lowPass) : Audio(10 * Rate));
        QVERIFY(result.utterances.empty());
        QVERIFY2(std::abs(result.silence - 8) < 0.05, qPrintable(QString::number(result.silence)));
    }

    void click()
    {
        // Not an utterance, and it does not shorten the wait for the first one
        Audio audio = noise(10, 0.0004);
        for (int i = 0; i < Rate / 12; ++i) {
            audio[size_t(2 * Rate + i)] += (i % 5 - 2) * 0.1f;
        }
        const Result result = run(audio);
        QVERIFY(result.utterances.empty());
        QVERIFY2(result.silence > 7.9 && result.silence < 8.3, qPrintable(QString::number(result.silence)));
    }

    void longestUtterance()
    {
        Audio audio = noise(40, 0.0004);
        addVoice(audio, 1, 30, 0.05);
        const Result result = run(audio);
        QCOMPARE(result.utterances.size(), size_t(2));
        QCOMPARE(result.utterances[0].end - result.utterances[0].start, 25.);
        // Nothing is lost at the cut but the frames before the next start
        QVERIFY(result.utterances[1].start - result.utterances[0].end < 0.1);
        QVERIFY(result.utterances[1].end >= 30.9);
    }

    void takeInTheMiddle()
    {
        Audio audio = noise(3, 0.0004);
        addVoice(audio, 1, 2, 0.05);
        Segmenter segmenter;
        for (size_t i = 0; i + Segmenter::FrameSamples <= size_t(2 * Rate); i += Segmenter::FrameSamples) {
            segmenter.process(&audio[i]);
        }
        QVERIFY(segmenter.inSpeech());
        const Audio taken = segmenter.take();
        QVERIFY(taken.size() >= size_t(Rate));
        QVERIFY(!segmenter.inSpeech());
        QVERIFY(segmenter.take().empty());
    }
};

QTEST_GUILESS_MAIN(SegmenterTest)

#include "segmentertest.moc"
