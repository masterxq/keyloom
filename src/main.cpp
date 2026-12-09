/*
    SPDX-FileCopyrightText: 2024 Aleix Pol i Gonzalez <aleixpol@kde.org>
    SPDX-FileCopyrightText: 2025 Kristen McWilliam <kristen@kde.org>
    SPDX-FileCopyrightText: 2026 masterxq

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "inputpanelintegration.h"
#include "keyloom.h"
#include "keyloomsettings.h"
#include <keyloom_version.h>

#include <KAboutData>
#include <KConfigWatcher>
#include <KCrash>
#include <KLocalizedQmlContext>
#include <KLocalizedString>

#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QStandardPaths>

#ifdef Q_OS_UNIX
#include <KSignalHandler>
#include <chrono>
#include <signal.h>
#include <thread>
#include <unistd.h>
#endif

// The keyboard was called moblix-keyboard before: its settings and learned words are taken over once
static void takeOverFormerName()
{
    const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    if (!QFile::exists(config + QStringLiteral("/keyloomrc")) && QFile::exists(config + QStringLiteral("/moblixkeyboardrc"))) {
        QFile::copy(config + QStringLiteral("/moblixkeyboardrc"), config + QStringLiteral("/keyloomrc"));
    }
    const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const QDir former(data + QStringLiteral("/moblix-keyboard"));
    const QString current = data + QStringLiteral("/keyloom");
    if (former.exists() && !QFileInfo::exists(current)) {
        QDir().mkpath(current);
        const QStringList files = former.entryList({QStringLiteral("learned-*.tsv")}, QDir::Files);
        for (const QString &f : files) {
            QFile::copy(former.filePath(f), current + QLatin1Char('/') + f);
        }
    }
}

// Settings of the earlier versions: the enabled layouts were locales ("de_DE")
static void takeOverLocales()
{
    auto *settings = KeyloomSettings::self();
    const KConfigGroup general = settings->sharedConfig()->group(QStringLiteral("General"));
    if (!settings->enabledLanguages().isEmpty() || !general.hasKey("enabledLocales")) {
        return;
    }
    QStringList languages;
    for (const QString &locale : general.readEntry("enabledLocales", QStringList())) {
        const QString code = locale.section(QLatin1Char('_'), 0, 0);
        if (!code.isEmpty() && !languages.contains(code)) {
            languages.append(code);
        }
    }
    settings->setEnabledLanguages(languages);
    settings->save();
}

#ifdef Q_OS_UNIX
// Time to clean up (learned words are saved) after SIGTERM before the process ends without it
constexpr int ExitGraceMs = 2000;
#endif

int main(int argc, char **argv)
{
    QGuiApplication application(argc, argv);

    KLocalizedString::setApplicationDomain("keyloom");

    KAboutData aboutData(QStringLiteral("keyloom"),
                         i18n("Keyloom"),
                         QStringLiteral(KEYLOOM_VERSION_STRING),
                         i18n("An on-screen keyboard for Plasma with word prediction and speech input"),
                         KAboutLicense::GPL,
                         i18n("Copyright 2024, Aleix Pol Gonzalez; 2026, masterxq"));

    aboutData.addAuthor(i18n("Aleix Pol Gonzalez"), i18n("Wayland integration"), QStringLiteral("aleixpol@kde.org"));
    aboutData.addAuthor(QStringLiteral("masterxq"), i18n("Author"));
    aboutData.setDesktopFileName(QStringLiteral("io.github.masterxq.keyloom"));
    application.setWindowIcon(QIcon::fromTheme(QStringLiteral("input-keyboard-virtual")));
    aboutData.setProgramLogo(application.windowIcon());

    KAboutData::setApplicationData(aboutData);

    takeOverFormerName();
    takeOverLocales();

    KCrash::initialize();

    {
        QCommandLineParser parser;
        aboutData.setupCommandLine(&parser);
        parser.process(application);
        aboutData.processCommandLine(&parser);
    }

    // Settings changed by the configuration module
    auto watcher = KConfigWatcher::create(KeyloomSettings::self()->sharedConfig());
    QObject::connect(watcher.get(), &KConfigWatcher::configChanged, &application, [](const KConfigGroup &, const QByteArrayList &) {
        KeyloomSettings::self()->sharedConfig()->reparseConfiguration();
        KeyloomSettings::self()->load();
    });

    Keyloom keyloom;

    QQmlApplicationEngine view;
    KLocalization::setupLocalizedContext(&view);
    view.setInitialProperties({{QStringLiteral("keyloom"), QVariant::fromValue(&keyloom)}});
    QObject::connect(&view, &QQmlApplicationEngine::objectCreated, &application, [&keyloom](QObject *object) {
        auto window = qobject_cast<QQuickWindow *>(object);
        if (!initInputPanelIntegration(window, InputPanelRole::Keyboard)) {
            qCritical() << "Cannot run keyloom standalone. You can enable it in Plasma's System Settings app, on the “Virtual Keyboard” page.";
            exit(1);
        }
        keyloom.setWindow(window);
    });
    view.load(QUrl(QStringLiteral("qrc:/qt/qml/io/github/masterxq/keyloom/main.qml")));

#ifdef Q_OS_UNIX
    KSignalHandler::self()->watchSignal(SIGINT);
    KSignalHandler::self()->watchSignal(SIGTERM);
    QObject::connect(KSignalHandler::self(), &KSignalHandler::signalReceived, &application, [](int signal) {
        if (signal != SIGINT && signal != SIGTERM) {
            return;
        }
        // KWin waits for the input method to end before it starts another one or goes on. exit() does not
        // ask the windows to close as quit() does; should cleaning up hang, the process ends anyway.
        std::thread([] {
            std::this_thread::sleep_for(std::chrono::milliseconds(ExitGraceMs));
            _exit(0);
        }).detach();
        QCoreApplication::exit(0);
    });
#endif

    return application.exec();
}
