/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "keyboardassist.h"
#include "config-keyloom.h"
#include "inputplugin.h"
#include "keyloomsettings.h"
#include "logging.h"

#include <KLocalizedString>
#include <KSystemClipboard>

#include <QLocale>
#include <QMimeData>
#include <QStandardPaths>

namespace
{
bool isSeparator(QChar c)
{
    return c.isSpace() || c.isPunct();
}

// Languages with model packages (keyloom-prediction-<code>, keyloom-speech-<code>)
const QStringList ModelLanguages = {QStringLiteral("de"), QStringLiteral("en")};

QString languageName(const QString &locale)
{
    QString name = QLocale(locale).nativeLanguageName();
    if (name.isEmpty()) {
        return locale;
    }
    name[0] = name[0].toUpper();
    return name;
}
} // namespace

KeyboardAssist::KeyboardAssist(InputPlugin *input, QObject *parent)
    : QObject(parent)
    , m_input(input)
    , m_speech(std::make_unique<speech::SpeechController>())
{
    m_updateTimer.setSingleShot(true);
    m_updateTimer.setInterval(10);
    connect(&m_updateTimer, &QTimer::timeout, this, &KeyboardAssist::updateSuggestions);

    m_saveTimer.setInterval(5 * 60 * 1000);
    connect(&m_saveTimer, &QTimer::timeout, this, [this] {
        for (const auto &p : m_predictors) {
            p.second->saveUserData();
        }
    });
    m_saveTimer.start();

    connect(m_input, &InputPlugin::contextChanged, this, [this] {
        // Model packages may have been installed or removed meanwhile
        updateLanguage();
        m_localText.clear();
        if (m_speech->state() != speech::SpeechController::Idle && !m_input->hasContext()) {
            m_speech->cancel();
        }
        m_preeditActive = false;
        Q_EMIT predictionActiveChanged();
        Q_EMIT selectionChanged();
        scheduleUpdate();
    });
    connect(m_input, &InputPlugin::contentTypeChanged, this, [this] {
        Q_EMIT predictionActiveChanged();
        Q_EMIT speechAvailableChanged();
        Q_EMIT selectionChanged();
        if (secretField() && m_speech->state() != speech::SpeechController::Idle) {
            m_speech->cancel();
        }
        scheduleUpdate();
    });
    connect(m_input, &InputPlugin::surroundingTextChanged, this, [this] {
        Q_EMIT selectionChanged();
        scheduleUpdate();
    });
    connect(KSystemClipboard::instance(), &KSystemClipboard::changed, this, [this](QClipboard::Mode mode) {
        if (mode == QClipboard::Clipboard) {
            Q_EMIT canPasteChanged();
        }
    });

    connect(m_speech.get(), &speech::SpeechController::partialResult, this, [this](const QString &text) {
        m_input->setPreEditCursor(-1);
        m_input->setPreEditString(text.isEmpty() ? text : withLeadingSpace(text));
        m_preeditActive = !text.isEmpty();
    });
    connect(m_speech.get(), &speech::SpeechController::finalResult, this, &KeyboardAssist::commitSpeech);

    updateLanguage();
}

KeyboardAssist::~KeyboardAssist()
{
    for (const auto &p : m_predictors) {
        p.second->saveUserData();
    }
}

void KeyboardAssist::setLocale(const QString &locale)
{
    if (m_locale != locale) {
        m_locale = locale;
        updateLanguage();
        scheduleUpdate();
    }
}

void KeyboardAssist::updateLanguage()
{
    QString language = QLocale(m_locale.isEmpty() ? QLocale::system().name() : m_locale).name().section(QLatin1Char('_'), 0, 0);
    if (language.isEmpty() || language == QLatin1String("C")) {
        language = QStringLiteral("en");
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
                qCWarning(PlasmaKeyboard) << "cannot load the word prediction model" << lm;
            }
        }
    }
    const bool predictorChanged = predictor != m_predictor;
    m_predictor = predictor;

    if (changed && m_speech->state() != speech::SpeechController::Idle && m_speech->state() != speech::SpeechController::Error) {
        m_speech->cancel();
    }
    const bool speechBefore = speechAvailable();
    m_speech->setLanguage(language);
    if (changed || predictorChanged) {
        Q_EMIT predictionActiveChanged();
        scheduleUpdate();
    }
    if (speechBefore != speechAvailable()) {
        Q_EMIT speechAvailableChanged();
    }
    updateMissingInfo();
}

void KeyboardAssist::updateMissingInfo()
{
    QString info;
    // Named like the layout on the space bar ("British English")
    const QString name = languageName(m_locale.isEmpty() ? m_language : m_locale);
    if (!ModelLanguages.contains(m_language)) {
        info = i18nc("@info %1 language name",
                     "%1: the keyboard has no word suggestions and no dictation for this language yet. You can ask for them in a ticket on GitHub.",
                     name);
        if (!QStringLiteral(KEYLOOM_ISSUES_URL).isEmpty()) {
            info += QLatin1Char('\n') + QStringLiteral(KEYLOOM_ISSUES_URL);
        }
    } else {
        QStringList lines;
        if (!m_predictor) {
            lines << i18nc("@info %1 language name, %2 package name",
                           "%1: word suggestions need the package %2.",
                           name,
                           QStringLiteral("keyloom-prediction-") + m_language);
        }
        if (!m_speech->available()) {
            lines << i18nc("@info %1 language name, %2 package name",
                           "%1: dictation needs the package %2.",
                           name,
                           QStringLiteral("keyloom-speech-") + m_language);
        }
        info = lines.join(QLatin1Char('\n'));
    }
    if (info != m_missingInfo) {
        m_missingInfo = info;
        Q_EMIT missingInfoChanged();
    }
}

bool KeyboardAssist::predictionActive() const
{
    if (!m_input->hasContext() || !m_predictor) {
        return false;
    }
    if (secretField()) {
        return false;
    }
    switch (m_input->contentPurpose()) {
    case InputPlugin::content_purpose_normal:
    case InputPlugin::content_purpose_alpha:
    case InputPlugin::content_purpose_name:
        return true;
    default:
        return false;
    }
}

bool KeyboardAssist::secretField() const
{
    const auto hints = m_input->contentHint();
    return (hints & (InputPlugin::content_hint_password | InputPlugin::content_hint_sensitive_data | InputPlugin::content_hint_hidden_text))
        || m_input->contentPurpose() == InputPlugin::content_purpose_password;
}

bool KeyboardAssist::learningAllowed() const
{
    return predictionActive() && m_input->contentPurpose() != InputPlugin::content_purpose_name;
}

bool KeyboardAssist::speechAvailable() const
{
    // Dictated text shows as preedit and would be recognised from audio: not for secret fields
    return m_speech->available() && !secretField();
}

bool KeyboardAssist::canPaste() const
{
    const QMimeData *data = KSystemClipboard::instance()->mimeData(QClipboard::Clipboard);
    return data && data->hasText() && !data->text().isEmpty();
}

bool KeyboardAssist::hasSelection() const
{
    // No cut and copy of the text of secret fields
    return m_input->hasContext() && m_input->cursorPos() != m_input->anchorPos() && !secretField();
}

QString KeyboardAssist::textBeforeCursor() const
{
    const QByteArray utf8 = m_input->surroundingText().toUtf8();
    if (utf8.isEmpty()) {
        return m_localText;
    }
    const int cursor = qBound(0, int(m_input->cursorPos()), int(utf8.size()));
    return QString::fromUtf8(utf8.first(cursor));
}

QString KeyboardAssist::textAfterCursor() const
{
    const QByteArray utf8 = m_input->surroundingText().toUtf8();
    const int cursor = qBound(0, int(m_input->cursorPos()), int(utf8.size()));
    return QString::fromUtf8(utf8.mid(cursor));
}

void KeyboardAssist::scheduleUpdate()
{
    m_updateTimer.start();
}

void KeyboardAssist::updateSuggestions()
{
    QStringList list;
    if (predictionActive() && !hasSelection() && !m_preeditActive) {
        const auto sugg = m_predictor->suggest(textBeforeCursor(), 3, PlasmaKeyboardSettings::self()->autoCapitalizationEnabled());
        for (const auto &s : sugg) {
            list << s.text;
        }
    }
    if (list != m_suggestions) {
        m_suggestions = list;
        m_best = list.isEmpty() ? -1 : 0;
        Q_EMIT suggestionsChanged();
    }
}

void KeyboardAssist::acceptSuggestion(int index)
{
    if (index < 0 || index >= m_suggestions.size() || !m_input->hasContext()) {
        return;
    }
    const QString word = m_suggestions[index];
    const QString before = textBeforeCursor();
    const prediction::TextContext ctx = prediction::parseContext(before);
    const int prefixBytes = before.right(ctx.prefix.size()).toUtf8().size();
    // The rest of a word the cursor stands in is replaced as well
    QString after = textAfterCursor();
    int suffix = 0;
    while (suffix < after.size() && (after[suffix].isLetterOrNumber() || after[suffix] == QLatin1Char('-') || after[suffix] == QLatin1Char('\''))) {
        ++suffix;
    }
    const int suffixBytes = after.left(suffix).toUtf8().size();
    after = after.mid(suffix);
    if (prefixBytes + suffixBytes > 0) {
        m_input->deleteSurroundingText(-prefixBytes, prefixBytes + suffixBytes);
    }
    const bool spaceFollows = !after.isEmpty() && after[0].isSpace();
    const QString commit = spaceFollows ? word : word + QLatin1Char(' ');
    m_input->commit(commit);
    const QString newBefore = before.left(before.size() - ctx.prefix.size()) + word + QLatin1Char(' ');
    if (m_input->surroundingText().isEmpty()) {
        m_localText = newBefore;
    }
    if (learningAllowed()) {
        m_predictor->learn(newBefore);
    }
    scheduleUpdate();
}

void KeyboardAssist::aboutToCommit(const QString &text)
{
    if (text.isEmpty()) {
        return;
    }
    const QString before = textBeforeCursor();
    // A separator after a word completes it
    if (learningAllowed() && isSeparator(text[0]) && !before.isEmpty() && before.back().isLetterOrNumber()) {
        m_predictor->learn(before + text);
    }
    m_localText += text;
    if (m_localText.size() > 400) {
        m_localText = m_localText.right(300);
    }
}

void KeyboardAssist::backspaceSent()
{
    if (!m_localText.isEmpty()) {
        m_localText.chop(1);
    }
    scheduleUpdate();
}

void KeyboardAssist::panelHidden()
{
    if (m_speech->state() == speech::SpeechController::Listening || m_speech->state() == speech::SpeechController::Loading) {
        m_speech->stop();
    }
    if (m_predictor) {
        m_predictor->saveUserData();
    }
}

void KeyboardAssist::paste()
{
    const QMimeData *data = KSystemClipboard::instance()->mimeData(QClipboard::Clipboard);
    if (!data || !data->hasText() || !m_input->hasContext()) {
        return;
    }
    // A committed string replaces the selection of the client
    m_input->commit(data->text());
    scheduleUpdate();
}

void KeyboardAssist::copy()
{
    if (!hasSelection()) {
        return;
    }
    const QByteArray utf8 = m_input->surroundingText().toUtf8();
    const int a = qBound(0, int(std::min(m_input->cursorPos(), m_input->anchorPos())), int(utf8.size()));
    const int b = qBound(0, int(std::max(m_input->cursorPos(), m_input->anchorPos())), int(utf8.size()));
    auto *data = new QMimeData;
    data->setText(QString::fromUtf8(utf8.mid(a, b - a)));
    KSystemClipboard::instance()->setMimeData(data, QClipboard::Clipboard);
}

void KeyboardAssist::cut()
{
    if (!hasSelection()) {
        return;
    }
    copy();
    deleteSelection();
    scheduleUpdate();
}

void KeyboardAssist::deleteSelection()
{
    // text-input-v2 (Qt) and v3 count delete_surrounding_text from the edges of the selection, not
    // from the cursor, and an empty commit leaves the selection in place. A committed string replaces
    // the selection, so the selection becomes one space which is then deleted.
    m_input->commit(QStringLiteral(" "));
    m_input->deleteSurroundingText(-1, 1);
    m_input->commit(QString());
}

void KeyboardAssist::toggleSpeech()
{
    switch (m_speech->state()) {
    case speech::SpeechController::Listening:
    case speech::SpeechController::Loading:
        m_speech->stop();
        break;
    case speech::SpeechController::Finishing:
        break;
    default:
        m_speech->start();
        break;
    }
}

void KeyboardAssist::commitSpeech(const QString &text)
{
    if (!m_input->hasContext()) {
        return;
    }
    if (text.isEmpty()) {
        if (m_preeditActive) {
            m_input->setPreEditString(QString());
            m_preeditActive = false;
        }
        return;
    }
    const QString before = textBeforeCursor();
    const QString commit = withLeadingSpace(text);
    m_preeditActive = false;
    m_input->commit(commit);
    if (m_input->surroundingText().isEmpty()) {
        m_localText += commit;
    }
    if (learningAllowed()) {
        learnText(before, commit);
    }
    scheduleUpdate();
}

QString KeyboardAssist::withLeadingSpace(const QString &text) const
{
    // Dictated text continues the text before the cursor after a space
    const QString before = textBeforeCursor();
    if (!before.isEmpty() && !before.back().isSpace()) {
        return QLatin1Char(' ') + text;
    }
    return text;
}

void KeyboardAssist::learnText(const QString &before, const QString &text)
{
    // Learn every word of dictated text with its context
    QString acc = before;
    for (int i = 0; i < text.size(); ++i) {
        acc += text[i];
        const bool wordEnd = text[i].isLetterOrNumber() && (i + 1 == text.size() || isSeparator(text[i + 1]));
        if (wordEnd) {
            m_predictor->learn(acc + QLatin1Char(' '));
        }
    }
}
