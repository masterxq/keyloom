/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "feedback.h"
#include "config-keyloom.h"
#include "keyloomsettings.h"

#if KEYLOOM_VIBRATION_ENABLED
#include "vibration.h"
#endif

#include <QSoundEffect>

Feedback::Feedback(QObject *parent)
    : QObject(parent)
{
    m_soundIdle.setSingleShot(true);
    m_soundIdle.setInterval(SoundIdleMs);
    connect(&m_soundIdle, &QTimer::timeout, this, [this] {
        delete m_sound;
        m_sound = nullptr;
    });
}

Feedback::~Feedback() = default;

void Feedback::keyDown()
{
    auto *settings = KeyloomSettings::self();
#if KEYLOOM_VIBRATION_ENABLED
    if (settings->vibrationEnabled()) {
        if (!m_vibration) {
            m_vibration = new Vibration(this);
        }
        m_vibration->vibrate(settings->vibrationMs());
    }
#endif
#if KEYLOOM_SOUND_ENABLED
    if (settings->soundEnabled()) {
        if (!m_sound) {
            m_sound = new QSoundEffect(this);
            m_sound->setSource(QUrl(QStringLiteral("qrc:/sounds/keyboard_tick2_quiet.wav")));
        }
        m_sound->play();
        m_soundIdle.start();
    }
#endif
}

#include "moc_feedback.cpp"
