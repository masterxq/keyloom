/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "speechcontroller.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QLoggingCategory>
#include <QStandardPaths>
#include <QTimer>

#include <utility>

Q_LOGGING_CATEGORY(Speech, "io.github.masterxq.keyloom.speech", QtWarningMsg)

namespace speech
{

static const QString Service = QStringLiteral("io.github.masterxq.Speech");
static const QString Path = QStringLiteral("/io/github/masterxq/Speech");
static const QString Interface = QStringLiteral("io.github.masterxq.Speech1");

SpeechController::SpeechController(QObject *parent)
    : QObject(parent)
    , m_watcher(Service, QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForUnregistration)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.connect(Service, Path, Interface, QStringLiteral("StateChanged"), this, SLOT(onState(uint, QString)));
    bus.connect(Service, Path, Interface, QStringLiteral("Level"), this, SLOT(onLevel(uint, double)));
    bus.connect(Service, Path, Interface, QStringLiteral("Partial"), this, SLOT(onPartial(uint, QString)));
    bus.connect(Service, Path, Interface, QStringLiteral("Final"), this, SLOT(onFinal(uint, QString)));
    bus.connect(Service, Path, Interface, QStringLiteral("Finished"), this, SLOT(onFinished(uint, QString)));
    connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
        if (m_id != 0) {
            fail(QStringLiteral("the speech service ended"));
        }
    });
}

SpeechController::~SpeechController()
{
    if (m_id != 0) {
        call(QStringLiteral("Cancel"), m_id);
    }
}

void SpeechController::setLanguage(const QString &language)
{
    if (m_language == language) {
        return;
    }
    if (m_state == Listening || m_state == Loading || m_state == Finishing) {
        cancel();
    }
    const bool before = available();
    m_language = language;
    if (before != available()) {
        Q_EMIT availableChanged();
    }
}

bool SpeechController::available() const
{
    const QString rel = QStringLiteral("keyloom/speech/") + m_language;
    return !QStandardPaths::locate(QStandardPaths::GenericDataLocation, rel, QStandardPaths::LocateDirectory).isEmpty();
}

void SpeechController::setState(State s)
{
    if (m_state != s) {
        m_state = s;
        Q_EMIT stateChanged();
        if (s == Error) {
            // The error is shown for a moment, then the controller is ready again
            QTimer::singleShot(3000, this, [this] {
                if (m_state == Error) {
                    setState(Idle);
                }
            });
        }
    }
}

void SpeechController::setLevel(qreal level)
{
    if (m_level != level) {
        m_level = level;
        Q_EMIT levelChanged();
    }
}

void SpeechController::dropPreview()
{
    if (std::exchange(m_preview, false)) {
        Q_EMIT partialResult(QString());
    }
}

void SpeechController::fail(const QString &error)
{
    qCWarning(Speech) << "dictation:" << error;
    m_id = 0;
    m_error = error;
    dropPreview();
    setLevel(0);
    setState(Error);
}

void SpeechController::call(const QString &method, uint id)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(Service, Path, Interface, method);
    msg << id;
    msg.setAutoStartService(false);
    QDBusConnection::sessionBus().send(msg);
}

void SpeechController::start()
{
    if (m_state == Listening || m_state == Loading) {
        return;
    }
    dropPreview();
    m_id = 0; // the service ends the recording that is still finishing
    setState(Loading);
    const int request = ++m_request;
    QDBusMessage msg = QDBusMessage::createMethodCall(Service, Path, Interface, QStringLiteral("Start"));
    msg << QVariantMap{{QStringLiteral("language"), m_language}};
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, request](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<uint> reply = *w;
        if (request != m_request) {
            // Stopped or started anew before the service answered
            if (reply.isValid()) {
                call(QStringLiteral("Cancel"), reply.value());
            }
            return;
        }
        if (reply.isError()) {
            fail(reply.error().message());
            return;
        }
        m_id = reply.value();
    });
}

void SpeechController::stop()
{
    if (m_state != Listening && m_state != Loading) {
        return;
    }
    if (m_id == 0) {
        cancel(); // nothing was recorded yet
        return;
    }
    call(QStringLiteral("Stop"), m_id);
    setLevel(0);
    setState(Finishing);
}

void SpeechController::cancel()
{
    ++m_request;
    if (const uint id = std::exchange(m_id, 0)) {
        call(QStringLiteral("Cancel"), id);
    }
    dropPreview();
    setLevel(0);
    if (m_state != Error) {
        setState(Idle);
    }
}

void SpeechController::onState(uint id, const QString &state)
{
    // Once stopped, reports from before the service got to know are late
    if (id == m_id && id != 0 && m_state != Finishing) {
        setState(state == QLatin1String("loading") ? Loading : state == QLatin1String("finishing") ? Finishing : Listening);
    }
}

void SpeechController::onLevel(uint id, double level)
{
    if (id == m_id && recording()) {
        setLevel(level);
    }
}

void SpeechController::onPartial(uint id, const QString &text)
{
    if (id == m_id) {
        m_preview = !text.isEmpty();
        Q_EMIT partialResult(text);
    }
}

void SpeechController::onFinal(uint id, const QString &text)
{
    if (id == m_id) {
        m_preview = false;
        Q_EMIT finalResult(text);
    }
}

void SpeechController::onFinished(uint id, const QString &error)
{
    if (id != m_id || id == 0) {
        return;
    }
    if (!error.isEmpty()) {
        fail(error);
        return;
    }
    m_id = 0;
    setLevel(0);
    setState(Idle);
}

} // namespace speech
