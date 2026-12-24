/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "segmenter.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace speech
{

namespace
{
constexpr int StartFrames = 3; // speech frames that open an utterance
constexpr int EndFrames = 35; // silent frames that close it (700 ms)
constexpr int MinSpeechFrames = 6; // an utterance with less is a click or a bump
constexpr int PrerollSamples = Segmenter::SampleRate / 2;
constexpr int MaxSegmentSamples = Segmenter::SampleRate * 25;
constexpr double HighPassHz = 250;
constexpr double MinSpeechRms = 0.002;
constexpr double SpeechOverNoise = 2.2;
// Bumps of the road reach above the low frequencies and grow with the noise in them
constexpr double SpeechOverFullNoise = 0.6;
constexpr double DigitalSilence = 1e-5;
constexpr int BlockFrames = 12; // about a quarter of a second
constexpr size_t Blocks = 12; // about three seconds
// Recording ends after this much silence following the last utterance, or without any speech since the start
constexpr int FramesPerSecond = Segmenter::SampleRate / Segmenter::FrameSamples;
constexpr int SilenceAfterSpeechFrames = 4 * FramesPerSecond;
constexpr int SilenceWithoutSpeechFrames = 8 * FramesPerSecond;
} // namespace

Segmenter::HighPass Segmenter::highPass(double q)
{
    const double w = 2 * std::numbers::pi * HighPassHz / SampleRate;
    const double alpha = std::sin(w) / (2 * q);
    const double a0 = 1 + alpha;
    return {.b0 = (1 + std::cos(w)) / 2 / a0, .a1 = -2 * std::cos(w) / a0, .a2 = (1 - alpha) / a0};
}

double Segmenter::HighPass::process(double x)
{
    const double y = b0 * x + z1;
    z1 = -2 * b0 * x - a1 * y + z2;
    z2 = b0 * x - a2 * y;
    return y;
}

// The two quality factors make a Butterworth filter of fourth order
Segmenter::Segmenter()
    : m_filter{highPass(0.541), highPass(1.307)}
{
}

void Segmenter::reset()
{
    *this = Segmenter();
}

double Segmenter::NoiseFloor::update(double rms)
{
    // A microphone that is still opening says nothing about the noise
    if (rms > DigitalSilence) {
        if (m_quietest.empty() || m_blockFrames >= BlockFrames) {
            m_quietest.push_back(rms);
            m_blockFrames = 0;
            if (m_quietest.size() > Blocks) {
                m_quietest.pop_front();
            }
        }
        m_quietest.back() = std::min(m_quietest.back(), rms);
        ++m_blockFrames;
    }
    return m_quietest.empty() ? 0 : *std::min_element(m_quietest.begin(), m_quietest.end());
}

bool Segmenter::isSpeech(const float *frame)
{
    double full = 0;
    double high = 0;
    for (int i = 0; i < FrameSamples; ++i) {
        const double v = m_filter[1].process(m_filter[0].process(frame[i]));
        full += double(frame[i]) * frame[i];
        high += v * v;
    }
    const double rms = std::sqrt(high / FrameSamples);
    const double floor = m_floor.update(rms);
    const double fullFloor = m_fullFloor.update(std::sqrt(full / FrameSamples));
    return rms > std::max({MinSpeechRms, floor * SpeechOverNoise, fullFloor * SpeechOverFullNoise});
}

Segmenter::Event Segmenter::process(const float *frame)
{
    const bool speech = isSpeech(frame);

    if (!m_inSpeech) {
        if (++m_quietFrames >= (m_heardSpeech ? SilenceAfterSpeechFrames : SilenceWithoutSpeechFrames)) {
            m_quietFrames = 0;
            return Silence;
        }
        m_preroll.insert(m_preroll.end(), frame, frame + FrameSamples);
        if (int(m_preroll.size()) > PrerollSamples) {
            m_preroll.erase(m_preroll.begin(), m_preroll.end() - PrerollSamples);
        }
        m_speechFrames = speech ? m_speechFrames + 1 : 0;
        if (m_speechFrames < StartFrames) {
            return None;
        }
        m_inSpeech = true;
        m_silenceFrames = 0;
        m_segment = std::move(m_preroll);
        m_preroll.clear();
        return Started;
    }

    m_segment.insert(m_segment.end(), frame, frame + FrameSamples);
    m_speechFrames += speech;
    m_silenceFrames = speech ? 0 : m_silenceFrames + 1;
    return m_silenceFrames >= EndFrames || int(m_segment.size()) >= MaxSegmentSamples ? Ended : None;
}

std::vector<float> Segmenter::take()
{
    std::vector<float> audio;
    audio.swap(m_segment);
    // Drop the trailing silence beyond 300 ms
    const size_t drop = size_t(std::max(0, m_silenceFrames - 15)) * FrameSamples;
    if (drop < audio.size()) {
        audio.resize(audio.size() - drop);
    }
    if (m_speechFrames < MinSpeechFrames) {
        audio.clear();
        m_quietFrames += m_silenceFrames;
    } else {
        m_quietFrames = m_silenceFrames;
        m_heardSpeech = true;
    }
    m_inSpeech = false;
    m_speechFrames = 0;
    m_silenceFrames = 0;
    return audio;
}

} // namespace speech
