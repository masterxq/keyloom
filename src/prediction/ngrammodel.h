/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace prediction
{

/**
 * Read-only word trigram model in backoff form, memory mapped.
 *
 * File layout (little endian, written by tools/lm/build_lm.py):
 *   char magic[4] = "MXLM"; u32 version = 1; u32 V; u32 B; u32 T; u32 blobSize
 *   u32 wordOffset[V + 1]; char blob[blobSize]; padding to 4
 *   f32 unigramLog10[V]; i16 unigramBackoff[V] (1/1000 log10); padding to 4
 *   u32 bigramStart[V + 1]; u32 bigramWord[B]; i16 bigramLog10[B]; i16 bigramBackoff[B]
 *   u32 trigramStart[B + 1]; u32 trigramWord[T]; i16 trigramLog10[T]
 * Bigrams are sorted by (w1, w2), trigrams by (w1, w2, w3). Id 0 is <unk>, id 1 is <s>.
 */
class NgramModel
{
public:
    static constexpr int Unknown = 0;
    static constexpr int SentenceStart = 1;

    NgramModel() = default;
    ~NgramModel();
    NgramModel(const NgramModel &) = delete;
    NgramModel &operator=(const NgramModel &) = delete;

    bool load(const std::string &path);
    bool isLoaded() const
    {
        return m_data != nullptr;
    }

    int vocabularySize() const
    {
        return int(m_vocab);
    }
    std::string_view word(int id) const;
    /// Exact (case sensitive) lookup, -1 when the form is not in the vocabulary.
    int id(std::string_view word) const;

    /// log10 P(w | h2 h1); h2 or h1 may be -1 (no context).
    float logProb(int w, int h2, int h1) const;
    float unigramLogProb(int w) const;

    /// Words seen after the context (trigram continuations, then bigram continuations of h1).
    void continuations(int h2, int h1, std::vector<int> &out) const;

    /// Ids of all words whose lower-case form starts with @p lowerPrefix (UTF-8).
    void prefixMatches(std::string_view lowerPrefix, std::vector<int> &out) const;
    std::string_view lowerWord(int id) const
    {
        return m_lower[id];
    }

private:
    int findBigram(int w1, int w2) const;

    const uint8_t *m_data = nullptr;
    size_t m_size = 0;
    uint32_t m_vocab = 0, m_bigrams = 0, m_trigrams = 0;
    const uint32_t *m_wordOffset = nullptr;
    const char *m_blob = nullptr;
    const float *m_uniLog = nullptr;
    const int16_t *m_uniBackoff = nullptr;
    const uint32_t *m_biStart = nullptr;
    const uint32_t *m_biWord = nullptr;
    const int16_t *m_biLog = nullptr;
    const int16_t *m_biBackoff = nullptr;
    const uint32_t *m_triStart = nullptr;
    const uint32_t *m_triWord = nullptr;
    const int16_t *m_triLog = nullptr;

    std::unordered_map<std::string_view, int> m_index;
    std::vector<std::string> m_lower;
    std::vector<int> m_sortedByLower;
};

} // namespace prediction
