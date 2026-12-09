/*
    SPDX-FileCopyrightText: 2025 Devin Lin <devin@kde.org>
    SPDX-FileCopyrightText: 2026 masterxq

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "keyloomkcm.h"

#include <QLocale>

K_PLUGIN_CLASS_WITH_JSON(KeyloomKcm, "kcm_keyloom.json")

namespace
{
// Languages with a key arrangement in the keyboard (src/keyboard/layout.cpp)
const QStringList Languages = {QStringLiteral("de"), QStringLiteral("en")};
}

KeyloomKcm::KeyloomKcm(QObject *parent, const KPluginMetaData &metaData)
    : KQuickManagedConfigModule(parent, metaData)
    , m_settings(KeyloomSettings::self())
{
    registerSettings(m_settings);
    connect(m_settings, &KeyloomSettings::enabledLanguagesChanged, this, &KeyloomKcm::languagesChanged);
}

QStringList KeyloomKcm::enabledLanguages() const
{
    const QStringList set = m_settings->enabledLanguages();
    QStringList out;
    for (const QString &l : Languages) {
        if (set.isEmpty() || set.contains(l)) {
            out.append(l);
        }
    }
    return out;
}

QVariantList KeyloomKcm::languages() const
{
    const QStringList enabled = enabledLanguages();
    QVariantList out;
    for (const QString &l : Languages) {
        QString name = QLocale(l).nativeLanguageName();
        if (!name.isEmpty()) {
            name[0] = name[0].toUpper();
        }
        out.append(QVariantMap{{QStringLiteral("code"), l}, {QStringLiteral("name"), name}, {QStringLiteral("enabled"), enabled.contains(l)}});
    }
    return out;
}

void KeyloomKcm::setLanguageEnabled(const QString &code, bool enabled)
{
    QStringList list = enabledLanguages();
    if (enabled && !list.contains(code)) {
        list.append(code);
    } else if (!enabled) {
        list.removeAll(code);
    }
    // At least one language stays
    if (list.isEmpty()) {
        Q_EMIT languagesChanged();
        return;
    }
    m_settings->setEnabledLanguages(list);
}

#include "keyloomkcm.moc"
