// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QObject>
#ifndef Q_OS_WIN
#include <QDBusMessage>
#endif
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

class FilePicker final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    explicit FilePicker(QObject *parent = nullptr);
    ~FilePicker() override;
    bool busy() const { return !request_.isEmpty(); }
    QString error() const { return error_; }
    Q_INVOKABLE void openMedia();
    Q_INVOKABLE void saveTranscript(const QString &extension);
signals:
    void changed();
    void opened(const QUrl &path);
    void saved(const QUrl &path);
#ifndef Q_OS_WIN
private slots:
    void response(uint code, const QVariantMap &results, const QDBusMessage &message);
#endif
private:
    void choose(const QString &extension);
    void clear(bool cancel, const QString &error = {});
    QString request_, extension_, error_;
    QTimer deadline_;
};
