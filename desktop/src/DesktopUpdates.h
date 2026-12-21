// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QUrl>

class DesktopUpdates final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool checking READ checking NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(QUrl releasePage READ releasePage NOTIFY changed)
public:
    explicit DesktopUpdates(QObject *parent = nullptr);
    bool checking() const { return m_checking; }
    QString message() const { return m_message; }
    QUrl releasePage() const { return m_releasePage; }
    Q_INVOKABLE void check();
    static QString parseVersion(const QByteArray &json);
signals:
    void changed();
private:
    QNetworkAccessManager m_network;
    bool m_checking = false;
    QString m_message;
    QUrl m_releasePage;
};
