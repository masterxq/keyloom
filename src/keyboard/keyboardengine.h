/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include "layout.h"

#include <QElapsedTimer>
#include <QObject>
#include <qqmlintegration.h>

class FieldSession;
class Assist;

/**
 * Meaning of the keys: layout for the language, the field and the page, shift and caps lock, automatic
 * capitals from the text before the cursor, and what a key does. Also holds which view the panel shows
 * (keys or a page of the "more" level).
 */
class KeyboardEngine : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by the keyboard")

    Q_PROPERTY(int shiftState READ shiftState NOTIFY shiftChanged)
    Q_PROPERTY(QString language READ language NOTIFY languageChanged)
    Q_PROPERTY(QString languageName READ languageName NOTIFY languageChanged)
    Q_PROPERTY(QStringList enabledLanguages READ enabledLanguages NOTIFY languageChanged)
    Q_PROPERTY(QString view READ view WRITE setView NOTIFY viewChanged)

public:
    enum ShiftState {
        ShiftOff,
        ShiftOnce, ///< set by the user, released after one character
        ShiftAuto, ///< capital at the start of a sentence or word
        CapsLock,
    };
    Q_ENUM(ShiftState)

    KeyboardEngine(FieldSession *session, Assist *assist, QObject *parent = nullptr);

    const keyboard::Layout &layout() const
    {
        return m_layout;
    }
    keyboard::Page page() const
    {
        return m_page;
    }
    int shiftState() const
    {
        return m_shift;
    }
    bool upper() const
    {
        return m_shift != ShiftOff;
    }
    /// Text the key shows and commits in the current shift state
    QString keyText(const keyboard::Key &key) const;
    /// Layout of @p page for the current language and field
    keyboard::Layout pageLayout(keyboard::Page page) const;
    /// Text of a key of @p layout in the current shift state
    QString keyText(const keyboard::Key &key, const keyboard::Layout &layout) const;
    QString applyShift(const QString &text) const;

    QString language() const
    {
        return m_language;
    }
    QString languageName() const;
    QStringList enabledLanguages() const;
    QString variantName() const;

    QString view() const
    {
        return m_view;
    }
    void setView(const QString &view);

    /// A key was tapped (or an alternative of it chosen, @p alternative >= 0)
    void activate(keyboard::Key key, int alternative = -1);
    /// Space bar swipe: one step of the cursor
    void cursorStep(int direction);

    Q_INVOKABLE void nextLanguage();

Q_SIGNALS:
    void layoutChanged();
    void shiftChanged();
    void languageChanged();
    void viewChanged();

private:
    void rebuild();
    void updateAutoShift();
    void setShift(ShiftState s);
    void loadLanguage();

    FieldSession *m_session;
    Assist *m_assist;
    keyboard::Layout m_layout;
    keyboard::Page m_page = keyboard::Page::Letters;
    core::FieldProfile::Variant m_variant = core::FieldProfile::Variant::Text;
    ShiftState m_shift = ShiftOff;
    QElapsedTimer m_lastShiftTap;
    QString m_autoSuppressedAt; // text before the cursor where the user turned automatic shift off
    bool m_autoSuppressed = false;
    QString m_language;
    QString m_view = QStringLiteral("keys");
    // What m_layout was built for
    bool m_built = false;
    QString m_builtLanguage;
    core::FieldProfile::Variant m_builtVariant = core::FieldProfile::Variant::Text;
    keyboard::Page m_builtPage = keyboard::Page::Letters;
};
