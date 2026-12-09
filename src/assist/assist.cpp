/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "assist.h"
#include "clipboard.h"
#include "config-keyloom.h"
#include "core/fieldsession.h"
#include "keyboard/layout.h"
#include "keyloomsettings.h"
#include "logging.h"

#include <KLocalizedString>

#include <QElapsedTimer>
#include <QStandardPaths>

#include <xkbcommon/xkbcommon-keysyms.h>

using core::FieldProfile;

namespace
{
// Languages with model packages (keyloom-prediction-<code>, keyloom-speech-<code>)
const QStringList ModelLanguages = {QStringLiteral("de"), QStringLiteral("en")};

bool isWordChar(QChar c)
{
    return c.isLetterOrNumber() || c == QLatin1Char('\'') || c == QLatin1Char('-') || c == QChar(0x2019);
}

bool isPunctuation(const QString &t)
{
    return t.size() == 1 && QStringLiteral(".,!?;:").contains(t.at(0));
}

bool isSeparator(const QString &t)
{
    return t == QLatin1String(" ") || t == QLatin1String("\n") || isPunctuation(t);
}

int wordCharsAfter(const QString &after)
{
    int n = 0;
    while (n < after.size() && isWordChar(after.at(n))) {
        ++n;
    }
    return n;
}
} // namespace

Assist::Assist(FieldSession *session, Clipboard *clipboard, QObject *parent)
    : QObject(parent)
    , m_session(session)
    , m_clipboard(clipboard)
    , m_speech(std::make_unique<speech::SpeechController>())
{
    m_updateTimer.setSingleShot(true);
    m_updateTimer.setInterval(10);
    connect(&m_updateTimer, &QTimer::timeout, this, &Assist::updateSuggestions);

    m_toastTimer.setSingleShot(true);
    m_toastTimer.setInterval(ToastMs);
    connect(&m_toastTimer, &QTimer::timeout, this, [this] {
        m_toast.clear();
        Q_EMIT toastChanged();
    });

    m_saveTimer.setInterval(5 * 60 * 1000);
    connect(&m_saveTimer, &QTimer::timeout, this, [this] {
        for (const auto &p : m_predictors) {
            p.second->saveUserData();
        }
    });
    m_saveTimer.start();

    connect(m_session, &FieldSession::textChanged, this, &Assist::scheduleUpdate);
    connect(m_session, &FieldSession::profileChanged, this, [this] {
        if (m_session->secret() && m_speech->state() != speech::SpeechController::Idle) {
            m_speech->cancel();
        }
        scheduleUpdate();
        Q_EMIT speechAvailableChanged();
        Q_EMIT chipChanged();
    });
    connect(m_session, &FieldSession::externalChange, this, [this] {
        m_revert.valid = false;
        m_autoSpace = false;
    });
    connect(m_session, &FieldSession::fieldChanged, this, [this] {
        // Dictation, corrections and the dismissed chip belong to the field
        if (m_speech->state() != speech::SpeechController::Idle && m_speech->state() != speech::SpeechController::Error) {
            m_speech->cancel();
        }
        m_revert.valid = false;
        m_autoSpace = false;
        m_chipDismissed = false;
        if (m_session->active()) {
            m_clipboard->checkLocked();
        }
        // Model packages may have been installed meanwhile
        setLanguage(m_language);
        scheduleUpdate();
        Q_EMIT chipChanged();
        Q_EMIT speechAvailableChanged();
    });
    connect(m_clipboard, &Clipboard::changed, this, [this] {
        if (m_clipboard->fresh()) {
            m_chipDismissed = false;
        }
        Q_EMIT chipChanged();
    });
    connect(m_clipboard, &Clipboard::lockedChanged, this, &Assist::chipChanged);

    connect(m_speech.get(), &speech::SpeechController::partialResult, this, [this](const QString &text) {
        m_session->setPreview(text.isEmpty() ? text : withLeadingSpace(text));
        scheduleUpdate();
    });
    connect(m_speech.get(), &speech::SpeechController::finalResult, this, &Assist::commitSpeech);
    connect(m_speech.get(), &speech::SpeechController::stateChanged, this, [this] {
        scheduleUpdate();
        Q_EMIT chipChanged();
    });
    connect(KeyloomSettings::self(), &KeyloomSettings::suggestionsEnabledChanged, this, &Assist::scheduleUpdate);
    connect(KeyloomSettings::self(), &KeyloomSettings::microphoneInStripChanged, this, &Assist::speechAvailableChanged);
}

Assist::~Assist()
{
    for (const auto &p : m_predictors) {
        p.second->saveUserData();
    }
}

void Assist::setLanguage(const QString &language)
{
    if (language.isEmpty()) {
        return;
    }
    const bool changed = language != m_language;
    if (changed && m_predictor) {
        m_predictor->saveUserData();
    }
    m_language = language;

    prediction::Predictor *predictor = nullptr;
    if (auto it = m_predictors.find(language); it != m_predictors.end()) {
        predictor = it->second.get();
    } else {
        const QString lm = QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("keyloom/prediction/%1.lm").arg(language));
        if (!lm.isEmpty()) {
            auto p = std::make_unique<prediction::Predictor>(language);
            if (p->loadBaseModel(lm)) {
                p->setUserFile(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/learned-%1.tsv").arg(language));
                predictor = p.get();
                m_predictors[language] = std::move(p);
            } else {
                qCWarning(KEYLOOM) << "cannot load the word prediction model" << lm;
            }
        }
    }
    m_predictor = predictor;
    if (changed && m_speech->state() != speech::SpeechController::Idle && m_speech->state() != speech::SpeechController::Error) {
        m_speech->cancel();
    }
    m_speech->setLanguage(language);
    m_revert.valid = false;
    scheduleUpdate();
    Q_EMIT speechAvailableChanged();
    updateMissingInfo();
}

void Assist::updateMissingInfo()
{
    QString info;
    const QString name = keyboard::languageName(m_language);
    if (!ModelLanguages.contains(m_language)) {
        info = i18nc("@info %1 language name", "%1: no word suggestions and no dictation for this language yet. You can ask for them in a ticket.", name);
        if (!QStringLiteral(KEYLOOM_ISSUES_URL).isEmpty()) {
            info += QLatin1Char('\n') + QStringLiteral(KEYLOOM_ISSUES_URL);
        }
    } else {
        QStringList lines;
        if (!m_predictor) {
            lines << i18nc("@info %1 package name", "Word suggestions need the package %1.", QStringLiteral("keyloom-prediction-") + m_language);
        }
        if (!m_speech->available()) {
            lines << i18nc("@info %1 package name", "Dictation needs the package %1.", QStringLiteral("keyloom-speech-") + m_language);
        }
        info = lines.join(QLatin1Char('\n'));
    }
    if (info != m_missingInfo) {
        m_missingInfo = info;
        Q_EMIT missingInfoChanged();
    }
}

bool Assist::predictionActive() const
{
    return m_session->active() && m_predictor && m_session->profile().predict && KeyloomSettings::self()->suggestionsEnabled();
}

bool Assist::learningAllowed() const
{
    return predictionActive() && m_session->profile().learn && KeyloomSettings::self()->learningEnabled();
}

bool Assist::dictating() const
{
    const auto s = m_speech->state();
    return s == speech::SpeechController::Loading || s == speech::SpeechController::Listening || s == speech::SpeechController::Finishing;
}

bool Assist::speechAvailable() const
{
    // Dictated text shows as a preview and comes from audio: not for secret fields
    return m_speech->available() && m_session->active() && !m_session->secret();
}

bool Assist::microphoneVisible() const
{
    return speechAvailable() && KeyloomSettings::self()->microphoneInStrip();
}

bool Assist::chipVisible() const
{
    if (!m_session->active() || m_chipDismissed || m_clipboard->locked() || !m_clipboard->fresh() || dictating()) {
        return false;
    }
    // Secrets of password managers only as a paste button without text in password fields
    return !m_clipboard->secret() || m_session->secret();
}

bool Assist::chipTextless() const
{
    return m_session->secret();
}

QString Assist::chipText() const
{
    return chipVisible() && !chipTextless() ? m_clipboard->text() : QString();
}

void Assist::dismissChip()
{
    if (!m_chipDismissed) {
        m_chipDismissed = true;
        Q_EMIT chipChanged();
    }
}

void Assist::scheduleUpdate()
{
    m_updateTimer.start();
}

void Assist::updateSuggestions()
{
    QElapsedTimer took;
    took.start();
    QStringList list;
    const core::TextMirror &mirror = m_session->mirror();
    if (predictionActive() && !mirror.state().hasSelection() && !m_session->hasPreview() && !dictating()) {
        // Suggestions for the whole word at the cursor: the part after the cursor counts as typed
        const QString after = mirror.textAfterCursor();
        const QString text = mirror.textBeforeCursor() + after.left(wordCharsAfter(after));
        const bool capitalize = m_session->profile().caps == FieldProfile::Caps::Sentences && KeyloomSettings::self()->autoCapitalizationEnabled();
        const auto sugg = m_predictor->suggest(text, 3, capitalize);
        for (const auto &s : sugg) {
            list << s.text;
        }
        qCDebug(KEYLOOM) << "suggestions in" << took.elapsed() << "ms";
    }
    if (list != m_suggestions) {
        m_suggestions = list;
        Q_EMIT suggestionsChanged();
    }
}

void Assist::learn(const QString &textBeforeCursor)
{
    if (!learningAllowed()) {
        return;
    }
    m_predictor->learn(textBeforeCursor);
    ++m_learnCount;
}

QString Assist::correction() const
{
    if (!predictionActive() || !m_session->profile().autoCorrect || !KeyloomSettings::self()->autoCorrectEnabled() || m_session->mirror().hasPending()) {
        return {};
    }
    const core::TextMirror &mirror = m_session->mirror();
    if (mirror.state().hasSelection() || wordCharsAfter(mirror.textAfterCursor()) > 0) {
        return {};
    }
    const QString before = mirror.textBeforeCursor();
    const QString typed = prediction::parseContext(before).prefix;
    if (typed.size() < 3 || m_noCorrect.contains(typed.toLower()) || m_predictor->knows(typed)) {
        return {};
    }
    for (const QChar c : typed) {
        if (!c.isLetter()) {
            return {};
        }
    }
    const auto sugg = m_predictor->suggest(before, 3, false);
    if (sugg.isEmpty() || !sugg.first().correction) {
        return {};
    }
    const auto &best = sugg.first();
    if (sugg.size() > 1 && best.score - sugg.at(1).score < AutoCorrectMargin) {
        return {};
    }
    if (std::abs(int(best.text.size()) - int(typed.size())) > 1 || best.text.toLower() == typed.toLower()) {
        return {};
    }
    // A capital typed first stays; otherwise the form of the model (German nouns are capitalised)
    QString out = best.text;
    if (typed.at(0).isUpper()) {
        out[0] = out[0].toUpper();
    }
    return out;
}

void Assist::typeText(const QString &text)
{
    if (!m_session->active() || text.isEmpty()) {
        return;
    }
    dismissChip();
    const QString before = m_session->mirror().textBeforeCursor();
    // Punctuation after a chosen suggestion goes before its space
    if (m_autoSpace && isPunctuation(text) && before.endsWith(QLatin1Char(' '))) {
        m_autoSpace = false;
        m_revert.valid = false;
        m_session->replaceAround(1, 0, text + QLatin1Char(' '));
        return;
    }
    m_autoSpace = false;
    m_revert.valid = false;
    if (isSeparator(text)) {
        const QString corrected = correction();
        if (!corrected.isEmpty()) {
            const QString typed = prediction::parseContext(before).prefix;
            m_session->replaceAround(int(typed.size()), 0, corrected + text);
            m_revert = {true, typed, corrected, text};
            return;
        }
        if (!before.isEmpty() && before.back().isLetterOrNumber()) {
            learn(before + text);
        }
    }
    m_session->commitText(text);
}

void Assist::backspace()
{
    if (!m_session->active()) {
        return;
    }
    dismissChip();
    m_autoSpace = false;
    if (m_revert.valid) {
        m_revert.valid = false;
        const QString done = m_revert.corrected + m_revert.separator;
        if (m_session->mirror().textBeforeCursor().endsWith(done)) {
            m_noCorrect.insert(m_revert.typed.toLower());
            m_session->replaceAround(int(done.size()), 0, m_revert.typed + m_revert.separator);
            return;
        }
    }
    m_session->sendKey(XKB_KEY_BackSpace);
}

void Assist::enter()
{
    if (!m_session->active()) {
        return;
    }
    dismissChip();
    m_autoSpace = false;
    m_revert.valid = false;
    const QString before = m_session->mirror().textBeforeCursor();
    if (!before.isEmpty() && before.back().isLetterOrNumber()) {
        learn(before + QLatin1Char('\n'));
    }
    m_session->sendKey(XKB_KEY_Return);
}

void Assist::moveCursor(int direction)
{
    m_autoSpace = false;
    m_revert.valid = false;
    m_session->sendKey(direction < 0 ? XKB_KEY_Left : XKB_KEY_Right);
}

void Assist::acceptSuggestion(int index)
{
    if (index < 0 || index >= m_suggestions.size() || !m_session->active()) {
        return;
    }
    dismissChip();
    const QString word = m_suggestions.at(index);
    const core::TextMirror &mirror = m_session->mirror();
    const QString before = mirror.textBeforeCursor();
    const QString after = mirror.textAfterCursor();
    const int prefix = int(prediction::parseContext(before).prefix.size());
    const int suffix = wordCharsAfter(after);
    const bool spaceFollows = suffix < after.size() && after.at(suffix).isSpace();
    m_revert.valid = false;
    m_session->replaceAround(prefix, suffix, spaceFollows ? word : word + QLatin1Char(' '));
    m_autoSpace = !spaceFollows;
    learn(before.left(before.size() - prefix) + word + QLatin1Char(' '));
}

void Assist::acceptChip()
{
    paste();
    dismissChip();
}

void Assist::copy()
{
    if (!m_session->canCopy()) {
        return;
    }
    m_clipboard->setText(m_session->mirror().selectedText());
    showToast(i18nc("@info:status", "Copied"));
}

void Assist::cut()
{
    if (!m_session->canCopy()) {
        return;
    }
    m_clipboard->setText(m_session->mirror().selectedText());
    // The committed space replaces the selection and is deleted then: clients count deletions from the edges
    // of a selection, so the selection cannot be deleted directly
    m_session->commitText(QStringLiteral(" "));
    m_session->replaceAround(1, 0, QString());
}

void Assist::paste()
{
    if (!m_clipboard->hasText()) {
        showToast(i18nc("@info:status", "The clipboard is empty"));
        return;
    }
    m_autoSpace = false;
    m_revert.valid = false;
    m_session->commitText(m_clipboard->text());
}

void Assist::insertText(const QString &text)
{
    m_autoSpace = false;
    m_revert.valid = false;
    m_session->commitText(text);
}

void Assist::setClipboard(const QString &text)
{
    m_clipboard->setText(text);
    showToast(i18nc("@info:status", "In the clipboard"));
}

void Assist::editKey(const QString &name)
{
    static const QHash<QString, uint32_t> keys = {
        {QStringLiteral("left"), XKB_KEY_Left},
        {QStringLiteral("right"), XKB_KEY_Right},
        {QStringLiteral("home"), XKB_KEY_Home},
        {QStringLiteral("end"), XKB_KEY_End},
    };
    if (keys.contains(name)) {
        m_autoSpace = false;
        m_revert.valid = false;
        m_session->sendKey(keys.value(name));
    }
}

void Assist::shortcut(const QString &name)
{
    bool ok = false;
    if (name == QLatin1String("selectAll")) {
        ok = m_session->sendShortcut(XKB_KEY_a, true, false);
    } else if (name == QLatin1String("undo")) {
        ok = m_session->sendShortcut(XKB_KEY_z, true, false);
    } else if (name == QLatin1String("redo")) {
        ok = m_session->sendShortcut(XKB_KEY_z, true, true);
    }
    if (!ok) {
        showToast(i18nc("@info:status", "Not possible in this field"));
    }
}

void Assist::toggleSpeech()
{
    switch (m_speech->state()) {
    case speech::SpeechController::Listening:
    case speech::SpeechController::Loading:
        m_speech->stop();
        break;
    case speech::SpeechController::Finishing:
        break;
    default:
        if (speechAvailable()) {
            dismissChip();
            m_speech->start();
        }
        break;
    }
}

void Assist::clearLearned()
{
    for (const auto &p : m_predictors) {
        p.second->clearUserData();
        p.second->saveUserData();
    }
    scheduleUpdate();
    showToast(i18nc("@info:status", "Learned words deleted"));
}

void Assist::showToast(const QString &text)
{
    m_toast = text;
    m_toastTimer.start();
    Q_EMIT toastChanged();
}

void Assist::panelHidden()
{
    if (m_speech->state() == speech::SpeechController::Listening || m_speech->state() == speech::SpeechController::Loading) {
        m_speech->stop();
    }
    if (m_predictor) {
        m_predictor->saveUserData();
    }
}

void Assist::commitSpeech(const QString &text)
{
    if (!m_session->active()) {
        return;
    }
    if (text.isEmpty()) {
        if (m_session->hasPreview()) {
            m_session->setPreview(QString());
        }
        return;
    }
    const QString before = m_session->mirror().textBeforeCursor();
    const QString commit = withLeadingSpace(text);
    m_session->commitText(commit);
    if (learningAllowed()) {
        // Every dictated word with its context
        QString acc = before;
        for (int i = 0; i < commit.size(); ++i) {
            acc += commit.at(i);
            if (commit.at(i).isLetterOrNumber() && (i + 1 == commit.size() || !commit.at(i + 1).isLetterOrNumber())) {
                learn(acc + QLatin1Char(' '));
            }
        }
    }
}

QString Assist::withLeadingSpace(const QString &text) const
{
    const QString before = m_session->mirror().textBeforeCursor();
    if (!before.isEmpty() && !before.back().isSpace()) {
        return QLatin1Char(' ') + text;
    }
    return text;
}

#include "moc_assist.cpp"
