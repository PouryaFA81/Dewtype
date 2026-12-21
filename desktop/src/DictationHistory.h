// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QObject>
#include <QString>
#include <QVariantList>

class DictationHistory final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
public:
    explicit DictationHistory(QString path, bool enabled = false, bool persistPreference = false);
    bool enabled() const { return enabled_; }
    QVariantList entries() const { return entries_; }
    QString problem() const { return problem_; }
    void setEnabled(bool enabled);
    void add(const QString &text);
    Q_INVOKABLE void remove(int index);
    Q_INVOKABLE void clear();
signals:
    void changed();
private:
    void store(const QVariantList &updated);
    QString path_, problem_;
    bool enabled_, persistPreference_, readFailed_{};
    QVariantList entries_;
};
