/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "speechservice.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDir>
#include <QStandardPaths>

using speech::Recorder;

static const QString Service = QStringLiteral("io.github.masterxq.Speech");
static const QString Path = QStringLiteral("/io/github/masterxq/Speech");
static const QString Interface = QStringLiteral("io.github.masterxq.Speech1");
constexpr int QuitDelay = 90 * 1000;

SpeechService::SpeechService(QObject *parent)
    : QObject(parent)
{
    m_owners.setConnection(QDBusConnection::sessionBus());
    m_owners.setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(&m_owners, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &name) {
        if (name == m_owner) {
            m_recorder.cancel();
        }
    });
    connect(&m_recorder, &Recorder::stateChanged, this, &SpeechService::onStateChanged);
    connect(&m_recorder, &Recorder::level, this, [this](double level) {
        tell(QStringLiteral("Level"), level);
    });
    connect(&m_recorder, &Recorder::partialResult, this, [this](const QString &text) {
        tell(QStringLiteral("Partial"), text);
    });
    connect(&m_recorder, &Recorder::finalResult, this, [this](const QString &text) {
        tell(QStringLiteral("Final"), text);
    });
    connect(&m_recorder, &Recorder::failed, this, [this](const QString &error) {
        m_error = error;
    });
    m_quitTimer.setSingleShot(true);
    m_quitTimer.setInterval(QuitDelay);
    connect(&m_quitTimer, &QTimer::timeout, qApp, &QCoreApplication::quit);
    m_quitTimer.start();
}

bool SpeechService::registerService()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    return bus.registerObject(Path, this, QDBusConnection::ExportScriptableContents | QDBusConnection::ExportAllProperties) && bus.registerService(Service);
}

QStringList SpeechService::languages() const
{
    QStringList list;
    const QStringList dirs = QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, QStringLiteral("keyloom/speech"), QStandardPaths::LocateDirectory);
    for (const QString &dir : dirs) {
        list << QDir(dir).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    }
    list.removeDuplicates();
    return list;
}

uint SpeechService::Start(const QVariantMap &options)
{
    const QString caller = message().service();
    if (!m_owner.isEmpty() && m_owner != caller) {
        sendErrorReply(QStringLiteral("io.github.masterxq.Speech.Error.Busy"), QStringLiteral("another program is recording"));
        return 0;
    }
    speech::RecordingOptions o;
    o.language = options.value(QStringLiteral("language"), o.language).toString();
    o.source = options.value(QStringLiteral("source")).toString();
    o.single = options.value(QStringLiteral("single"), o.single).toBool();
    o.partial = options.value(QStringLiteral("partial"), o.partial).toBool();
    o.numbers = options.value(QStringLiteral("numbers"), o.numbers).toBool();
    // A recording of the caller that still runs ends without results
    m_recorder.cancel();
    m_quitTimer.stop();
    QString error;
    m_owner = caller;
    m_error.clear();
    ++m_id;
    m_starting = true;
    const bool ok = m_recorder.start(o, &error);
    m_starting = false;
    if (!ok) {
        m_owner.clear();
        m_quitTimer.start();
        sendErrorReply(QStringLiteral("io.github.masterxq.Speech.Error.Failed"), error);
        return 0;
    }
    m_owners.addWatchedService(caller);
    if (!QDBusConnection::sessionBus().interface()->isServiceRegistered(caller)) {
        // Gone while the microphone was opened
        m_recorder.cancel();
        return 0;
    }
    // The caller learns the id first, then the state
    QMetaObject::invokeMethod(this, &SpeechService::onStateChanged, Qt::QueuedConnection);
    return m_id;
}

bool SpeechService::ownRecording(uint id) const
{
    return id == m_id && message().service() == m_owner;
}

void SpeechService::Stop(uint id)
{
    if (ownRecording(id)) {
        m_recorder.stop();
    }
}

void SpeechService::Cancel(uint id)
{
    if (ownRecording(id)) {
        m_recorder.cancel();
    }
}

void SpeechService::tell(const QString &signal, const QVariant &value)
{
    if (m_owner.isEmpty()) {
        return;
    }
    QDBusMessage msg = QDBusMessage::createTargetedSignal(m_owner, Path, Interface, signal);
    msg << m_id << value;
    QDBusConnection::sessionBus().send(msg);
}

void SpeechService::onStateChanged()
{
    if (m_starting) {
        return;
    }
    switch (m_recorder.state()) {
    case Recorder::Loading:
        tell(QStringLiteral("StateChanged"), QStringLiteral("loading"));
        break;
    case Recorder::Listening:
        tell(QStringLiteral("StateChanged"), QStringLiteral("listening"));
        break;
    case Recorder::Finishing:
        tell(QStringLiteral("StateChanged"), QStringLiteral("finishing"));
        break;
    case Recorder::Idle:
        tell(QStringLiteral("Finished"), m_error);
        if (!m_owner.isEmpty()) {
            m_owners.removeWatchedService(m_owner);
            m_owner.clear();
        }
        m_quitTimer.start();
        break;
    }
}
