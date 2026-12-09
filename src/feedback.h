/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include <QObject>
#include <QTimer>
#include <qqmlintegration.h>

class QSoundEffect;
class Vibration;

/**
 * Key feedback: vibration through feedbackd and a click sound, each as set. The sound effect holds an
 * audio stream; it is created on the first click and released after a few seconds without clicks.
 */
class Feedback : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by the keyboard")

public:
    static constexpr int SoundIdleMs = 3000;

    explicit Feedback(QObject *parent = nullptr);
    ~Feedback() override;

    Q_INVOKABLE void keyDown();

private:
    Vibration *m_vibration = nullptr;
    QSoundEffect *m_sound = nullptr;
    QTimer m_soundIdle;
};
