/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include "keyboardengine.h"

#include <QAbstractListModel>
#include <QElapsedTimer>
#include <QPointer>
#include <QQuickItem>
#include <QTimer>

#include <array>
#include <map>

/**
 * The keys of one page as QML draws them. Rows are kept when the layout changes (shift, language, field): a
 * change of a key only changes the data of its row, and rows not used by the layout are marked absent, so
 * that the delegates are created once and not again on every switch.
 */
class KeyModel : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Role {
        KeyXRole = Qt::UserRole + 1,
        KeyYRole,
        KeyWidthRole,
        KeyHeightRole,
        ActionRole,
        LabelRole,
        HintRole,
        PresentRole,
        PressedRole,
    };

    struct Entry {
        QRectF rect;
        int action = -1;
        QString label;
        QString hint;
        bool pressed = false;
        bool operator==(const Entry &o) const
        {
            return rect == o.rect && action == o.action && label == o.label && hint == o.hint && pressed == o.pressed;
        }
    };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    /// Takes the keys of the current layout; rows beyond them become absent
    void update(const std::vector<Entry> &entries);
    void setPressed(const QList<int> &pressed);

private:
    std::vector<Entry> m_rows;
    int m_present = 0;
};

/**
 * The touch surface of the keys. All touch points are handled here: the key of a touch is the cell nearest
 * to it (cells tile the area, gaps between the drawn keys belong to the nearest key), a second finger going
 * down commits a pending key of the first one at once (rolling with two thumbs), backspace repeats, a long
 * press shows the alternatives of a key and sliding picks one, sliding on the space bar moves the cursor.
 * The keys are drawn in QML from the list this item exposes.
 */
class KeyArea : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(KeyboardEngine *engine READ engine WRITE setEngine NOTIFY engineChanged)
    Q_PROPERTY(QVariantList pageModels READ pageModels CONSTANT)
    Q_PROPERTY(int page READ page NOTIFY keysChanged)
    Q_PROPERTY(QList<int> pressedKeys READ pressedKeys NOTIFY pressedChanged)
    Q_PROPERTY(int previewKey READ previewKey NOTIFY pressedChanged)
    Q_PROPERTY(QRectF previewRect READ previewRect NOTIFY pressedChanged)
    Q_PROPERTY(QString previewLabel READ previewLabel NOTIFY pressedChanged)
    Q_PROPERTY(QStringList popupKeys READ popupKeys NOTIFY popupChanged)
    Q_PROPERTY(int popupIndex READ popupIndex NOTIFY popupChanged)
    Q_PROPERTY(QRectF popupRect READ popupRect NOTIFY popupChanged)
    Q_PROPERTY(bool cursorMode READ cursorMode NOTIFY pressedChanged)

public:
    // Times as in plasma-keyboard (repeat) and Android keyboards (long press)
    static constexpr int LongPressMs = 400;
    static constexpr int RepeatDelayMs = 600;
    static constexpr int RepeatIntervalMs = 50;
    /// Space bar: cursor step in key widths
    static constexpr double CursorStepKeys = 0.23;

    explicit KeyArea(QQuickItem *parent = nullptr);

    KeyboardEngine *engine() const
    {
        return m_engine;
    }
    void setEngine(KeyboardEngine *engine);

    /// The keys of each page (keyboard::Page); all pages are kept, only the current one is shown
    QVariantList pageModels() const
    {
        QVariantList out;
        for (KeyModel *m : m_models) {
            out.append(QVariant::fromValue(static_cast<QObject *>(m)));
        }
        return out;
    }
    int page() const
    {
        return m_engine ? int(m_engine->page()) : 0;
    }
    QList<int> pressedKeys() const;
    int previewKey() const;
    QRectF previewRect() const
    {
        return cell(previewKey());
    }
    QString previewLabel() const;
    QStringList popupKeys() const
    {
        return m_popupKeys;
    }
    int popupIndex() const
    {
        return m_popupIndex;
    }
    QRectF popupRect() const
    {
        return m_popupRect;
    }
    bool cursorMode() const;

    /// Cells of the keys in item coordinates
    QRectF cell(int index) const;
    int keyAt(const QPointF &pos) const;
    int keyCount() const
    {
        return int(m_cells.size());
    }
    const keyboard::Key &key(int index) const;

Q_SIGNALS:
    void engineChanged();
    /// The keys were laid out anew (layout, shift or size changed)
    void keysChanged();
    void pressedChanged();
    void popupChanged();
    /// A key went down (feedback)
    void keyDown();

protected:
    void touchEvent(QTouchEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void touchUngrabEvent() override;
    void mouseUngrabEvent() override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    struct Press {
        int key = -1;
        QPointF start;
        QPointF pos;
        bool done = false; ///< the key was already committed (rolling) or handled on press
        bool popup = false;
        bool cursor = false;
        double cursorX = 0;
        QElapsedTimer since;
    };

    void relayout();
    void press(int id, const QPointF &pos);
    void move(int id, const QPointF &pos);
    void release(int id);
    void cancelAll();
    void openPopup(int id);
    void closePopup();
    void repeat();

    QPointer<KeyboardEngine> m_engine;
    std::vector<QRectF> m_cells;
    std::vector<keyboard::Key> m_keys;
    std::array<KeyModel *, 3> m_models;
    double m_unit = 0;
    std::map<int, Press> m_presses;
    QTimer m_longPress;
    int m_longPressId = -1;
    QTimer m_repeat;
    int m_repeatId = -1;
    QStringList m_popupKeys;
    int m_popupIndex = -1;
    int m_popupOwner = -1;
    QRectF m_popupRect;
    int m_lastCharPress = -1;
};
