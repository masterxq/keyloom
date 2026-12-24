/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "transducer.h"
#include "melfeatures.h"

#include <onnxruntime_cxx_api.h>

#include <algorithm>
#include <chrono>
#include <dirent.h>
#include <fstream>
#include <iostream>
#include <sstream>
#include <streambuf>
#include <unordered_map>

namespace speech
{

namespace
{
using Clock = std::chrono::steady_clock;

/// ONNX Runtime with the ONNX library of the system registers the operators
/// twice, and that library writes several hundred lines about it to std::cerr
/// when the first model is loaded. They mean nothing and would fill the
/// journal. Errors come as exceptions.
class QuietErrors : std::streambuf
{
public:
    QuietErrors()
        : m_before(std::cerr.rdbuf(this))
    {
    }
    ~QuietErrors() override
    {
        std::cerr.rdbuf(m_before);
    }

private:
    int overflow(int c) override
    {
        return traits_type::not_eof(c);
    }
    std::streambuf *m_before;
};

double msSince(Clock::time_point start)
{
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

std::string findModelFile(const std::string &dir, const std::string &prefix)
{
    std::string best;
    if (DIR *dp = opendir(dir.c_str())) {
        while (dirent *e = readdir(dp)) {
            const std::string name = e->d_name;
            if (name.rfind(prefix, 0) == 0 && name.size() > 5 && name.compare(name.size() - 5, 5, ".onnx") == 0) {
                // Prefer the quantised graph when several are present
                if (best.empty() || name.find("int8") != std::string::npos) {
                    best = name;
                }
            }
        }
        closedir(dp);
    }
    return best.empty() ? std::string() : dir + "/" + best;
}

struct Names {
    std::vector<std::string> storage;
    std::vector<const char *> ptrs;
};

Names inputNames(Ort::Session &s)
{
    Names n;
    Ort::AllocatorWithDefaultOptions alloc;
    for (size_t i = 0; i < s.GetInputCount(); ++i) {
        n.storage.push_back(s.GetInputNameAllocated(i, alloc).get());
    }
    for (auto &x : n.storage) {
        n.ptrs.push_back(x.c_str());
    }
    return n;
}

Names outputNames(Ort::Session &s)
{
    Names n;
    Ort::AllocatorWithDefaultOptions alloc;
    for (size_t i = 0; i < s.GetOutputCount(); ++i) {
        n.storage.push_back(s.GetOutputNameAllocated(i, alloc).get());
    }
    for (auto &x : n.storage) {
        n.ptrs.push_back(x.c_str());
    }
    return n;
}

std::string metadata(Ort::Session &s, const char *key)
{
    Ort::AllocatorWithDefaultOptions alloc;
    Ort::ModelMetadata meta = s.GetModelMetadata();
    auto value = meta.LookupCustomMetadataMapAllocated(key, alloc);
    return value ? std::string(value.get()) : std::string();
}

int metadataInt(Ort::Session &s, const char *key, int fallback)
{
    const std::string v = metadata(s, key);
    if (v.empty()) {
        return fallback;
    }
    return std::stoi(v);
}
} // namespace

struct TransducerModel::Private {
    Ort::Env env{ORT_LOGGING_LEVEL_ERROR, "speech"};
    Ort::SessionOptions options;
    std::unique_ptr<Ort::Session> encoder;
    std::unique_ptr<Ort::Session> decoder;
    std::unique_ptr<Ort::Session> joiner;
    Names encIn, encOut, decIn, decOut, joinIn, joinOut;
    ONNXTensorElementDataType encLengthType = ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64;
    ONNXTensorElementDataType decTargetType = ONNX_TENSOR_ELEMENT_DATA_TYPE_INT32;
    std::vector<std::string> tokens;
    int vocabSize = 0; // including blank
    int blank = 0;
    int featDim = 80;
    int predLayers = 1;
    int predHidden = 640;
    bool normalize = true;
    bool tdt = false;
    std::unique_ptr<MelFeatures> mel;
    Ort::MemoryInfo memInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);

    // Prediction network state after the last emitted token
    struct DecoderState {
        std::vector<float> out;
        std::vector<int64_t> outShape;
        std::vector<float> h, c;
    };

    DecoderState runDecoder(int token, const DecoderState &prev)
    {
        std::vector<Ort::Value> in;
        int64_t tShape[2] = {1, 1};
        int64_t lShape[1] = {1};
        int32_t tok32 = token, len32 = 1;
        int64_t tok64 = token, len64 = 1;
        if (decTargetType == ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64) {
            in.push_back(Ort::Value::CreateTensor<int64_t>(memInfo, &tok64, 1, tShape, 2));
            in.push_back(Ort::Value::CreateTensor<int64_t>(memInfo, &len64, 1, lShape, 1));
        } else {
            in.push_back(Ort::Value::CreateTensor<int32_t>(memInfo, &tok32, 1, tShape, 2));
            in.push_back(Ort::Value::CreateTensor<int32_t>(memInfo, &len32, 1, lShape, 1));
        }
        int64_t sShape[3] = {predLayers, 1, predHidden};
        std::vector<float> h = prev.h, c = prev.c;
        in.push_back(Ort::Value::CreateTensor<float>(memInfo, h.data(), h.size(), sShape, 3));
        in.push_back(Ort::Value::CreateTensor<float>(memInfo, c.data(), c.size(), sShape, 3));
        auto out = decoder->Run(Ort::RunOptions{nullptr}, decIn.ptrs.data(), in.data(), in.size(), decOut.ptrs.data(), decOut.ptrs.size());
        DecoderState s;
        auto info = out[0].GetTensorTypeAndShapeInfo();
        s.outShape = info.GetShape();
        const float *p = out[0].GetTensorData<float>();
        s.out.assign(p, p + info.GetElementCount());
        const float *ph = out[2].GetTensorData<float>();
        const float *pc = out[3].GetTensorData<float>();
        s.h.assign(ph, ph + h.size());
        s.c.assign(pc, pc + c.size());
        return s;
    }
};

TransducerModel::TransducerModel()
    : d(std::make_unique<Private>())
{
}

TransducerModel::~TransducerModel() = default;

bool TransducerModel::isTdt() const
{
    return d->tdt;
}

int TransducerModel::featureDim() const
{
    return d->featDim;
}

bool TransducerModel::load(const std::string &directory, int threads, std::string *error)
{
    const std::string enc = findModelFile(directory, "encoder");
    const std::string dec = findModelFile(directory, "decoder");
    const std::string join = findModelFile(directory, "joiner");
    if (enc.empty() || dec.empty() || join.empty()) {
        if (error) {
            *error = "model files missing in " + directory;
        }
        return false;
    }
    try {
        d->options.SetIntraOpNumThreads(threads);
        d->options.SetInterOpNumThreads(1);
        d->options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        const QuietErrors quiet;
        d->encoder = std::make_unique<Ort::Session>(d->env, enc.c_str(), d->options);
        Ort::SessionOptions small;
        small.SetIntraOpNumThreads(1);
        small.SetInterOpNumThreads(1);
        small.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        d->decoder = std::make_unique<Ort::Session>(d->env, dec.c_str(), small);
        d->joiner = std::make_unique<Ort::Session>(d->env, join.c_str(), small);
    } catch (const Ort::Exception &e) {
        if (error) {
            *error = e.what();
        }
        return false;
    }
    d->encIn = inputNames(*d->encoder);
    d->encOut = outputNames(*d->encoder);
    d->decIn = inputNames(*d->decoder);
    d->decOut = outputNames(*d->decoder);
    d->joinIn = inputNames(*d->joiner);
    d->joinOut = outputNames(*d->joiner);
    d->encLengthType = d->encoder->GetInputTypeInfo(1).GetTensorTypeAndShapeInfo().GetElementType();
    d->decTargetType = d->decoder->GetInputTypeInfo(0).GetTensorTypeAndShapeInfo().GetElementType();

    d->vocabSize = metadataInt(*d->encoder, "vocab_size", 0) + 1;
    d->blank = d->vocabSize - 1;
    d->featDim = metadataInt(*d->encoder, "feat_dim", 80);
    d->predLayers = metadataInt(*d->encoder, "pred_rnn_layers", 1);
    d->predHidden = metadataInt(*d->encoder, "pred_hidden", 640);
    const std::string norm = metadata(*d->encoder, "normalize_type");
    d->normalize = norm == "per_feature";
    d->tdt = metadata(*d->encoder, "url").find("tdt") != std::string::npos;
    const auto joinShape = d->joiner->GetOutputTypeInfo(0).GetTensorTypeAndShapeInfo().GetShape();
    if (!joinShape.empty() && joinShape.back() > d->vocabSize) {
        d->tdt = true;
    }

    std::ifstream tf(directory + "/tokens.txt");
    std::string line;
    while (std::getline(tf, line)) {
        const auto pos = line.find_last_of(' ');
        if (pos == std::string::npos) {
            continue;
        }
        const int id = std::stoi(line.substr(pos + 1));
        if (id >= int(d->tokens.size())) {
            d->tokens.resize(id + 1);
        }
        d->tokens[id] = line.substr(0, pos);
    }
    d->mel = std::make_unique<MelFeatures>(d->featDim);
    return d->vocabSize > 1 && !d->tokens.empty();
}

std::string TransducerModel::recognize(const float *samples, size_t count, RecognitionTiming *timing)
{
    try {
        return recognizeImpl(samples, count, timing);
    } catch (const Ort::Exception &) {
        return std::string();
    }
}

std::string TransducerModel::recognizeImpl(const float *samples, size_t count, RecognitionTiming *timing)
{
    auto t0 = Clock::now();
    std::vector<float> feats;
    const int frames = d->mel->compute(samples, count, d->normalize, feats);
    // Encoder expects [1, featDim, frames]
    std::vector<float> input(size_t(frames) * d->featDim);
    for (int f = 0; f < frames; ++f) {
        for (int m = 0; m < d->featDim; ++m) {
            input[size_t(m) * frames + f] = feats[size_t(f) * d->featDim + m];
        }
    }
    if (timing) {
        timing->featuresMs = msSince(t0);
    }

    auto t1 = Clock::now();
    int64_t xShape[3] = {1, d->featDim, frames};
    int64_t lShape[1] = {1};
    int64_t len64 = frames;
    int32_t len32 = frames;
    std::vector<Ort::Value> in;
    in.push_back(Ort::Value::CreateTensor<float>(d->memInfo, input.data(), input.size(), xShape, 3));
    if (d->encLengthType == ONNX_TENSOR_ELEMENT_DATA_TYPE_INT32) {
        in.push_back(Ort::Value::CreateTensor<int32_t>(d->memInfo, &len32, 1, lShape, 1));
    } else {
        in.push_back(Ort::Value::CreateTensor<int64_t>(d->memInfo, &len64, 1, lShape, 1));
    }
    auto out = d->encoder->Run(Ort::RunOptions{nullptr}, d->encIn.ptrs.data(), in.data(), in.size(), d->encOut.ptrs.data(), d->encOut.ptrs.size());
    auto encShape = out[0].GetTensorTypeAndShapeInfo().GetShape(); // [1, D, T]
    const int dim = int(encShape[1]);
    int encFrames = int(encShape[2]);
    if (out.size() > 1) {
        auto lt = out[1].GetTensorTypeAndShapeInfo().GetElementType();
        encFrames = lt == ONNX_TENSOR_ELEMENT_DATA_TYPE_INT32 ? out[1].GetTensorData<int32_t>()[0] : int(out[1].GetTensorData<int64_t>()[0]);
    }
    const float *enc = out[0].GetTensorData<float>();
    std::vector<float> encT(size_t(encFrames) * dim);
    const int stride = int(encShape[2]);
    for (int t = 0; t < encFrames; ++t) {
        for (int k = 0; k < dim; ++k) {
            encT[size_t(t) * dim + k] = enc[size_t(k) * stride + t];
        }
    }
    if (timing) {
        timing->encoderMs = msSince(t1);
    }

    auto t2 = Clock::now();
    Private::DecoderState state;
    state.h.assign(size_t(d->predLayers) * d->predHidden, 0.0f);
    state.c = state.h;
    state = d->runDecoder(d->blank, state);

    std::vector<int> result;
    int64_t eShape[3] = {1, dim, 1};
    const int maxSymbols = d->tdt ? 5 : 10;
    int t = 0;
    int emittedHere = 0;
    while (t < encFrames) {
        std::vector<Ort::Value> jin;
        jin.push_back(Ort::Value::CreateTensor<float>(d->memInfo, encT.data() + size_t(t) * dim, dim, eShape, 3));
        jin.push_back(Ort::Value::CreateTensor<float>(d->memInfo, state.out.data(), state.out.size(), state.outShape.data(), state.outShape.size()));
        auto jout = d->joiner->Run(Ort::RunOptions{nullptr}, d->joinIn.ptrs.data(), jin.data(), jin.size(), d->joinOut.ptrs.data(), 1);
        auto info = jout[0].GetTensorTypeAndShapeInfo();
        const float *logits = jout[0].GetTensorData<float>();
        const int outSize = int(info.GetShape().back());
        const int y = int(std::max_element(logits, logits + d->vocabSize) - logits);
        int skip = 1;
        if (d->tdt) {
            const float *dur = logits + d->vocabSize;
            skip = int(std::max_element(dur, dur + (outSize - d->vocabSize)) - dur);
            // After an emitted token advance at most one frame: the predicted durations of the
            // quantised models overshoot and drop the rest of the word otherwise
            if (y != d->blank && skip > 1) {
                skip = 1;
            }
        }
        if (y != d->blank) {
            result.push_back(y);
            state = d->runDecoder(y, state);
            ++emittedHere;
        }
        if (d->tdt) {
            if (skip > 0) {
                emittedHere = 0;
            }
            if (emittedHere >= maxSymbols || (y == d->blank && skip == 0)) {
                emittedHere = 0;
                skip = 1;
            }
            t += skip;
        } else {
            if (y == d->blank || emittedHere >= maxSymbols) {
                emittedHere = 0;
                ++t;
            }
        }
    }
    if (timing) {
        timing->decoderMs = msSince(t2);
    }

    std::string text;
    for (int id : result) {
        if (id < int(d->tokens.size())) {
            text += d->tokens[id];
        }
    }
    // SentencePiece word boundary marker U+2581
    std::string clean;
    for (size_t i = 0; i < text.size();) {
        if (i + 2 < text.size() && (unsigned char)text[i] == 0xE2 && (unsigned char)text[i + 1] == 0x96 && (unsigned char)text[i + 2] == 0x81) {
            clean += ' ';
            i += 3;
        } else {
            clean += text[i++];
        }
    }
    const auto first = clean.find_first_not_of(' ');
    return first == std::string::npos ? std::string() : clean.substr(first);
}

} // namespace speech
