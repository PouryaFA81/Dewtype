// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QByteArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <QUrl>
class QNetworkReply;

QUrl transcriptionEndpoint(const QString &base);
QString dictionaryPrompt(const QString &terms);
QByteArray pcm16Wav(const QByteArray &pcm);

class OwnServer final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled NOTIFY changed)
    Q_PROPERTY(QString address READ address NOTIFY changed)
    Q_PROPERTY(QString model READ model NOTIFY changed)
    Q_PROPERTY(QString terms READ terms NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    Q_PROPERTY(QString cleanupModel READ cleanupModel NOTIFY changed)
public:
    explicit OwnServer(QObject *parent = nullptr);
    ~OwnServer() override;
    bool enabled() const { return endpoint_.isValid() && !endpoint_.isEmpty(); }
    QString address() const { return endpoint_.toDisplayString(); }
    QString model() const { return model_; }
    QString terms() const { return terms_; }
    QString problem() const { return problem_; }
    QString cleanupModel() const { return cleanupModel_; }
    Q_INVOKABLE bool enable(const QString &address, const QString &model, const QString &terms, const QString &token, const QString &cleanupModel = {});
    Q_INVOKABLE void disable();
    bool transcribe(const QByteArray &pcm, const QString &language);
    bool cleanup(const QString &transcript);
    void cancel();
signals:
    void changed();
    void result(const QString &text); // empty on failure; caller retains local transcription
    void cleaned(const QString &text); // empty on failure; caller retains recognized text
private:
    enum class Action { Transcribe, Cleanup };
    QNetworkRequest request(const QUrl &url) const;
    void watch(QNetworkReply *started, Action action);
    void complete(const QString &text);
    void dropReply();
    void collect();
    QNetworkAccessManager network_;
    QPointer<QNetworkReply> reply_;
    QTimer deadline_;
    QUrl endpoint_;
    QString model_, terms_, problem_, cleanupModel_;
    Action action_{Action::Transcribe};
    QByteArray token_, bytes_;
};
