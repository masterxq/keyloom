/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "keyboardengine.h"

#include "assist/assist.h"
#include "core/fieldsession.h"
#include "keyloomsettings.h"

#include <QLocale>

#include <xkbcommon/xkbcommon-keysyms.h>

using namespace keyboard;
using core::FieldProfile;

namespace
{
// Two taps on shift within this time lock the capitals
constexpr int CapsLockTapMs = 350;

bool isSentenceEnd(QChar c)
{
    return c == QLatin1Char('.') || c == QLatin1Char('!') || c == QLatin1Char('?') || c == QChar(0x2026);
}

bool shouldCapitalize(const QString &before, FieldProfile::Caps caps)
{
    switch (caps) {
    case FieldProfile::Caps::None:
        return false;
    case FieldProfile::Caps::All:
        return true;
    case FieldProfile::Caps::Words:
        return before.isEmpty() || before.back().isSpace();
    case FieldProfile::Caps::Sentences:
        break;
    }
    if (before.isEmpty() || before.back() == QLatin1Char('\n')) {
        return true;
    }
    if (!before.back().isSpace()) {
        return false;
    }
    int i = before.size() - 1;
    while (i >= 0 && before.at(i).isSpace() && before.at(i) != QLatin1Char('\n')) {
        --i;
    }
    return i < 0 || before.at(i) == QLatin1Char('\n') || isSentenceEnd(before.at(i));
}
} // namespace

KeyboardEngine::KeyboardEngine(FieldSession *session, Assist *assist, QObject *parent)
    : QObject(parent)
    , m_session(session)
    , m_assist(assist)
{
    loadLanguage();
    rebuild();

    connect(m_session, &FieldSession::textChanged, this, &KeyboardEngine::updateAutoShift);
    connect(m_session, &FieldSession::profileChanged, this, [this] {
        if (m_session->profile().variant != m_variant) {
            m_variant = m_session->profile().variant;
            m_page = Page::Letters;
            rebuild();
        }
        updateAutoShift();
    });
    connect(m_session, &FieldSession::fieldChanged, this, [this] {
        m_shift = ShiftOff;
        m_autoSuppressed = false;
        m_variant = m_session->profile().variant;
        m_page = Page::Letters;
        if (!m_session->active()) {
            setView(QStringLiteral("keys"));
        }
        rebuild();
        updateAutoShift();
        Q_EMIT shiftChanged();
    });
    connect(KeyloomSettings::self(), &KeyloomSettings::enabledLanguagesChanged, this, [this] {
        loadLanguage();
        rebuild();
    });
}

QStringList KeyboardEngine::enabledLanguages() const
{
    QStringList out;
    const QStringList available = languages();
    for (const QString &l : KeyloomSettings::self()->enabledLanguages()) {
        const QString code = l.section(QLatin1Char('_'), 0, 0);
        if (available.contains(code) && !out.contains(code)) {
            out.append(code);
        }
    }
    return out.isEmpty() ? available : out;
}

void KeyboardEngine::loadLanguage()
{
    const QStringList enabled = enabledLanguages();
    QString lang = KeyloomSettings::self()->language();
    if (!enabled.contains(lang)) {
        const QString system = QLocale::system().name().section(QLatin1Char('_'), 0, 0);
        lang = enabled.contains(system) ? system : enabled.first();
    }
    if (lang != m_language) {
        m_language = lang;
        m_assist->setLanguage(lang);
        Q_EMIT languageChanged();
    }
}

void KeyboardEngine::nextLanguage()
{
    const QStringList enabled = enabledLanguages();
    const int i = int(enabled.indexOf(m_language));
    m_language = enabled.at((i + 1) % enabled.size());
    KeyloomSettings::self()->setLanguage(m_language);
    KeyloomSettings::self()->save();
    m_assist->setLanguage(m_language);
    rebuild();
    Q_EMIT languageChanged();
}

QString KeyboardEngine::languageName() const
{
    return keyboard::languageName(m_language);
}

QString KeyboardEngine::variantName() const
{
    switch (m_variant) {
    case FieldProfile::Variant::Email:
        return QStringLiteral("email");
    case FieldProfile::Variant::Url:
        return QStringLiteral("url");
    case FieldProfile::Variant::Number:
        return QStringLiteral("number");
    case FieldProfile::Variant::Phone:
        return QStringLiteral("phone");
    default:
        return QStringLiteral("text");
    }
}

void KeyboardEngine::setView(const QString &view)
{
    if (view == m_view) {
        return;
    }
    m_view = view;
    Q_EMIT viewChanged();
}

void KeyboardEngine::rebuild()
{
    // A reset of the field (also sent when the application moves the cursor) keeps the layout; an unchanged
    // layout must not end the touches on the keys (sliding on the space bar)
    if (m_built && m_builtLanguage == m_language && m_builtVariant == m_variant && m_builtPage == m_page) {
        return;
    }
    m_built = true;
    m_builtLanguage = m_language;
    m_builtVariant = m_variant;
    m_builtPage = m_page;
    m_layout = layoutFor(m_language, m_variant, m_page);
    Q_EMIT layoutChanged();
}

void KeyboardEngine::setShift(ShiftState s)
{
    if (s != m_shift) {
        m_shift = s;
        Q_EMIT shiftChanged();
    }
}

void KeyboardEngine::updateAutoShift()
{
    if (m_shift == ShiftOnce || m_shift == CapsLock) {
        return;
    }
    const QString before = m_session->mirror().textBeforeCursor();
    if (m_autoSuppressed) {
        if (before == m_autoSuppressedAt) {
            setShift(ShiftOff);
            return;
        }
        m_autoSuppressed = false;
    }
    const FieldProfile::Caps caps = m_session->profile().caps;
    const bool allowed = caps == FieldProfile::Caps::All || KeyloomSettings::self()->autoCapitalizationEnabled();
    const bool on = m_session->active() && allowed && shouldCapitalize(before, caps);
    setShift(on ? ShiftAuto : ShiftOff);
}

QString KeyboardEngine::applyShift(const QString &text) const
{
    if (!upper()) {
        return text;
    }
    if (text == QStringLiteral("ß")) {
        return QStringLiteral("ẞ");
    }
    return text.toUpper();
}

QString KeyboardEngine::keyText(const Key &key) const
{
    return keyText(key, m_layout);
}

QString KeyboardEngine::keyText(const Key &key, const Layout &layout) const
{
    if (key.action != Action::Char) {
        return key.label;
    }
    return layout.letters ? applyShift(key.text) : key.text;
}

Layout KeyboardEngine::pageLayout(Page page) const
{
    return page == m_page ? m_layout : layoutFor(m_language, m_variant, page);
}

void KeyboardEngine::activate(Key key, int alternative)
{
    switch (key.action) {
    case Action::Char: {
        QString t = alternative >= 0 && alternative < key.alternatives.size() ? key.alternatives.at(alternative) : key.text;
        if (m_layout.letters) {
            t = applyShift(t);
        }
        m_assist->typeText(t);
        if (m_shift == ShiftOnce || m_shift == ShiftAuto) {
            setShift(ShiftOff);
            updateAutoShift();
        }
        break;
    }
    case Action::Shift: {
        const bool doubleTap = m_lastShiftTap.isValid() && m_lastShiftTap.elapsed() < CapsLockTapMs;
        m_lastShiftTap.restart();
        if (m_shift == CapsLock) {
            m_autoSuppressed = true;
            m_autoSuppressedAt = m_session->mirror().textBeforeCursor();
            setShift(ShiftOff);
        } else if (doubleTap) {
            setShift(CapsLock);
        } else if (m_shift == ShiftOff) {
            setShift(ShiftOnce);
        } else {
            m_autoSuppressed = true;
            m_autoSuppressedAt = m_session->mirror().textBeforeCursor();
            setShift(ShiftOff);
        }
        break;
    }
    case Action::Backspace:
        m_assist->backspace();
        break;
    case Action::Enter:
        m_assist->enter();
        break;
    case Action::Space:
        m_assist->typeText(QStringLiteral(" "));
        break;
    case Action::Symbols:
        m_page = Page::Symbols;
        rebuild();
        break;
    case Action::SymbolsMore:
        m_page = Page::SymbolsMore;
        rebuild();
        break;
    case Action::Letters:
        m_page = Page::Letters;
        rebuild();
        break;
    }
}

void KeyboardEngine::cursorStep(int direction)
{
    m_assist->moveCursor(direction);
}

#include "moc_keyboardengine.cpp"
