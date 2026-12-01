/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include <complex>
#include <cstdint>
#include <vector>

namespace speech
{

/**
 * Log-mel spectrogram as computed by the NeMo AudioToMelSpectrogramPreprocessor:
 * pre-emphasis 0.97, 25 ms symmetric Hann window inside a 512 point FFT, 10 ms hop,
 * centered frames with zero padding, power spectrum, Slaney mel filter bank,
 * log(x + 2^-24) and optional per-feature normalisation over the utterance.
 */
class MelFeatures
{
public:
    explicit MelFeatures(int numMels, int sampleRate = 16000);

    int numMels() const
    {
        return m_numMels;
    }

    /**
     * Computes features for the whole signal (samples in [-1, 1]).
     * Result is row-major [frames][numMels]; returns the number of frames.
     */
    int compute(const float *samples, size_t count, bool normalizePerFeature, std::vector<float> &out) const;

private:
    void fft(std::vector<std::complex<float>> &data) const;

    int m_numMels;
    int m_fftSize = 512;
    int m_winLength = 400;
    int m_hop = 160;
    std::vector<float> m_window; // m_fftSize entries, zero outside the centered window
    std::vector<float> m_filters; // [numMels][fftSize / 2 + 1]
    std::vector<int> m_filterStart;
    std::vector<int> m_filterEnd;
    std::vector<std::complex<float>> m_twiddle;
    std::vector<int> m_bitReverse;
};

} // namespace speech
