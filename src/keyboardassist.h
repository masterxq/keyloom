/*
    SPDX-FileCopyrightText: 2026 masterxq
    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

#pragma once

#include <QObject>
#include <QStringList>
#include <QTimer>
#include <qqmlintegration.h>

#include <map>
#include <memory>

#include "prediction/predictor.h"
#include "speech/speechcontroller.h"

class InputPlugin;

/**
 * Everything the suggestion strip above the keys offers: word suggestions for the text before
 * the cursor, clipboard actions and dictation. Works on the text input of the focused client
 * through the input method context; when the client sends no surrounding text, the text typed
 * since the field got focus serves as context.
 */
class KeyboardAssist : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by InputListenerItem")

    Q_PROPERTY(QStringList suggestions READ suggestions NOTIFY suggestionsChanged)
    Q_PROPERTY(int bestSuggestion READ bestSuggestion NOTIFY suggestionsChanged)
    Q_PROPERTY(bool predictionActive READ predictionActive NOTIFY predictionActiveChanged)
    Q_PROPERTY(bool canPaste READ canPaste NOTIFY canPasteChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
    Q_PROPERTY(bool speechAvailable READ speechAvailable NOTIFY speechAvailableChanged)
    Q_PROPERTY(speech::SpeechController *speech READ speech CONSTANT)
    /// What the active language lacks (model packages not installed, language not supported); empty when complete
    Q_PROPERTY(QString missingInfo READ missingInfo NOTIFY missingInfoChanged)

public:
    explicit KeyboardAssist(InputPlugin *input, QObject *parent = nullptr);
    ~KeyboardAssist() override;

    QStringList suggestions() const
    {
        return m_suggestions;
    }
    int bestSuggestion() const
    {
        return m_best;
    }
    bool predictionActive() const;
    bool canPaste() const;
    bool hasSelection() const;
    bool speechAvailable() const;
    speech::SpeechController *speech() const
    {
        return m_speech.get();
    }
    QString missingInfo() const
    {
        return m_missingInfo;
    }

    Q_INVOKABLE void acceptSuggestion(int index);
    Q_INVOKABLE void paste();
    Q_INVOKABLE void copy();
    Q_INVOKABLE void cut();
    Q_INVOKABLE void toggleSpeech();

    /// The keyboard is about to commit @p text (typed keys); used for learning and the local text buffer.
    void aboutToCommit(const QString &text);
    /// A backspace key was sent to the client.
    void backspaceSent();
    /// The panel was hidden.
    void panelHidden();
    void setLocale(const QString &locale);

Q_SIGNALS:
    void suggestionsChanged();
    void predictionActiveChanged();
    void canPasteChanged();
    void selectionChanged();
    void speechAvailableChanged();
    void missingInfoChanged();

private:
    /// Picks the models of the language of the active layout; loads a prediction model installed since the last call.
    void updateLanguage();
    void updateMissingInfo();
    QString textBeforeCursor() const;
    QString textAfterCursor() const;
    bool learningAllowed() const;
    /// Password and other fields whose text must not leave them
    bool secretField() const;
    void scheduleUpdate();
    void updateSuggestions();
    void commitSpeech(const QString &text);
    QString withLeadingSpace(const QString &text) const;
    void learnText(const QString &before, const QString &text);
    void deleteSelection();

    InputPlugin *m_input;
    std::map<QString, std::unique_ptr<prediction::Predictor>> m_predictors; // loaded models by language
    prediction::Predictor *m_predictor = nullptr; // model of the active language, if installed
    std::unique_ptr<speech::SpeechController> m_speech;
    QStringList m_suggestions;
    int m_best = -1;
    QString m_localText; // typed since the context started, used without surrounding text
    QString m_locale;
    QString m_language;
    QString m_missingInfo;
    QTimer m_updateTimer;
    QTimer m_saveTimer;
    bool m_preeditActive = false;
};
