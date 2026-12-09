/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#include "keyarea.h"

#include <QTouchEvent>

#include <algorithm>

using namespace keyboard;

namespace
{
// Mouse presses use this id, touch ids are not negative
constexpr int MouseId = -1;

double distance(const QRectF &r, const QPointF &p)
{
    const double dx = std::max({r.left() - p.x(), 0.0, p.x() - r.right()});
    const double dy = std::max({r.top() - p.y(), 0.0, p.y() - r.bottom()});
    return dx * dx + dy * dy;
}

const Key NoKey;
} // namespace

int KeyModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant KeyModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= int(m_rows.size())) {
        return {};
    }
    const Entry &e = m_rows[index.row()];
    switch (role) {
    case KeyXRole:
        return e.rect.x();
    case KeyYRole:
        return e.rect.y();
    case KeyWidthRole:
        return e.rect.width();
    case KeyHeightRole:
        return e.rect.height();
    case ActionRole:
        return e.action;
    case LabelRole:
        return e.label;
    case HintRole:
        return e.hint;
    case PresentRole:
        return index.row() < m_present;
    case PressedRole:
        return e.pressed;
    }
    return {};
}

QHash<int, QByteArray> KeyModel::roleNames() const
{
    return {{KeyXRole, "keyX"},
            {KeyYRole, "keyY"},
            {KeyWidthRole, "keyWidth"},
            {KeyHeightRole, "keyHeight"},
            {ActionRole, "action"},
            {LabelRole, "label"},
            {HintRole, "hint"},
            {PresentRole, "present"},
            {PressedRole, "pressed"}};
}

void KeyModel::update(const std::vector<Entry> &entries)
{
    const int n = int(entries.size());
    const int old = int(m_rows.size());
    if (n > old) {
        beginInsertRows({}, old, n - 1);
        m_rows.resize(n);
        for (int i = old; i < n; ++i) {
            m_rows[i] = entries[i];
        }
        const int oldPresent = m_present;
        m_present = n;
        endInsertRows();
        for (int i = 0; i < old; ++i) {
            if (!(m_rows[i] == entries[i]) || i >= oldPresent) {
                m_rows[i] = entries[i];
                Q_EMIT dataChanged(index(i), index(i));
            }
        }
        return;
    }
    const int oldPresent = m_present;
    m_present = n;
    for (int i = 0; i < old; ++i) {
        const bool presentChanged = (i < n) != (i < oldPresent);
        if (i < n && !(m_rows[i] == entries[i])) {
            m_rows[i] = entries[i];
            Q_EMIT dataChanged(index(i), index(i));
        } else if (presentChanged) {
            Q_EMIT dataChanged(index(i), index(i), {PresentRole});
        }
    }
}

void KeyModel::setPressed(const QList<int> &pressed)
{
    for (int i = 0; i < int(m_rows.size()); ++i) {
        const bool p = pressed.contains(i);
        if (m_rows[i].pressed != p) {
            m_rows[i].pressed = p;
            Q_EMIT dataChanged(index(i), index(i), {PressedRole});
        }
    }
}

KeyArea::KeyArea(QQuickItem *parent)
    : QQuickItem(parent)
    , m_models{new KeyModel(this), new KeyModel(this), new KeyModel(this)}
{
    setAcceptTouchEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton);
    m_longPress.setSingleShot(true);
    m_longPress.setInterval(LongPressMs);
    connect(&m_longPress, &QTimer::timeout, this, [this] {
        openPopup(m_longPressId);
    });
    connect(&m_repeat, &QTimer::timeout, this, &KeyArea::repeat);
    connect(this, &KeyArea::pressedChanged, this, [this] {
        m_models[page()]->setPressed(pressedKeys());
    });
}

void KeyArea::setEngine(KeyboardEngine *engine)
{
    if (engine == m_engine) {
        return;
    }
    if (m_engine) {
        disconnect(m_engine, nullptr, this, nullptr);
    }
    m_engine = engine;
    if (m_engine) {
        connect(m_engine, &KeyboardEngine::layoutChanged, this, [this] {
            cancelAll();
            relayout();
        });
        connect(m_engine, &KeyboardEngine::shiftChanged, this, &KeyArea::relayout);
    }
    relayout();
    Q_EMIT engineChanged();
}

void KeyArea::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        relayout();
    }
}

const Key &KeyArea::key(int index) const
{
    if (index < 0 || index >= int(m_keys.size())) {
        return NoKey;
    }
    return m_keys[index];
}

QRectF KeyArea::cell(int index) const
{
    if (index < 0 || index >= int(m_cells.size())) {
        return {};
    }
    return m_cells[index];
}

void KeyArea::relayout()
{
    m_cells.clear();
    m_keys.clear();
    if (!m_engine || width() <= 0 || height() <= 0) {
        for (KeyModel *m : m_models) {
            m->update({});
        }
        Q_EMIT keysChanged();
        return;
    }
    const QList<int> pressed = pressedKeys();
    const int current = page();
    // Every page is laid out, so that switching pages only changes which one is shown
    for (int pg = 0; pg < int(m_models.size()); ++pg) {
        const Layout l = m_engine->pageLayout(Page(pg));
        const double rowHeight = height() / std::max<qsizetype>(1, l.rows.size());
        const double unit = width() / l.units;
        std::vector<KeyModel::Entry> entries;
        double y = 0;
        for (const Row &row : l.rows) {
            double x = (l.units - row.width()) / 2 * unit;
            for (const Key &k : row.keys) {
                const QRectF r(x, y, k.width * unit, rowHeight);
                KeyModel::Entry e;
                e.rect = r;
                e.action = int(k.action);
                e.label = m_engine->keyText(k, l);
                // First alternative as a hint (digits on the top row)
                e.hint = !k.alternatives.isEmpty() && k.alternatives.first().at(0).isDigit() ? k.alternatives.first() : QString();
                if (pg == current) {
                    e.pressed = pressed.contains(int(entries.size()));
                    m_cells.push_back(r);
                    m_keys.push_back(k);
                }
                entries.push_back(e);
                x += r.width();
            }
            y += rowHeight;
        }
        if (pg == current) {
            m_unit = unit;
        }
        m_models[pg]->update(entries);
    }
    Q_EMIT keysChanged();
    if (previewKey() >= 0) {
        Q_EMIT pressedChanged();
    }
}

int KeyArea::keyAt(const QPointF &pos) const
{
    int best = -1;
    double bestDistance = 0;
    for (int i = 0; i < int(m_cells.size()); ++i) {
        const double d = distance(m_cells[i], pos);
        if (best < 0 || d < bestDistance) {
            best = i;
            bestDistance = d;
        }
    }
    return best;
}

QList<int> KeyArea::pressedKeys() const
{
    QList<int> out;
    for (const auto &[id, p] : m_presses) {
        if (p.key >= 0 && !p.cursor) {
            out.append(p.key);
        }
    }
    return out;
}

int KeyArea::previewKey() const
{
    const auto it = m_presses.find(m_lastCharPress);
    if (it == m_presses.end() || it->second.popup || it->second.cursor || key(it->second.key).action != Action::Char) {
        return -1;
    }
    return it->second.key;
}

QString KeyArea::previewLabel() const
{
    const int k = previewKey();
    return k >= 0 && m_engine ? m_engine->keyText(key(k)) : QString();
}

bool KeyArea::cursorMode() const
{
    for (const auto &[id, p] : m_presses) {
        if (p.cursor) {
            return true;
        }
    }
    return false;
}

void KeyArea::press(int id, const QPointF &pos)
{
    if (!m_engine) {
        return;
    }
    const int k = keyAt(pos);
    if (k < 0) {
        return;
    }
    // Rolling: a pending key of another finger goes out first, keeping the order of the presses
    for (auto &[otherId, other] : m_presses) {
        if (!other.done && !other.popup && !other.cursor && key(other.key).action == Action::Char) {
            other.done = true;
            m_engine->activate(key(other.key));
        }
    }
    if (m_popupOwner >= 0) {
        closePopup();
    }
    Press p;
    p.key = k;
    p.start = p.pos = pos;
    p.cursorX = pos.x();
    p.since.start();
    const Key kk = key(k);
    m_presses[id] = p;
    Q_EMIT keyDown();

    switch (kk.action) {
    case Action::Backspace:
        m_presses[id].done = true;
        m_engine->activate(kk);
        m_repeatId = id;
        m_repeat.start(RepeatDelayMs);
        break;
    case Action::Shift:
        m_presses[id].done = true;
        m_engine->activate(kk);
        break;
    case Action::Char:
        m_lastCharPress = id;
        if (!kk.alternatives.isEmpty()) {
            m_longPressId = id;
            m_longPress.start();
        }
        break;
    default:
        break;
    }
    Q_EMIT pressedChanged();
}

void KeyArea::move(int id, const QPointF &pos)
{
    auto it = m_presses.find(id);
    if (it == m_presses.end()) {
        return;
    }
    Press &p = it->second;
    p.pos = pos;
    if (p.popup) {
        if (!m_popupKeys.isEmpty()) {
            const double w = m_popupRect.width() / m_popupKeys.size();
            const int i = std::clamp(int((pos.x() - m_popupRect.x()) / w), 0, int(m_popupKeys.size()) - 1);
            if (i != m_popupIndex) {
                m_popupIndex = i;
                Q_EMIT popupChanged();
            }
        }
        return;
    }
    if (key(p.key).action == Action::Space && !p.done) {
        const double step = CursorStepKeys * m_unit;
        if (!p.cursor && std::abs(pos.x() - p.start.x()) >= step) {
            p.cursor = true;
            Q_EMIT pressedChanged();
        }
        if (p.cursor) {
            while (pos.x() - p.cursorX >= step) {
                p.cursorX += step;
                m_engine->cursorStep(1);
            }
            while (p.cursorX - pos.x() >= step) {
                p.cursorX -= step;
                m_engine->cursorStep(-1);
            }
        }
    }
}

void KeyArea::release(int id)
{
    auto it = m_presses.find(id);
    if (it == m_presses.end()) {
        return;
    }
    const Press p = it->second;
    m_presses.erase(it);
    if (m_longPressId == id) {
        m_longPress.stop();
        m_longPressId = -1;
    }
    if (m_repeatId == id) {
        m_repeat.stop();
        m_repeatId = -1;
    }
    if (p.popup) {
        const int choice = m_popupIndex;
        closePopup();
        if (choice >= 0) {
            m_engine->activate(key(p.key), choice);
        }
    } else if (!p.done && !p.cursor) {
        m_engine->activate(key(p.key));
    }
    Q_EMIT pressedChanged();
}

void KeyArea::cancelAll()
{
    m_presses.clear();
    m_longPress.stop();
    m_repeat.stop();
    m_longPressId = m_repeatId = -1;
    if (m_popupOwner >= 0) {
        closePopup();
    }
    Q_EMIT pressedChanged();
}

void KeyArea::openPopup(int id)
{
    auto it = m_presses.find(id);
    if (it == m_presses.end() || !m_engine) {
        return;
    }
    Press &p = it->second;
    const Key &k = key(p.key);
    if (k.alternatives.isEmpty() || p.done) {
        return;
    }
    p.popup = true;
    m_popupOwner = id;
    m_popupKeys.clear();
    const bool letters = m_engine->layout().letters;
    for (const QString &a : k.alternatives) {
        m_popupKeys.append(letters ? m_engine->applyShift(a) : a);
    }
    const QRectF c = cell(p.key);
    const double w = m_unit * m_popupKeys.size();
    const double x = std::clamp(c.center().x() - w / 2, 0.0, std::max(0.0, width() - w));
    m_popupRect = QRectF(x, c.top() - c.height(), w, c.height());
    m_popupIndex = 0;
    Q_EMIT popupChanged();
    Q_EMIT pressedChanged();
}

void KeyArea::closePopup()
{
    m_popupOwner = -1;
    m_popupKeys.clear();
    m_popupIndex = -1;
    m_popupRect = {};
    Q_EMIT popupChanged();
}

void KeyArea::repeat()
{
    auto it = m_presses.find(m_repeatId);
    if (it == m_presses.end() || !m_engine) {
        m_repeat.stop();
        return;
    }
    m_repeat.setInterval(RepeatIntervalMs);
    m_engine->activate(key(it->second.key));
}

void KeyArea::touchEvent(QTouchEvent *event)
{
    for (const QEventPoint &pt : event->points()) {
        switch (pt.state()) {
        case QEventPoint::Pressed:
            press(pt.id(), pt.position());
            break;
        case QEventPoint::Updated:
            move(pt.id(), pt.position());
            break;
        case QEventPoint::Released:
            release(pt.id());
            break;
        default:
            break;
        }
    }
    if (event->type() == QEvent::TouchCancel) {
        cancelAll();
    }
    event->accept();
}

void KeyArea::touchUngrabEvent()
{
    cancelAll();
}

void KeyArea::mousePressEvent(QMouseEvent *event)
{
    press(MouseId, event->position());
    event->accept();
}

void KeyArea::mouseMoveEvent(QMouseEvent *event)
{
    move(MouseId, event->position());
}

void KeyArea::mouseReleaseEvent(QMouseEvent *event)
{
    release(MouseId);
    event->accept();
}

void KeyArea::mouseUngrabEvent()
{
    if (m_presses.count(MouseId)) {
        cancelAll();
    }
}

#include "moc_keyarea.cpp"
