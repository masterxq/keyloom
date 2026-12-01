/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "melfeatures.h"

#include <algorithm>
#include <cmath>

namespace speech
{

namespace
{
// Slaney mel scale as used by librosa (htk=False)
double hzToMel(double hz)
{
    const double fSp = 200.0 / 3.0;
    const double minLogHz = 1000.0;
    const double minLogMel = minLogHz / fSp;
    const double logStep = std::log(6.4) / 27.0;
    if (hz >= minLogHz) {
        return minLogMel + std::log(hz / minLogHz) / logStep;
    }
    return hz / fSp;
}

double melToHz(double mel)
{
    const double fSp = 200.0 / 3.0;
    const double minLogHz = 1000.0;
    const double minLogMel = minLogHz / fSp;
    const double logStep = std::log(6.4) / 27.0;
    if (mel >= minLogMel) {
        return minLogHz * std::exp(logStep * (mel - minLogMel));
    }
    return fSp * mel;
}
} // namespace

MelFeatures::MelFeatures(int numMels, int sampleRate)
    : m_numMels(numMels)
{
    // Symmetric Hann window of m_winLength samples, centered in the FFT frame
    m_window.assign(m_fftSize, 0.0f);
    const int offset = (m_fftSize - m_winLength) / 2;
    for (int i = 0; i < m_winLength; ++i) {
        m_window[offset + i] = 0.5f - 0.5f * std::cos(2.0 * M_PI * i / (m_winLength - 1));
    }

    // Slaney-normalised mel filter bank between 0 Hz and Nyquist
    const int bins = m_fftSize / 2 + 1;
    const double melMin = hzToMel(0.0);
    const double melMax = hzToMel(sampleRate / 2.0);
    std::vector<double> hz(numMels + 2);
    for (int i = 0; i < numMels + 2; ++i) {
        hz[i] = melToHz(melMin + (melMax - melMin) * i / (numMels + 1));
    }
    m_filters.assign(size_t(numMels) * bins, 0.0f);
    m_filterStart.assign(numMels, bins);
    m_filterEnd.assign(numMels, 0);
    for (int m = 0; m < numMels; ++m) {
        const double enorm = 2.0 / (hz[m + 2] - hz[m]);
        for (int k = 0; k < bins; ++k) {
            const double f = double(k) * sampleRate / m_fftSize;
            const double lower = (f - hz[m]) / (hz[m + 1] - hz[m]);
            const double upper = (hz[m + 2] - f) / (hz[m + 2] - hz[m + 1]);
            const double w = std::max(0.0, std::min(lower, upper)) * enorm;
            if (w > 0.0) {
                m_filters[size_t(m) * bins + k] = float(w);
                m_filterStart[m] = std::min(m_filterStart[m], k);
                m_filterEnd[m] = std::max(m_filterEnd[m], k + 1);
            }
        }
    }

    // Radix-2 FFT tables
    m_twiddle.resize(m_fftSize / 2);
    for (int i = 0; i < m_fftSize / 2; ++i) {
        const double a = -2.0 * M_PI * i / m_fftSize;
        m_twiddle[i] = {float(std::cos(a)), float(std::sin(a))};
    }
    int bits = 0;
    while ((1 << bits) < m_fftSize) {
        ++bits;
    }
    m_bitReverse.resize(m_fftSize);
    for (int i = 0; i < m_fftSize; ++i) {
        int r = 0;
        for (int b = 0; b < bits; ++b) {
            if (i & (1 << b)) {
                r |= 1 << (bits - 1 - b);
            }
        }
        m_bitReverse[i] = r;
    }
}

void MelFeatures::fft(std::vector<std::complex<float>> &data) const
{
    const int n = m_fftSize;
    for (int i = 0; i < n; ++i) {
        const int j = m_bitReverse[i];
        if (j > i) {
            std::swap(data[i], data[j]);
        }
    }
    for (int len = 2; len <= n; len <<= 1) {
        const int half = len / 2;
        const int step = n / len;
        for (int i = 0; i < n; i += len) {
            for (int j = 0; j < half; ++j) {
                const std::complex<float> t = m_twiddle[j * step] * data[i + j + half];
                data[i + j + half] = data[i + j] - t;
                data[i + j] += t;
            }
        }
    }
}

int MelFeatures::compute(const float *samples, size_t count, bool normalizePerFeature, std::vector<float> &out) const
{
    const int bins = m_fftSize / 2 + 1;
    const int numFrames = int(count / m_hop) + 1;
    const int pad = m_fftSize / 2;

    // Pre-emphasis on the raw signal, then centered framing with zero padding
    std::vector<float> emph(count + 2 * pad, 0.0f);
    for (size_t i = 0; i < count; ++i) {
        emph[pad + i] = i == 0 ? samples[0] : samples[i] - 0.97f * samples[i - 1];
    }

    out.assign(size_t(numFrames) * m_numMels, 0.0f);
    std::vector<std::complex<float>> buf(m_fftSize);
    std::vector<float> power(bins);
    const float guard = std::ldexp(1.0f, -24);
    for (int f = 0; f < numFrames; ++f) {
        const float *frame = emph.data() + size_t(f) * m_hop;
        for (int i = 0; i < m_fftSize; ++i) {
            buf[i] = {frame[i] * m_window[i], 0.0f};
        }
        fft(buf);
        for (int k = 0; k < bins; ++k) {
            power[k] = std::norm(buf[k]);
        }
        float *row = out.data() + size_t(f) * m_numMels;
        for (int m = 0; m < m_numMels; ++m) {
            const float *w = m_filters.data() + size_t(m) * bins;
            double acc = 0.0;
            for (int k = m_filterStart[m]; k < m_filterEnd[m]; ++k) {
                acc += double(w[k]) * power[k];
            }
            row[m] = std::log(float(acc) + guard);
        }
    }

    if (normalizePerFeature && numFrames > 1) {
        for (int m = 0; m < m_numMels; ++m) {
            double sum = 0.0;
            for (int f = 0; f < numFrames; ++f) {
                sum += out[size_t(f) * m_numMels + m];
            }
            const double mean = sum / numFrames;
            double var = 0.0;
            for (int f = 0; f < numFrames; ++f) {
                const double d = out[size_t(f) * m_numMels + m] - mean;
                var += d * d;
            }
            const double stddev = std::sqrt(var / (numFrames - 1)) + 1e-5;
            for (int f = 0; f < numFrames; ++f) {
                float &v = out[size_t(f) * m_numMels + m];
                v = float((v - mean) / stddev);
            }
        }
    }
    return numFrames;
}

} // namespace speech
