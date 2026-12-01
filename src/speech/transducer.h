/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include <memory>
#include <string>
#include <vector>

namespace speech
{

struct RecognitionTiming {
    double featuresMs = 0;
    double encoderMs = 0;
    double decoderMs = 0;
};

/**
 * Offline NeMo FastConformer transducer (RNN-T or TDT) exported to ONNX as three graphs
 * (encoder, prediction network, joint network) with a token table, run on the CPU with
 * ONNX Runtime and decoded greedily.
 */
class TransducerModel
{
public:
    TransducerModel();
    ~TransducerModel();

    /**
     * Loads encoder*.onnx, decoder*.onnx, joiner*.onnx and tokens.txt from @p directory.
     */
    bool load(const std::string &directory, int threads, std::string *error = nullptr);

    /**
     * Recognises a complete utterance (16 kHz mono, samples in [-1, 1]).
     */
    std::string recognize(const float *samples, size_t count, RecognitionTiming *timing = nullptr);

    bool isTdt() const;
    int featureDim() const;

private:
    std::string recognizeImpl(const float *samples, size_t count, RecognitionTiming *timing);
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace speech
