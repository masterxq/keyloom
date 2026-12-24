/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include <cstddef>
#include <deque>
#include <vector>

namespace speech
{

/**
 * Cuts a stream of audio (16 kHz mono, samples in [-1, 1]) into utterances at pauses: energy
 * based voice activity detection above the low frequencies, where a car makes most of its noise.
 * The noise floor is the quietest moment of the last seconds, so that it follows a steady noise
 * that is there from the start as well as a microphone that delivers digital silence until it
 * has opened.
 */
class Segmenter
{
public:
    static constexpr int SampleRate = 16000;
    static constexpr int FrameSamples = 320; // 20 ms

    enum Event {
        None,
        Started, // an utterance began
        Ended, // an utterance is complete: take()
        Silence, // nobody has spoken for a while: recording should end
    };

    Segmenter();
    void reset();
    /// Takes the next FrameSamples samples.
    Event process(const float *frame);

    bool inSpeech() const
    {
        return m_inSpeech;
    }
    /// The utterance in progress.
    const std::vector<float> &current() const
    {
        return m_segment;
    }
    /// Ends the utterance in progress (or takes the one that ended), without its trailing silence.
    /// Empty if there is too little sound in it to be speech.
    std::vector<float> take();

private:
    /// Second order high-pass filter section (direct form II transposed)
    struct HighPass {
        double b0, a1, a2; // b1 = -2 b0, b2 = b0
        double z1 = 0;
        double z2 = 0;
        double process(double x);
    };
    static HighPass highPass(double q);

    /// The quietest frame of the last seconds
    class NoiseFloor
    {
    public:
        double update(double rms);

    private:
        std::deque<double> m_quietest; // of each of the last quarters of a second
        int m_blockFrames = 0;
    };

    bool isSpeech(const float *frame);

    HighPass m_filter[2]; // for the detection only, the utterance keeps all frequencies
    NoiseFloor m_floor; // above the low frequencies
    NoiseFloor m_fullFloor; // of the whole signal
    std::vector<float> m_preroll; // recent audio before speech starts
    std::vector<float> m_segment;
    bool m_inSpeech = false;
    int m_speechFrames = 0; // before an utterance: in a row; in it: all
    int m_silenceFrames = 0;
    int m_quietFrames = 0; // frames outside of utterances since the last one or the start
    bool m_heardSpeech = false;
};

} // namespace speech
