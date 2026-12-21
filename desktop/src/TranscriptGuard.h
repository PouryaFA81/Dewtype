// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QObject>
#include <QString>
#include <QVariantList>

QString guardTranscript(const QString &text, const QString &language, bool enabled = true);
QString expandSnippets(const QString &text, const QVariantList &snippets);

class TranscriptPolicy final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool guardEnabled READ guardEnabled WRITE setGuardEnabled NOTIFY changed)
    Q_PROPERTY(QVariantList snippets READ snippets NOTIFY changed)
public:
    explicit TranscriptPolicy(bool persist);
    bool guardEnabled() const { return enabled_; }
    void setGuardEnabled(bool enabled);
    QString clean(const QString &text, const QString &language) const { return guardTranscript(text, language, enabled_); }
    QString dictation(const QString &text, const QString &language) const { return expandSnippets(clean(text, language), snippets_); }
    QVariantList snippets() const { return snippets_; }
    Q_INVOKABLE bool saveSnippet(const QString &trigger, const QString &expansion, int replace = -1);
    Q_INVOKABLE void removeSnippet(int index);
signals:
    void changed();
private:
    void saveSnippets();
    bool persist_, enabled_;
    QVariantList snippets_;
};
