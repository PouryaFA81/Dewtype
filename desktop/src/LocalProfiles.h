// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QObject>
#include <QString>
#include <QVariantList>

class LocalProfiles final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)
    Q_PROPERTY(QString selection READ selection NOTIFY selected)
public:
    explicit LocalProfiles(bool persist);
    QVariantList entries() const { return entries_; }
    QString selection() const { return selection_; }
    Q_INVOKABLE bool save(const QString &name, const QString &language, int replace = -1);
    Q_INVOKABLE void remove(int index);
    Q_INVOKABLE void use(int index);
    void setLanguage(const QString &language);
signals:
    void selected();
    void changed();
private:
    void store();
    bool persist_;
    QString selection_{"en"};
    QVariantList entries_;
};
