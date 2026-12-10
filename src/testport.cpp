/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "testport.h"

#include "assist/assist.h"
#include "assist/clipboard.h"
#include "core/fieldsession.h"
#include "inputpanelwindow.h"
#include "inputplugin.h"
#include "keyboard/keyarea.h"
#include "keyboard/keyboardengine.h"
#include "keyloom.h"
#include "keyloomsettings.h"

#include <QFile>

#include <QJsonDocument>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQuickItem>
#include <QQuickWindow>
#include <functional>

#include <xkbcommon/xkbcommon-keysyms.h>

namespace
{
QJsonArray rectJson(const QRectF &r)
{
    return {r.x(), r.y(), r.width(), r.height()};
}

QQuickItem *findItem(QQuickItem *item, const QString &name)
{
    if (item->objectName() == name) {
        return item;
    }
    const auto children = item->childItems();
    for (QQuickItem *c : children) {
        if (QQuickItem *found = findItem(c, name)) {
            return found;
        }
    }
    return nullptr;
}

void collect(QQuickItem *item, QJsonObject &elements, QJsonArray &hidden, QJsonArray &inactive, KeyArea *&keyArea)
{
    if (!item) {
        return;
    }
    if (!item->isVisible()) {
        if (item->objectName().startsWith(QLatin1String("kl_"))) {
            hidden.append(item->objectName().mid(3));
        }
        const auto children = item->childItems();
        for (QQuickItem *c : children) {
            QJsonObject ignored;
            QJsonArray ignoredInactive;
            KeyArea *none = nullptr;
            collect(c, ignored, hidden, ignoredInactive, none);
        }
        return;
    }
    if (auto *k = qobject_cast<KeyArea *>(item)) {
        keyArea = k;
    }
    const QString name = item->objectName();
    if (name.startsWith(QLatin1String("kl_"))) {
        elements[name.mid(3)] = rectJson(item->mapRectToScene(QRectF(0, 0, item->width(), item->height())));
        if (!item->isEnabled()) {
            inactive.append(name.mid(3));
        }
    }
    const auto children = item->childItems();
    for (QQuickItem *c : children) {
        collect(c, elements, hidden, inactive, keyArea);
    }
}

uint32_t keysymByName(const QString &name)
{
    static const QHash<QString, uint32_t> keys = {
        {QStringLiteral("Return"), XKB_KEY_Return},
        {QStringLiteral("BackSpace"), XKB_KEY_BackSpace},
        {QStringLiteral("Left"), XKB_KEY_Left},
        {QStringLiteral("Right"), XKB_KEY_Right},
        {QStringLiteral("Up"), XKB_KEY_Up},
        {QStringLiteral("Down"), XKB_KEY_Down},
        {QStringLiteral("Tab"), XKB_KEY_Tab},
        {QStringLiteral("Escape"), XKB_KEY_Escape},
        {QStringLiteral("Home"), XKB_KEY_Home},
        {QStringLiteral("End"), XKB_KEY_End},
        {QStringLiteral("Delete"), XKB_KEY_Delete},
    };
    if (keys.contains(name)) {
        return keys.value(name);
    }
    return name.size() == 1 ? name.at(0).unicode() : 0;
}
} // namespace

TestPort::TestPort(Keyloom *keyboard, const QString &path, QObject *parent)
    : QObject(parent)
    , m_keyboard(keyboard)
    , m_server(new QLocalServer(this))
{
    m_clock.start();
    QFile::remove(path);
    m_server->listen(path);
    connect(m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *s = m_server->nextPendingConnection()) {
            connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
            connect(s, &QLocalSocket::readyRead, this, [this, s] {
                while (s->canReadLine()) {
                    const QJsonObject request = QJsonDocument::fromJson(s->readLine()).object();
                    s->write(QJsonDocument(handle(request)).toJson(QJsonDocument::Compact) + '\n');
                    s->flush();
                }
            });
        }
    });

    InputPlugin *input = m_keyboard->input();
    connect(input, &InputPlugin::contextChanged, this, [this, input] {
        m_surroundingSeen = false;
        event(input->hasContext() ? QStringLiteral("activate") : QStringLiteral("deactivate"));
    });
    connect(input, &InputPlugin::surroundingTextChanged, this, [this, input] {
        m_surroundingSeen = true;
        event(QStringLiteral("surrounding"),
              {{QStringLiteral("text"), input->surroundingText()},
               {QStringLiteral("cursor"), int(input->cursorPos())},
               {QStringLiteral("anchor"), int(input->anchorPos())}});
    });
    connect(input, &InputPlugin::resetRequested, this, [this] {
        event(QStringLiteral("reset"));
    });
    connect(input, &InputPlugin::contentTypeChanged, this, [this, input] {
        event(QStringLiteral("content_type"), {{QStringLiteral("hint"), int(input->contentHint())}, {QStringLiteral("purpose"), int(input->contentPurpose())}});
    });
}

void TestPort::watchWindow(QQuickWindow *window)
{
    auto *panel = qobject_cast<InputPanelWindow *>(window);
    auto report = [this, window, panel] {
        const QRect r = panel ? panel->interactiveRegion() : QRect();
        event(QStringLiteral("fenster"),
              {{QStringLiteral("sichtbar"), window->isVisible()},
               {QStringLiteral("groesse"), QJsonArray{window->width(), window->height()}},
               {QStringLiteral("bereich"), QJsonArray{r.x(), r.y(), r.width(), r.height()}}});
    };
    connect(window, &QWindow::visibleChanged, this, report);
    connect(window, &QWindow::widthChanged, this, report);
    connect(window, &QWindow::heightChanged, this, report);
    if (panel) {
        connect(panel, &InputPanelWindow::interactiveRegionChanged, this, report);
    }
    if (auto *keyArea = qobject_cast<KeyArea *>(findItem(window->contentItem(), QStringLiteral("kl_tasten")))) {
        connect(keyArea, &KeyArea::keysChanged, this, [this] {
            if (!m_switch.isValid()) {
                m_switch.start();
            }
        });
    }
    connect(window, &QQuickWindow::frameSwapped, this, [this] {
        if (m_switch.isValid()) {
            event(QStringLiteral("umschalten"), {{QStringLiteral("ms"), m_switch.nsecsElapsed() / 100000 / 10.0}});
            m_switch.invalidate();
        }
    });
}

double TestPort::now() const
{
    return m_clock.nsecsElapsed() / 100000 / 10.0;
}

void TestPort::event(const QString &kind, const QJsonObject &data)
{
    QJsonObject e = data;
    e[QStringLiteral("t")] = now();
    e[QStringLiteral("art")] = kind;
    m_log.append(e);
    if (m_log.size() > 2000) {
        QJsonArray rest;
        for (int i = 1000; i < m_log.size(); ++i) {
            rest.append(m_log.at(i));
        }
        m_log = rest;
    }
}

QJsonObject TestPort::handle(const QJsonObject &r)
{
    const QString op = r.value(QStringLiteral("op")).toString();
    InputPlugin *input = m_keyboard->input();
    FieldSession *session = m_keyboard->session();
    QJsonObject ok{{QStringLiteral("ok"), true}};

    if (op == QLatin1String("zustand")) {
        const auto &c = session->counters();
        QJsonObject z = ok;
        z[QStringLiteral("aktiv")] = input->hasContext();
        z[QStringLiteral("surrounding")] = input->hasContext() && m_surroundingSeen
            ? QJsonValue(QJsonArray{input->surroundingText(), int(input->cursorPos()), int(input->anchorPos())})
            : QJsonValue();
        z[QStringLiteral("content")] = input->hasContext() ? QJsonValue(QJsonArray{int(input->contentHint()), int(input->contentPurpose())}) : QJsonValue();
        z[QStringLiteral("panel")] = m_keyboard->window() && m_keyboard->window()->isVisible();
        z[QStringLiteral("ausgeblendet")] = m_keyboard->userHidden();
        z[QStringLiteral("zaehler")] = QJsonObject{{QStringLiteral("activate"), c.activate},
                                                   {QStringLiteral("deactivate"), c.deactivate},
                                                   {QStringLiteral("reset"), c.reset},
                                                   {QStringLiteral("surrounding"), c.surrounding},
                                                   {QStringLiteral("commit_state"), c.commitState},
                                                   {QStringLiteral("wiederholt"), c.repeatedEchoes}};
        z[QStringLiteral("t")] = now();
        return z;
    }
    if (op == QLatin1String("eigenschaft")) {
        // Property of a named item of the panel
        QQuickWindow *w = m_keyboard->window();
        QObject *o = w ? findItem(w->contentItem(), r.value(QStringLiteral("name")).toString()) : nullptr;
        if (!o) {
            return QJsonObject{{QStringLiteral("ok"), false}};
        }
        QJsonObject z = ok;
        z[QStringLiteral("wert")] = QJsonValue::fromVariant(o->property(r.value(QStringLiteral("eigenschaft")).toString().toUtf8().constData()));
        return z;
    }
    if (op == QLatin1String("log")) {
        const double from = r.value(QStringLiteral("ab")).toDouble();
        QJsonArray out;
        for (const auto &e : std::as_const(m_log)) {
            if (e.toObject().value(QStringLiteral("t")).toDouble() >= from) {
                out.append(e);
            }
        }
        QJsonObject z = ok;
        z[QStringLiteral("log")] = out;
        z[QStringLiteral("t")] = now();
        return z;
    }
    if (op == QLatin1String("marke")) {
        QJsonObject z = ok;
        z[QStringLiteral("t")] = now();
        return z;
    }
    if (op == QLatin1String("keyloom_einblenden")) {
        m_keyboard->setShowOnText(r.value(QStringLiteral("an")).toBool(true));
        return ok;
    }
    if (op == QLatin1String("einblenden")) {
        m_keyboard->show();
        return ok;
    }
    if (op == QLatin1String("ausblenden")) {
        m_keyboard->hide();
        return ok;
    }
    if (op == QLatin1String("tastatur")) {
        return keyboardState();
    }
    if (op == QLatin1String("ansicht")) {
        m_keyboard->engine()->setView(r.value(QStringLiteral("name")).toString());
        return ok;
    }
    if (op == QLatin1String("einstellung")) {
        // Not persisted beyond the run: the test home is temporary
        auto *s = KeyloomSettings::self();
        const QString name = r.value(QStringLiteral("name")).toString();
        const bool on = r.value(QStringLiteral("an")).toBool();
        if (name == QLatin1String("autokorrektur")) {
            s->setAutoCorrectEnabled(on);
        } else if (name == QLatin1String("vorschlaege")) {
            s->setSuggestionsEnabled(on);
        } else if (name == QLatin1String("lernen")) {
            s->setLearningEnabled(on);
        } else if (name == QLatin1String("mikrofon")) {
            s->setMicrophoneInStrip(on);
        } else {
            return {{QStringLiteral("ok"), false}, {QStringLiteral("fehler"), QStringLiteral("unbekannt")}};
        }
        return ok;
    }
    if (!input->hasContext()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("fehler"), QStringLiteral("kein Kontext")}};
    }
    if (op == QLatin1String("commit")) {
        const QString text = r.value(QStringLiteral("text")).toString();
        session->commitText(text);
        event(QStringLiteral("commit"), {{QStringLiteral("text"), text}});
        return ok;
    }
    if (op == QLatin1String("preedit")) {
        session->setPreview(r.value(QStringLiteral("text")).toString());
        return ok;
    }
    if (op == QLatin1String("loeschen")) {
        const core::TextState &s = session->mirror().state();
        const int cursorBytes = core::utf8Offset(s.text, s.cursor);
        const int before = s.cursor - core::utf16Index(s.text, cursorBytes - r.value(QStringLiteral("vor")).toInt());
        const int after = core::utf16Index(s.text, cursorBytes + r.value(QStringLiteral("nach")).toInt()) - s.cursor;
        session->replaceAround(before, after, r.value(QStringLiteral("text")).toString());
        return ok;
    }
    if (op == QLatin1String("taste")) {
        const QString name = r.value(QStringLiteral("name")).toString();
        session->sendKey(keysymByName(name));
        event(QStringLiteral("taste"), {{QStringLiteral("name"), name}});
        return ok;
    }
    if (op == QLatin1String("aktion")) {
        Assist *a = m_keyboard->assist();
        const QString name = r.value(QStringLiteral("name")).toString();
        const QJsonValue arg = r.value(QStringLiteral("arg"));
        if (name == QLatin1String("vorschlag")) {
            a->acceptSuggestion(arg.toInt());
        } else if (name == QLatin1String("chip")) {
            a->acceptChip();
        } else if (name == QLatin1String("kopieren")) {
            a->copy();
        } else if (name == QLatin1String("ausschneiden")) {
            a->cut();
        } else if (name == QLatin1String("einfuegen")) {
            a->paste();
        } else if (name == QLatin1String("sprache")) {
            m_keyboard->engine()->nextLanguage();
        } else if (name == QLatin1String("diktat")) {
            a->toggleSpeech();
        } else if (name == QLatin1String("bearbeiten")) {
            a->editKey(arg.toString());
        } else if (name == QLatin1String("kuerzel")) {
            a->shortcut(arg.toString());
        } else {
            return {{QStringLiteral("ok"), false}, {QStringLiteral("fehler"), QString(QStringLiteral("unbekannt: ") + name)}};
        }
        return ok;
    }
    return {{QStringLiteral("ok"), false}, {QStringLiteral("fehler"), QString(QStringLiteral("unbekannt: ") + op)}};
}

QJsonObject TestPort::keyboardState() const
{
    FieldSession *session = m_keyboard->session();
    KeyboardEngine *engine = m_keyboard->engine();
    Assist *assist = m_keyboard->assist();
    const core::TextMirror &mirror = session->mirror();
    const core::FieldProfile &p = session->profile();

    QJsonObject z{{QStringLiteral("ok"), true}};
    z[QStringLiteral("spiegel")] = QJsonObject{{QStringLiteral("text"), mirror.state().text},
                                               {QStringLiteral("cursor"), mirror.state().cursor},
                                               {QStringLiteral("anker"), mirror.state().anchor},
                                               {QStringLiteral("offen"), mirror.hasPending()}};
    static const char *echoNames[] = {"unbekannt", "ja", "blind"};
    z[QStringLiteral("echo")] = QString::fromLatin1(echoNames[int(mirror.echoMode())]);
    z[QStringLiteral("blind")] = mirror.blind();
    z[QStringLiteral("profil")] = QJsonObject{{QStringLiteral("variante"), engine->variantName()},
                                              {QStringLiteral("geheim"), p.secret},
                                              {QStringLiteral("terminal"), p.terminal},
                                              {QStringLiteral("vorschlaege"), p.predict},
                                              {QStringLiteral("lernen"), p.learn},
                                              {QStringLiteral("autokorrektur"), p.autoCorrect},
                                              {QStringLiteral("grossschreibung"), int(p.caps)},
                                              {QStringLiteral("kuerzel"), p.shortcuts}};
    z[QStringLiteral("shift")] = engine->shiftState();
    z[QStringLiteral("seite")] = int(engine->page());
    z[QStringLiteral("sprache")] = engine->language();
    z[QStringLiteral("ansicht")] = engine->view();
    z[QStringLiteral("vorschlaege")] = QJsonArray::fromStringList(assist->suggestions());
    z[QStringLiteral("chip")] = assist->chipVisible();
    z[QStringLiteral("chip_text")] = assist->chipText();
    z[QStringLiteral("kopieren")] = session->canCopy();
    z[QStringLiteral("mikrofon")] = assist->microphoneVisible();
    z[QStringLiteral("mikrofon_offen")] = assist->speech()->recording();
    z[QStringLiteral("toast")] = assist->toast();
    z[QStringLiteral("lernzaehler")] = assist->learnCount();
    z[QStringLiteral("gesperrt")] = m_keyboard->clipboard()->locked();
    z[QStringLiteral("verlauf")] = QJsonArray::fromStringList(m_keyboard->clipboard()->history());

    QJsonObject elements;
    QJsonArray hidden;
    QJsonArray inactive;
    KeyArea *keyArea = nullptr;
    QQuickWindow *w = m_keyboard->window();
    if (w) {
        z[QStringLiteral("fenster")] = QJsonArray{w->width(), w->height()};
        z[QStringLiteral("sichtbar")] = w->isVisible();
        collect(w->contentItem(), elements, hidden, inactive, keyArea);
    }
    z[QStringLiteral("elemente")] = elements;
    z[QStringLiteral("versteckt")] = hidden;
    z[QStringLiteral("inaktiv")] = inactive;
    QJsonArray keys;
    if (keyArea) {
        for (int i = 0; i < keyArea->keyCount(); ++i) {
            const keyboard::Key &k = keyArea->key(i);
            const QRectF r = keyArea->mapRectToScene(keyArea->cell(i));
            keys.append(QJsonObject{{QStringLiteral("text"), engine->keyText(k)},
                                    {QStringLiteral("aktion"), int(k.action)},
                                    {QStringLiteral("alternativen"), QJsonArray::fromStringList(k.alternatives)},
                                    {QStringLiteral("rect"), rectJson(r)}});
        }
        z[QStringLiteral("popup")] = QJsonArray::fromStringList(keyArea->popupKeys());
    }
    z[QStringLiteral("tasten")] = keys;
    // Items drawing the keys: the same ones as long as no delegate was created again
    if (keyArea) {
        quint64 sum = 0;
        int count = 0;
        std::function<void(QQuickItem *)> walk = [&](QQuickItem *item) {
            for (QQuickItem *c : item->childItems()) {
                sum += quintptr(c) % 1000000007;
                ++count;
                walk(c);
            }
        };
        walk(keyArea);
        z[QStringLiteral("tasten_elemente")] = QJsonArray{count, double(sum % 1000000007)};
    }
    return z;
}

#include "moc_testport.cpp"
