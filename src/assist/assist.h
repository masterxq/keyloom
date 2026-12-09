/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <qqmlintegration.h>

#include <map>
#include <memory>

#include "prediction/predictor.h"
#include "speech/speechcontroller.h"

class FieldSession;
class Clipboard;

/**
 * Text help: word suggestions for the word at the cursor, the automatic correction of clear typing errors
 * (backspace right after it restores the typed word), learning from text the user confirmed (finished
 * words, chosen suggestions), the clipboard chip, editing actions, dictation and short notices.
 * Works only on the text mirror of the field session.
 */
class Assist : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by the keyboard")

    Q_PROPERTY(QStringList suggestions READ suggestions NOTIFY suggestionsChanged)
    Q_PROPERTY(bool chipVisible READ chipVisible NOTIFY chipChanged)
    Q_PROPERTY(bool chipTextless READ chipTextless NOTIFY chipChanged)
    Q_PROPERTY(QString chipText READ chipText NOTIFY chipChanged)
    Q_PROPERTY(bool speechAvailable READ speechAvailable NOTIFY speechAvailableChanged)
    Q_PROPERTY(bool microphoneVisible READ microphoneVisible NOTIFY speechAvailableChanged)
    Q_PROPERTY(speech::SpeechController *speech READ speech CONSTANT)
    Q_PROPERTY(QString missingInfo READ missingInfo NOTIFY missingInfoChanged)
    Q_PROPERTY(QString toast READ toast NOTIFY toastChanged)

public:
    /// Autocorrection needs the best candidate this much (log10) ahead of the next one
    static constexpr double AutoCorrectMargin = 1.0;
    static constexpr int ToastMs = 1500;

    Assist(FieldSession *session, Clipboard *clipboard, QObject *parent = nullptr);
    ~Assist() override;

    QStringList suggestions() const
    {
        return m_suggestions;
    }
    bool chipVisible() const;
    bool chipTextless() const;
    QString chipText() const;
    bool speechAvailable() const;
    bool microphoneVisible() const;
    speech::SpeechController *speech() const
    {
        return m_speech.get();
    }
    QString missingInfo() const
    {
        return m_missingInfo;
    }
    QString toast() const
    {
        return m_toast;
    }
    int learnCount() const
    {
        return m_learnCount;
    }
    bool predictionActive() const;
    bool dictating() const;

    // Keys
    void typeText(const QString &text);
    void backspace();
    void enter();
    void moveCursor(int direction);
    void setLanguage(const QString &language);

    Q_INVOKABLE void acceptSuggestion(int index);
    Q_INVOKABLE void acceptChip();
    Q_INVOKABLE void copy();
    Q_INVOKABLE void cut();
    Q_INVOKABLE void paste();
    /// Inserts an entry of the clipboard history
    Q_INVOKABLE void insertText(const QString &text);
    /// Makes an entry of the history the clipboard content without inserting it
    Q_INVOKABLE void setClipboard(const QString &text);
    /// "left", "right", "home", "end"
    Q_INVOKABLE void editKey(const QString &name);
    /// "selectAll", "undo", "redo"
    Q_INVOKABLE void shortcut(const QString &name);
    Q_INVOKABLE void toggleSpeech();
    Q_INVOKABLE void clearLearned();
    Q_INVOKABLE void showToast(const QString &text);
    /// The panel was hidden
    void panelHidden();

Q_SIGNALS:
    void suggestionsChanged();
    void chipChanged();
    void speechAvailableChanged();
    void missingInfoChanged();
    void toastChanged();

private:
    struct Revert {
        bool valid = false;
        QString typed;
        QString corrected;
        QString separator;
    };

    void scheduleUpdate();
    void updateSuggestions();
    void updateMissingInfo();
    bool learningAllowed() const;
    void learn(const QString &textBeforeCursor);
    /// Corrected form of the word before the cursor when it is a clear typing error
    QString correction() const;
    void dismissChip();
    void commitSpeech(const QString &text);
    QString withLeadingSpace(const QString &text) const;

    FieldSession *m_session;
    Clipboard *m_clipboard;
    std::map<QString, std::unique_ptr<prediction::Predictor>> m_predictors;
    prediction::Predictor *m_predictor = nullptr;
    std::unique_ptr<speech::SpeechController> m_speech;
    QString m_language;
    QStringList m_suggestions;
    QString m_missingInfo;
    QString m_toast;
    QTimer m_toastTimer;
    QTimer m_updateTimer;
    QTimer m_saveTimer;
    Revert m_revert;
    QSet<QString> m_noCorrect; // words whose correction was taken back
    bool m_autoSpace = false; // the last action added a space after a word
    bool m_chipDismissed = false;
    int m_learnCount = 0;
};
