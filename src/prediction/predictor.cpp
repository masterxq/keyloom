/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "predictor.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QTextStream>

#include <algorithm>
#include <cmath>

namespace prediction
{

namespace
{
const QString SentenceStartToken = QStringLiteral("<s>");
const QChar Sep = QChar(0x1f);

// Weight of the user model: LambdaMax * N / (N + LambdaHalf) for N learned words
constexpr double LambdaMax = 0.3;
constexpr double LambdaHalf = 300.0;
// Base probability of a word the base model does not know
constexpr double UnknownLog10 = -8.0;
// Error costs in log10 units
constexpr double CostNeighbour = 1.6;
constexpr double CostUmlaut = 0.8;
constexpr double CostDeletion = 2.2;
constexpr double CostInsertion = 2.0;
constexpr double CostTransposition = 1.6;
// Learned words need this many uses before they are suggested
constexpr int MinUserCount = 2;
constexpr int MaxCandidates = 40000;

bool isWordChar(QChar c)
{
    return c.isLetterOrNumber();
}

bool isJoiner(QChar c)
{
    return c == QLatin1Char('\'') || c == QLatin1Char('-') || c == QChar(0x2019);
}

bool isSentenceEnd(QChar c)
{
    return c == QLatin1Char('.') || c == QLatin1Char('!') || c == QLatin1Char('?') || c == QChar(0x2026) || c == QLatin1Char('\n');
}

QString normaliseWord(const QString &w)
{
    QString r = w;
    r.replace(QChar(0x2019), QLatin1Char('\''));
    return r;
}

QString capitalised(const QString &w)
{
    if (w.isEmpty()) {
        return w;
    }
    return w.left(1).toUpper() + w.mid(1);
}

bool isAllDigits(const QString &w)
{
    for (const QChar c : w) {
        if (!c.isDigit()) {
            return false;
        }
    }
    return true;
}
} // namespace

TextContext parseContext(const QString &text)
{
    TextContext ctx;
    int end = text.size();
    // Partial word directly before the cursor
    int start = end;
    while (start > 0) {
        const QChar c = text[start - 1];
        if (isWordChar(c)) {
            --start;
        } else if (isJoiner(c) && start - 2 >= 0 && isWordChar(text[start - 2])) {
            // inside a word ("don't", "e-mail") or typed right after it ("don'", "e-")
            --start;
        } else {
            break;
        }
    }
    ctx.prefix = normaliseWord(text.mid(start, end - start));

    // Preceding words of the same sentence
    QStringList words;
    int i = start;
    bool boundary = false;
    while (i > 0 && words.size() < 2) {
        const QChar c = text[i - 1];
        if (isSentenceEnd(c)) {
            boundary = true;
            break;
        }
        if (!isWordChar(c)) {
            --i;
            continue;
        }
        int j = i;
        while (j > 0 && (isWordChar(text[j - 1]) || (isJoiner(text[j - 1]) && j - 2 >= 0 && isWordChar(text[j - 2])))) {
            --j;
        }
        words.prepend(normaliseWord(text.mid(j, i - j)));
        i = j;
    }
    if (words.size() < 2) {
        // Sentence boundary or start of the text reached
        Q_UNUSED(boundary);
        words.prepend(SentenceStartToken);
    }
    ctx.sentenceStart = words.size() >= 1 && words.last() == SentenceStartToken;
    if (words.size() >= 2) {
        ctx.h2 = words[words.size() - 2];
        ctx.h1 = words[words.size() - 1];
    } else {
        ctx.h1 = words.value(0);
    }
    return ctx;
}

Predictor::Predictor(const QString &language)
    : m_language(language)
{
    // Letter rows of the layout; neighbours are the keys left, right and the overlapping keys of the rows above and below
    QStringList rows;
    if (language == QLatin1String("de")) {
        rows = {QStringLiteral("qwertzuiopü"), QStringLiteral("asdfghjklöä"), QStringLiteral("yxcvbnm")};
        m_letters = QStringLiteral("abcdefghijklmnopqrstuvwxyzäöüß");
        m_umlauts = true;
    } else {
        rows = {QStringLiteral("qwertyuiop"), QStringLiteral("asdfghjkl"), QStringLiteral("zxcvbnm")};
        m_letters = QStringLiteral("abcdefghijklmnopqrstuvwxyz");
    }
    const double rowOffset[] = {0.0, 0.25, 0.75};
    for (int r = 0; r < rows.size(); ++r) {
        for (int c = 0; c < rows[r].size(); ++c) {
            QString n;
            const double x = c + rowOffset[r];
            for (int r2 = std::max(0, r - 1); r2 <= std::min(int(rows.size()) - 1, r + 1); ++r2) {
                for (int c2 = 0; c2 < rows[r2].size(); ++c2) {
                    if (r2 == r && c2 == c) {
                        continue;
                    }
                    const double x2 = c2 + rowOffset[r2];
                    if ((r2 == r && std::abs(c2 - c) == 1) || (r2 != r && std::abs(x2 - x) <= 0.8)) {
                        n.append(rows[r2][c2]);
                    }
                }
            }
            m_neighbours.insert(rows[r][c], n);
        }
    }
}

bool Predictor::loadBaseModel(const QString &path)
{
    if (!m_base.load(QFile::encodeName(path).toStdString())) {
        return false;
    }
    std::vector<std::pair<float, int>> uni;
    uni.reserve(m_base.vocabularySize());
    for (int i = 2; i < m_base.vocabularySize(); ++i) {
        uni.emplace_back(m_base.unigramLogProb(i), i);
    }
    const size_t n = std::min<size_t>(400, uni.size());
    std::partial_sort(uni.begin(), uni.begin() + n, uni.end(), std::greater<>());
    m_topUnigrams.clear();
    for (size_t i = 0; i < n; ++i) {
        m_topUnigrams.push_back(uni[i].second);
    }
    return true;
}

void Predictor::setUserFile(const QString &path)
{
    m_userFile = path;
    m_uni.clear();
    m_bi.clear();
    m_tri.clear();
    m_biTotal.clear();
    m_triTotal.clear();
    m_uniTotal = 0;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return;
    }
    QTextStream in(&f);
    while (!in.atEnd()) {
        const QStringList p = in.readLine().split(QLatin1Char('\t'));
        if (p.size() == 3 && p[0] == QLatin1String("1")) {
            const int c = p[2].toInt();
            m_uni[p[1]] += c;
            m_uniTotal += c;
        } else if (p.size() == 4 && p[0] == QLatin1String("2")) {
            const int c = p[3].toInt();
            m_bi[p[1]][p[2]] += c;
            m_biTotal[p[1]] += c;
        } else if (p.size() == 5 && p[0] == QLatin1String("3")) {
            const int c = p[4].toInt();
            const QString h = p[1] + Sep + p[2];
            m_tri[h][p[3]] += c;
            m_triTotal[h] += c;
        }
    }
    m_dirty = false;
    m_userIndexValid = false;
}

bool Predictor::saveUserData()
{
    if (m_userFile.isEmpty() || !m_dirty) {
        return true;
    }
    QDir().mkpath(QFileInfo(m_userFile).absolutePath());
    QSaveFile f(m_userFile);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    QTextStream out(&f);
    for (auto it = m_uni.cbegin(); it != m_uni.cend(); ++it) {
        out << "1\t" << it.key() << '\t' << it.value() << '\n';
    }
    for (auto it = m_bi.cbegin(); it != m_bi.cend(); ++it) {
        for (auto w = it->cbegin(); w != it->cend(); ++w) {
            out << "2\t" << it.key() << '\t' << w.key() << '\t' << w.value() << '\n';
        }
    }
    for (auto it = m_tri.cbegin(); it != m_tri.cend(); ++it) {
        const QStringList h = it.key().split(Sep);
        for (auto w = it->cbegin(); w != it->cend(); ++w) {
            out << "3\t" << h.value(0) << '\t' << h.value(1) << '\t' << w.key() << '\t' << w.value() << '\n';
        }
    }
    out.flush();
    if (!f.commit()) {
        return false;
    }
    m_dirty = false;
    return true;
}

void Predictor::clearUserData()
{
    m_uni.clear();
    m_bi.clear();
    m_tri.clear();
    m_biTotal.clear();
    m_triTotal.clear();
    m_uniTotal = 0;
    m_dirty = true;
    m_userIndexValid = false;
    if (!m_userFile.isEmpty()) {
        QFile::remove(m_userFile);
        m_dirty = false;
    }
}

int Predictor::baseContextId(const QString &word, bool sentenceInitial) const
{
    if (word.isEmpty()) {
        return -1;
    }
    if (word == SentenceStartToken) {
        return NgramModel::SentenceStart;
    }
    const QByteArray u = word.toUtf8();
    int id = m_base.id(std::string_view(u.constData(), size_t(u.size())));
    if (id < 0 || sentenceInitial) {
        const QByteArray l = word.toLower().toUtf8();
        const int lid = m_base.id(std::string_view(l.constData(), size_t(l.size())));
        if (lid >= 0 && (id < 0 || m_base.unigramLogProb(lid) > m_base.unigramLogProb(id))) {
            id = lid;
        }
    }
    return id < 0 ? NgramModel::Unknown : id;
}

double Predictor::userWeight() const
{
    return LambdaMax * double(m_uniTotal) / (double(m_uniTotal) + LambdaHalf);
}

double Predictor::contextFactorLog10(const TextContext &) const
{
    // Factor applied to the base probability of a word the user never typed
    return std::log10(1.0 - userWeight());
}

double Predictor::userAdaptedLog10(const QString &w, double baseLog10, const TextContext &ctx) const
{
    // User model: Witten-Bell interpolation of the learned trigram, bigram and unigram counts,
    // mixed linearly with the base model
    const double lambda = userWeight();
    const double pb = std::pow(10.0, baseLog10);
    if (m_uniTotal <= 0) {
        return baseLog10;
    }
    const double p1 = m_uni.value(w) / double(m_uniTotal);
    double p2 = p1;
    if (const auto bi = m_bi.constFind(ctx.h1); bi != m_bi.cend() && !bi->isEmpty()) {
        const double n = bi->size();
        p2 = (bi->value(w) + n * p1) / (m_biTotal.value(ctx.h1) + n);
    }
    double p3 = p2;
    const QString h = ctx.h2 + Sep + ctx.h1;
    if (const auto tri = m_tri.constFind(h); tri != m_tri.cend() && !tri->isEmpty()) {
        const double n = tri->size();
        p3 = (tri->value(w) + n * p2) / (m_triTotal.value(h) + n);
    }
    return std::log10(std::max((1.0 - lambda) * pb + lambda * p3, 1e-30));
}

void Predictor::addPrefix(const QString &lowerPrefix, double cost, bool correction, QHash<int, Scored> &base, QHash<QString, Scored> &user) const
{
    if (base.size() > MaxCandidates) {
        return;
    }
    if (m_base.isLoaded()) {
        std::vector<int> ids;
        const QByteArray u = lowerPrefix.toUtf8();
        m_base.prefixMatches(std::string_view(u.constData(), size_t(u.size())), ids);
        for (int id : ids) {
            if (id < 2) {
                continue;
            }
            auto it = base.find(id);
            if (it == base.end()) {
                Scored s;
                s.baseId = id;
                s.cost = cost;
                s.correction = correction;
                base.insert(id, s);
            } else if (cost < it->cost) {
                it->cost = cost;
                it->correction = correction;
            }
        }
    }
    ensureUserIndex();
    auto lo = std::lower_bound(m_userIndex.begin(), m_userIndex.end(), lowerPrefix, [](const std::pair<QString, QString> &e, const QString &p) {
        return e.first < p;
    });
    for (auto it = lo; it != m_userIndex.end() && it->first.startsWith(lowerPrefix); ++it) {
        auto u = user.find(it->second);
        if (u == user.end()) {
            Scored s;
            s.text = it->second;
            s.cost = cost;
            s.correction = correction;
            user.insert(it->second, s);
        } else if (cost < u->cost) {
            u->cost = cost;
            u->correction = correction;
        }
    }
}

void Predictor::ensureUserIndex() const
{
    if (m_userIndexValid) {
        return;
    }
    m_userIndex.clear();
    for (auto it = m_uni.cbegin(); it != m_uni.cend(); ++it) {
        if (it.value() >= MinUserCount) {
            m_userIndex.emplace_back(it.key().toLower(), it.key());
        }
    }
    std::sort(m_userIndex.begin(), m_userIndex.end());
    m_userIndexValid = true;
}

void Predictor::collectFuzzy(const QString &p, QHash<int, Scored> &base, QHash<QString, Scored> &user) const
{
    static const QHash<QChar, QChar> umlaut = {
        {QLatin1Char('a'), QChar(0xe4)},
        {QLatin1Char('o'), QChar(0xf6)},
        {QLatin1Char('u'), QChar(0xfc)},
        {QChar(0xe4), QLatin1Char('a')},
        {QChar(0xf6), QLatin1Char('o')},
        {QChar(0xfc), QLatin1Char('u')},
    };
    const int n = p.size();
    for (int i = 0; i < n; ++i) {
        const QChar c = p[i];
        // Neighbouring keys
        const QString nb = m_neighbours.value(c);
        for (const QChar r : nb) {
            QString q = p;
            q[i] = r;
            addPrefix(q, CostNeighbour, true, base, user);
        }
        // Umlaut typed as plain vowel and vice versa, ss for sharp s
        if (m_umlauts && umlaut.contains(c)) {
            QString q = p;
            q[i] = umlaut.value(c);
            addPrefix(q, CostUmlaut, true, base, user);
        }
        if (m_umlauts && c == QLatin1Char('s') && i + 1 < n && p[i + 1] == QLatin1Char('s')) {
            addPrefix(p.left(i) + QChar(0xdf) + p.mid(i + 2), CostUmlaut, true, base, user);
        }
        // An extra key was hit
        if (n >= 3) {
            addPrefix(p.left(i) + p.mid(i + 1), CostDeletion, true, base, user);
        }
        // Two keys swapped
        if (i + 1 < n && p[i] != p[i + 1]) {
            QString q = p;
            std::swap(q[i], q[i + 1]);
            addPrefix(q, CostTransposition, true, base, user);
        }
    }
    // A key was missed (not at the end: that is a completion)
    if (n >= 3) {
        for (int i = 1; i < n; ++i) {
            for (const QChar l : std::as_const(m_letters)) {
                addPrefix(p.left(i) + l + p.mid(i), CostInsertion, true, base, user);
            }
        }
    }
}

QList<Suggestion> Predictor::suggest(const QString &textBeforeCursor, int max, bool capitalizeSentences) const
{
    const TextContext ctx = parseContext(textBeforeCursor.right(300));
    const bool h1Initial = !ctx.h2.isEmpty() && ctx.h2 == SentenceStartToken;
    const int h1 = baseContextId(ctx.h1, h1Initial);
    const int h2 = baseContextId(ctx.h2, false);

    QHash<int, Scored> base;
    QHash<QString, Scored> user;
    const QString lower = ctx.prefix.toLower();
    if (lower.isEmpty()) {
        if (m_base.isLoaded()) {
            std::vector<int> ids;
            m_base.continuations(h2, h1, ids);
            ids.insert(ids.end(), m_topUnigrams.begin(), m_topUnigrams.end());
            for (int id : ids) {
                if (id >= 2 && !base.contains(id)) {
                    Scored s;
                    s.baseId = id;
                    base.insert(id, s);
                }
            }
        }
        auto addUser = [&](const QHash<QString, int> &m) {
            for (auto it = m.cbegin(); it != m.cend(); ++it) {
                if (!user.contains(it.key()) && m_uni.value(it.key()) >= MinUserCount) {
                    Scored s;
                    s.text = it.key();
                    user.insert(it.key(), s);
                }
            }
        };
        if (auto it = m_bi.constFind(ctx.h1); it != m_bi.cend()) {
            addUser(*it);
        }
        if (auto it = m_tri.constFind(ctx.h2 + Sep + ctx.h1); it != m_tri.cend()) {
            addUser(*it);
        }
    } else {
        addPrefix(lower, 0.0, false, base, user);
        if (lower.size() >= 2) {
            collectFuzzy(lower, base, user);
        }
    }

    const double factor = contextFactorLog10(ctx);
    struct Ranked {
        QString text;
        double score;
        bool correction;
    };
    std::vector<Ranked> ranked;
    ranked.reserve(base.size() + user.size());
    for (auto it = base.cbegin(); it != base.cend(); ++it) {
        const std::string_view w = m_base.word(it->baseId);
        const QString text = QString::fromUtf8(w.data(), qsizetype(w.size()));
        if (user.contains(text)) {
            continue; // scored with the user counts below
        }
        const double lp = m_base.logProb(it->baseId, h2, h1);
        double score = lp - it->cost;
        if (m_uni.contains(text)) {
            score = userAdaptedLog10(text, lp, ctx) - it->cost;
        } else {
            score += factor;
        }
        ranked.push_back({text, score, it->correction});
    }
    for (auto it = user.cbegin(); it != user.cend(); ++it) {
        const QByteArray u = it->text.toUtf8();
        const int id = m_base.isLoaded() ? m_base.id(std::string_view(u.constData(), size_t(u.size()))) : -1;
        const double lp = id >= 2 ? m_base.logProb(id, h2, h1) : UnknownLog10;
        ranked.push_back({it->text, userAdaptedLog10(it->text, lp, ctx) - it->cost, it->correction});
    }
    std::sort(ranked.begin(), ranked.end(), [](const Ranked &a, const Ranked &b) {
        return a.score > b.score;
    });

    // Case of the output follows the typed prefix and the sentence start
    const bool typedUpper = !ctx.prefix.isEmpty() && ctx.prefix[0].isUpper();
    const bool typedAllCaps = ctx.prefix.size() >= 2 && ctx.prefix == ctx.prefix.toUpper() && ctx.prefix != ctx.prefix.toLower();
    QList<Suggestion> out;
    QStringList seen;
    for (const Ranked &r : ranked) {
        if (out.size() >= max) {
            break;
        }
        if (isAllDigits(r.text)) {
            continue;
        }
        QString text = r.text;
        if (typedAllCaps) {
            text = text.toUpper();
        } else if (typedUpper || (ctx.prefix.isEmpty() && ctx.sentenceStart && capitalizeSentences)) {
            text = capitalised(text);
        }
        const QString key = text.toLower();
        if (seen.contains(key)) {
            continue;
        }
        seen.append(key);
        out.append({text, r.score, r.correction});
    }
    return out;
}

void Predictor::learn(const QString &textBeforeCursor)
{
    // Drop the separator(s) typed after the word, then read the word and its context
    QString t = textBeforeCursor.right(300);
    int end = t.size();
    while (end > 0 && !isWordChar(t[end - 1])) {
        --end;
    }
    const TextContext ctx = parseContext(t.left(end));
    const QString w = ctx.prefix;
    if (w.isEmpty() || w.size() > 40 || isAllDigits(w)) {
        return;
    }
    QString word = w;
    if (ctx.sentenceStart && word[0].isUpper()) {
        // A capitalised sentence-initial word is stored lower-case when that form is known
        const QString lo = word.left(1).toLower() + word.mid(1);
        const QByteArray l = lo.toUtf8();
        const QByteArray u = word.toUtf8();
        const bool loKnown = m_uni.contains(lo) || (m_base.isLoaded() && m_base.id(std::string_view(l.constData(), size_t(l.size()))) >= 0);
        const bool upKnown = m_uni.contains(word) || (m_base.isLoaded() && m_base.id(std::string_view(u.constData(), size_t(u.size()))) >= 0);
        if (loKnown
            && (!upKnown
                || (m_base.isLoaded()
                    && m_base.unigramLogProb(m_base.id(std::string_view(l.constData(), size_t(l.size()))))
                        > m_base.unigramLogProb(m_base.id(std::string_view(u.constData(), size_t(u.size()))))))) {
            word = lo;
        }
    }
    m_uni[word] += 1;
    m_uniTotal += 1;
    if (!ctx.h1.isEmpty()) {
        m_bi[ctx.h1][word] += 1;
        m_biTotal[ctx.h1] += 1;
        if (!ctx.h2.isEmpty()) {
            const QString h = ctx.h2 + Sep + ctx.h1;
            m_tri[h][word] += 1;
            m_triTotal[h] += 1;
        }
    }
    m_dirty = true;
    m_userIndexValid = false;
}

bool Predictor::knows(const QString &word) const
{
    const QString lower = word.toLower();
    const QStringList forms = {word, lower, capitalised(lower)};
    for (const QString &f : forms) {
        if (m_uni.contains(f)) {
            return true;
        }
        if (m_base.isLoaded()) {
            const QByteArray u = f.toUtf8();
            if (m_base.id(std::string_view(u.constData(), size_t(u.size()))) >= 0) {
                return true;
            }
        }
    }
    return false;
}

void Predictor::forget(const QString &word)
{
    const int c = m_uni.take(word);
    m_uniTotal -= c;
    for (auto it = m_bi.begin(); it != m_bi.end(); ++it) {
        m_biTotal[it.key()] -= it->take(word);
    }
    for (auto it = m_tri.begin(); it != m_tri.end(); ++it) {
        m_triTotal[it.key()] -= it->take(word);
    }
    m_dirty = true;
    m_userIndexValid = false;
}

} // namespace prediction
