/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "ngrammodel.h"

#include <QString>

#include <algorithm>
#include <cstring>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace prediction
{

namespace
{
constexpr float BackoffScale = 1.0f / 1000.0f;

size_t align4(size_t v)
{
    return (v + 3) & ~size_t(3);
}
} // namespace

NgramModel::~NgramModel()
{
    if (m_data) {
        munmap(const_cast<uint8_t *>(m_data), m_size);
    }
}

bool NgramModel::load(const std::string &path)
{
    const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size < 24) {
        close(fd);
        return false;
    }
    void *p = mmap(nullptr, size_t(st.st_size), PROT_READ, MAP_SHARED, fd, 0);
    close(fd);
    if (p == MAP_FAILED) {
        return false;
    }
    const auto *d = static_cast<const uint8_t *>(p);
    uint32_t hdr[6];
    std::memcpy(hdr, d, sizeof(hdr));
    if (std::memcmp(d, "MXLM", 4) != 0 || hdr[1] != 1) {
        munmap(p, size_t(st.st_size));
        return false;
    }
    m_vocab = hdr[2];
    m_bigrams = hdr[3];
    m_trigrams = hdr[4];
    const uint32_t blobSize = hdr[5];

    size_t off = 24;
    auto take = [&](size_t bytes) {
        const uint8_t *r = d + off;
        off += bytes;
        return r;
    };
    m_wordOffset = reinterpret_cast<const uint32_t *>(take(4 * (m_vocab + 1)));
    m_blob = reinterpret_cast<const char *>(take(blobSize));
    off = align4(off);
    m_uniLog = reinterpret_cast<const float *>(take(4 * m_vocab));
    m_uniBackoff = reinterpret_cast<const int16_t *>(take(2 * m_vocab));
    off = align4(off);
    m_biStart = reinterpret_cast<const uint32_t *>(take(4 * (m_vocab + 1)));
    m_biWord = reinterpret_cast<const uint32_t *>(take(4 * m_bigrams));
    m_biLog = reinterpret_cast<const int16_t *>(take(2 * m_bigrams));
    m_biBackoff = reinterpret_cast<const int16_t *>(take(2 * m_bigrams));
    off = align4(off);
    m_triStart = reinterpret_cast<const uint32_t *>(take(4 * (m_bigrams + 1)));
    m_triWord = reinterpret_cast<const uint32_t *>(take(4 * m_trigrams));
    m_triLog = reinterpret_cast<const int16_t *>(take(2 * m_trigrams));
    if (off > size_t(st.st_size)) {
        munmap(p, size_t(st.st_size));
        return false;
    }
    m_data = d;
    m_size = size_t(st.st_size);

    m_index.reserve(m_vocab);
    m_lower.resize(m_vocab);
    m_sortedByLower.resize(m_vocab);
    for (uint32_t i = 0; i < m_vocab; ++i) {
        const std::string_view w = word(int(i));
        m_index.emplace(w, int(i));
        m_lower[i] = QString::fromUtf8(w.data(), qsizetype(w.size())).toLower().toStdString();
        m_sortedByLower[i] = int(i);
    }
    std::sort(m_sortedByLower.begin(), m_sortedByLower.end(), [this](int a, int b) {
        return m_lower[a] < m_lower[b];
    });
    return true;
}

std::string_view NgramModel::word(int id) const
{
    if (id < 0 || uint32_t(id) >= m_vocab) {
        return {};
    }
    return std::string_view(m_blob + m_wordOffset[id], m_wordOffset[id + 1] - m_wordOffset[id]);
}

int NgramModel::id(std::string_view w) const
{
    const auto it = m_index.find(w);
    return it == m_index.end() ? -1 : it->second;
}

int NgramModel::findBigram(int w1, int w2) const
{
    if (w1 < 0 || w2 < 0) {
        return -1;
    }
    const uint32_t *begin = m_biWord + m_biStart[w1];
    const uint32_t *end = m_biWord + m_biStart[w1 + 1];
    const uint32_t *it = std::lower_bound(begin, end, uint32_t(w2));
    if (it == end || *it != uint32_t(w2)) {
        return -1;
    }
    return int(it - m_biWord);
}

float NgramModel::unigramLogProb(int w) const
{
    if (w < 0 || uint32_t(w) >= m_vocab) {
        return m_uniLog[Unknown];
    }
    return m_uniLog[w];
}

float NgramModel::logProb(int w, int h2, int h1) const
{
    if (w < 0 || uint32_t(w) >= m_vocab) {
        w = Unknown;
    }
    float backoff = 0.0f;
    if (h1 >= 0) {
        if (h2 >= 0) {
            const int b = findBigram(h2, h1);
            if (b >= 0) {
                const uint32_t *begin = m_triWord + m_triStart[b];
                const uint32_t *end = m_triWord + m_triStart[b + 1];
                const uint32_t *it = std::lower_bound(begin, end, uint32_t(w));
                if (it != end && *it == uint32_t(w)) {
                    return m_triLog[it - m_triWord] * BackoffScale;
                }
                backoff += m_biBackoff[b] * BackoffScale;
            }
        }
        const int b = findBigram(h1, w);
        if (b >= 0) {
            return backoff + m_biLog[b] * BackoffScale;
        }
        backoff += m_uniBackoff[h1] * BackoffScale;
    }
    return backoff + m_uniLog[w];
}

void NgramModel::continuations(int h2, int h1, std::vector<int> &out) const
{
    if (h1 < 0) {
        return;
    }
    if (h2 >= 0) {
        const int b = findBigram(h2, h1);
        if (b >= 0) {
            for (uint32_t i = m_triStart[b]; i < m_triStart[b + 1]; ++i) {
                out.push_back(int(m_triWord[i]));
            }
        }
    }
    for (uint32_t i = m_biStart[h1]; i < m_biStart[h1 + 1]; ++i) {
        out.push_back(int(m_biWord[i]));
    }
}

void NgramModel::prefixMatches(std::string_view lowerPrefix, std::vector<int> &out) const
{
    auto lo = std::lower_bound(m_sortedByLower.begin(), m_sortedByLower.end(), lowerPrefix, [this](int id, std::string_view p) {
        return std::string_view(m_lower[id]) < p;
    });
    for (auto it = lo; it != m_sortedByLower.end(); ++it) {
        const std::string &l = m_lower[*it];
        if (l.compare(0, lowerPrefix.size(), lowerPrefix) != 0) {
            break;
        }
        out.push_back(*it);
    }
}

} // namespace prediction
