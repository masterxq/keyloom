/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

// Runs the offline transducer over WAV files and prints one line per file:
// name <TAB> audio seconds <TAB> features ms <TAB> encoder ms <TAB> decoder ms <TAB> text
// followed by load time, real-time factor and peak resident memory on stderr.

#include "../src/speech/transducer.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

static bool readWav(const char *path, std::vector<float> &samples)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        return false;
    }
    char riff[12];
    f.read(riff, 12);
    if (std::memcmp(riff, "RIFF", 4) || std::memcmp(riff + 8, "WAVE", 4)) {
        return false;
    }
    uint16_t channels = 1, bits = 16;
    uint32_t rate = 16000;
    while (f) {
        char id[4];
        uint32_t size = 0;
        f.read(id, 4);
        f.read(reinterpret_cast<char *>(&size), 4);
        if (!f) {
            break;
        }
        if (!std::memcmp(id, "fmt ", 4)) {
            std::vector<char> fmt(size);
            f.read(fmt.data(), size);
            std::memcpy(&channels, fmt.data() + 2, 2);
            std::memcpy(&rate, fmt.data() + 4, 4);
            std::memcpy(&bits, fmt.data() + 14, 2);
        } else if (!std::memcmp(id, "data", 4)) {
            if (bits != 16 || rate != 16000) {
                return false;
            }
            std::vector<int16_t> pcm(size / 2);
            f.read(reinterpret_cast<char *>(pcm.data()), size);
            samples.clear();
            for (size_t i = 0; i < pcm.size(); i += channels) {
                samples.push_back(pcm[i] / 32768.0f);
            }
            return true;
        } else {
            f.seekg(size + (size & 1), std::ios::cur);
        }
    }
    return false;
}

static long peakRssKb()
{
    std::ifstream s("/proc/self/status");
    std::string line;
    while (std::getline(s, line)) {
        if (line.rfind("VmHWM:", 0) == 0) {
            return std::stol(line.substr(6));
        }
    }
    return -1;
}

int main(int argc, char **argv)
{
    if (argc < 4) {
        std::fprintf(stderr, "usage: %s <model-dir> <threads> <file.wav>...\n", argv[0]);
        return 2;
    }
    using Clock = std::chrono::steady_clock;
    auto t0 = Clock::now();
    speech::TransducerModel model;
    std::string error;
    if (!model.load(argv[1], std::atoi(argv[2]), &error)) {
        std::fprintf(stderr, "load failed: %s\n", error.c_str());
        return 1;
    }
    const double loadMs = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
    std::fprintf(stderr, "loaded in %.0f ms, tdt=%d, feat_dim=%d, rss=%ld kB\n", loadMs, model.isTdt(), model.featureDim(), peakRssKb());

    double audio = 0, compute = 0;
    for (int i = 3; i < argc; ++i) {
        std::vector<float> samples;
        if (!readWav(argv[i], samples)) {
            std::fprintf(stderr, "cannot read %s\n", argv[i]);
            continue;
        }
        speech::RecognitionTiming timing;
        const std::string text = model.recognize(samples.data(), samples.size(), &timing);
        const double secs = samples.size() / 16000.0;
        const double ms = timing.featuresMs + timing.encoderMs + timing.decoderMs;
        audio += secs;
        compute += ms / 1000.0;
        const char *base = std::strrchr(argv[i], '/');
        std::printf("%s\t%.2f\t%.0f\t%.0f\t%.0f\t%s\n", base ? base + 1 : argv[i], secs, timing.featuresMs, timing.encoderMs, timing.decoderMs, text.c_str());
        std::fflush(stdout);
    }
    std::fprintf(stderr, "audio %.1f s, compute %.1f s, RTF %.3f, peak rss %ld kB\n", audio, compute, audio > 0 ? compute / audio : 0, peakRssKb());
    return 0;
}
