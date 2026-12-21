// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QObject>
#include <QString>

QString guardTranscript(const QString &text, const QString &language, bool enabled = true);

class TranscriptPolicy final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool guardEnabled READ guardEnabled WRITE setGuardEnabled NOTIFY changed)
public:
    explicit TranscriptPolicy(bool persist);
    bool guardEnabled() const { return enabled_; }
    void setGuardEnabled(bool enabled);
    QString clean(const QString &text, const QString &language) const { return guardTranscript(text, language, enabled_); }
signals:
    void changed();
private:
    bool persist_, enabled_;
};
