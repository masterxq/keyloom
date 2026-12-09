/*
    SPDX-FileCopyrightText: 2025 Devin Lin <devin@kde.org>
    SPDX-FileCopyrightText: 2026 masterxq

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include <KQuickManagedConfigModule>

#include "keyloomsettings.h"

/**
 * Settings of the keyboard: the languages the language switch goes through and the options that are also
 * on the settings page of the keyboard itself.
 */
class KeyloomKcm : public KQuickManagedConfigModule
{
    Q_OBJECT
    Q_PROPERTY(KeyloomSettings *settings READ settings CONSTANT)
    Q_PROPERTY(QVariantList languages READ languages NOTIFY languagesChanged)

public:
    KeyloomKcm(QObject *parent, const KPluginMetaData &metaData);

    KeyloomSettings *settings() const
    {
        return m_settings;
    }
    /// {code, name, enabled} of each language with a key arrangement
    QVariantList languages() const;
    Q_INVOKABLE void setLanguageEnabled(const QString &code, bool enabled);

Q_SIGNALS:
    void languagesChanged();

private:
    QStringList enabledLanguages() const;

    KeyloomSettings *m_settings;
};
