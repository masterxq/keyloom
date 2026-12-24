/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "speechservice.h"

#include <QCoreApplication>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("keyloom-speech-service"));
    SpeechService service;
    if (!service.registerService()) {
        qCritical("io.github.masterxq.Speech is already taken on the session bus");
        return 1;
    }
    return app.exec();
}
