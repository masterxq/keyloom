/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include "ngrammodel.h"

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

namespace prediction
{

struct Suggestion {
    QString text;
    double score = 0; // log10
    bool correction = false; // does not start with the typed prefix
};

/**
 * Text before the cursor split into the word being typed and the two preceding words of the same sentence.
 */
struct TextContext {
    QString prefix; // partial word directly before the cursor, may be empty
    QString h2, h1; // preceding words; "<s>" at the start of a sentence, empty when unknown
    bool sentenceStart = true; // the prefix is the first word of a sentence
};

TextContext parseContext(const QString &textBeforeCursor);

/**
 * Word prediction: a base trigram model combined with counts learned from the user's own text.
 *
 * The probability of a word is the base model's P(w | h2 h1) mixed with a model of the user's own
 * text (interpolated trigram, bigram and unigram counts); the weight of the user model grows with the
 * amount of learned text. Candidates for a typed prefix are the words starting with it and,
 * for prefixes of two or more letters, words reachable with one keyboard neighbour substitution, umlaut
 * change, deletion, insertion or transposition, each with a cost in log10 units.
 */
class Predictor
{
public:
    /// @p language selects the key arrangement and the letter variants used for corrections ("de", "en", ...)
    explicit Predictor(const QString &language = QStringLiteral("de"));

    QString language() const
    {
        return m_language;
    }

    bool loadBaseModel(const QString &path);
    bool hasBaseModel() const
    {
        return m_base.isLoaded();
    }

    /// File for learned counts; loads it when it exists.
    void setUserFile(const QString &path);
    bool saveUserData();
    void clearUserData();
    bool userDataDirty() const
    {
        return m_dirty;
    }

    QList<Suggestion> suggest(const QString &textBeforeCursor, int max = 3, bool capitalizeSentences = true) const;

    /**
     * Learns the last complete word of @p textBeforeCursor (the text ends with the separator typed after it)
     * together with its sentence context.
     */
    void learn(const QString &textBeforeCursor);

    /// Removes a learned word and all n-grams ending in it.
    void forget(const QString &word);
    /// The word (in this or lower-case or capitalised form) is in the model or was learned
    bool knows(const QString &word) const;

private:
    struct Scored {
        QString text;
        int baseId = -1;
        double cost = 0;
        bool correction = false;
    };

    double userAdaptedLog10(const QString &w, double baseLog10, const TextContext &ctx) const;
    double contextFactorLog10(const TextContext &ctx) const;
    double userWeight() const;
    int baseContextId(const QString &word, bool sentenceInitial) const;
    void collectFuzzy(const QString &lowerPrefix, QHash<int, Scored> &base, QHash<QString, Scored> &user) const;
    void addPrefix(const QString &lowerPrefix, double cost, bool correction, QHash<int, Scored> &base, QHash<QString, Scored> &user) const;

    NgramModel m_base;
    std::vector<int> m_topUnigrams;

    QString m_userFile;
    QHash<QString, int> m_uni;
    QHash<QString, QHash<QString, int>> m_bi; // h1 -> w -> count
    QHash<QString, QHash<QString, int>> m_tri; // h2 \x1f h1 -> w -> count
    QHash<QString, int> m_biTotal, m_triTotal;
    qint64 m_uniTotal = 0;
    bool m_dirty = false;

    QString m_language;
    QHash<QChar, QString> m_neighbours;
    QString m_letters; // letters tried for a missed key
    bool m_umlauts = false; // German umlauts and sharp s

    // Learned words with at least MinUserCount uses, sorted by lower-case form; rebuilt after changes
    void ensureUserIndex() const;
    mutable std::vector<std::pair<QString, QString>> m_userIndex;
    mutable bool m_userIndexValid = false;
};

} // namespace prediction
