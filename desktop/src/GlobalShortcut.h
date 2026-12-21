// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QObject>
#ifdef Q_OS_WIN
#include <QAbstractNativeEventFilter>
#else
#include <QDBusMessage>
#include <QDBusObjectPath>
#endif
#include <QTimer>
#include <QVariantMap>

class GlobalShortcut final : public QObject
#ifdef Q_OS_WIN
    , public QAbstractNativeEventFilter
#endif
{
    Q_OBJECT
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool registered READ registered NOTIFY changed)
    Q_PROPERTY(bool pending READ pending NOTIFY changed)
public:
    explicit GlobalShortcut(bool disabled = false, QObject *parent = nullptr);
    ~GlobalShortcut() override;
    QString status() const { return status_; }
    bool available() const;
    bool registered() const { return registered_; }
#ifdef Q_OS_WIN
    bool pending() const { return false; }
    bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result) override;
#else
    bool pending() const { return !request_.isEmpty(); }
#endif
    Q_INVOKABLE void toggle();
signals:
    void changed();
    void pressed();
    void released();
    void interrupted();
#ifdef Q_OS_WIN
private:
    QString status_;
    QTimer timer_;
    bool disabled_, registered_{}, down_{};
#else
private slots:
    void response(uint code, const QVariantMap &result, const QDBusMessage &message);
    void activated(const QDBusObjectPath &session, const QString &id, qulonglong timestamp, const QVariantMap &options);
    void deactivated(const QDBusObjectPath &session, const QString &id, qulonglong timestamp, const QVariantMap &options);
    void sessionClosed();
private:
    void start(bool bind);
    void clearRequest(bool close);
    void stop(const QString &status);
    QString request_, session_, status_;
    QTimer timer_;
    bool disabled_, binding_{}, registered_{}, down_{};
#endif
};
